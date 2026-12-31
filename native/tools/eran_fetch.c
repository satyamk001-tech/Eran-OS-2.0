#define _POSIX_C_SOURCE 200809L

#include "eran_sha256.h"

#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

typedef struct {
    const char *pkg;
    const char *dest;
    const char *deb_dir;
    int extract;
} fetch_job_t;

typedef struct {
    fetch_job_t *jobs;
    size_t count;
    size_t next;
    int failed;
    pthread_mutex_t queue_lock;
    pthread_mutex_t extract_lock;
} pool_t;

static void copy_field(char *dst, size_t cap, const char *src) {
    if (cap == 0) return;
    size_t n = strnlen(src, cap - 1);
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static int read_apt_metadata(const char *pkg, char *filename, size_t fn_cap,
                             char *sha256, size_t sha_cap, char *version, size_t ver_cap) {
    int pfd[2];
    if (pipe(pfd) != 0) return -1;
    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]);
        close(pfd[1]);
        return -1;
    }
    if (pid == 0) {
        close(pfd[0]);
        dup2(pfd[1], STDOUT_FILENO);
        close(pfd[1]);
        char *argv[] = {"apt-cache", "show", "--no-all-versions", (char *)pkg, NULL};
        execvp("apt-cache", argv);
        _exit(127);
    }
    close(pfd[1]);
    FILE *fp = fdopen(pfd[0], "r");
    if (!fp) {
        close(pfd[0]);
        waitpid(pid, NULL, 0);
        return -1;
    }
    filename[0] = '\0';
    sha256[0] = '\0';
    version[0] = '\0';
    char line[4096];
    while (fgets(line, sizeof(line), fp)) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = '\0';
        if (strncmp(line, "Filename: ", 10) == 0) {
            copy_field(filename, fn_cap, line + 10);
        } else if (strncmp(line, "SHA256: ", 8) == 0) {
            copy_field(sha256, sha_cap, line + 8);
        } else if (strncmp(line, "Version: ", 9) == 0) {
            copy_field(version, ver_cap, line + 9);
        }
    }
    fclose(fp);
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    if (!WIFEXITED(st) || WEXITSTATUS(st) != 0) return -1;
    return (filename[0] && sha256[0] && version[0]) ? 0 : -1;
}

static int fetch_one(const fetch_job_t *job, pthread_mutex_t *extract_lock) {
    char filename[1024], expected_sha[128], version[256];
    if (read_apt_metadata(job->pkg, filename, sizeof(filename),
                          expected_sha, sizeof(expected_sha), version, sizeof(version)) != 0) {
        fprintf(stderr, "eran-fetch: missing apt metadata for %s\n", job->pkg);
        return -1;
    }

    const char *base = strrchr(filename, '/');
    base = base ? base + 1 : filename;
    char deb_path[PATH_MAX];
    int n = snprintf(deb_path, sizeof(deb_path), "%s/%s", job->deb_dir, base);
    if (n < 0 || (size_t)n >= sizeof(deb_path)) return -1;

    struct stat st;
    if (stat(deb_path, &st) != 0) {
        char url[1200], part_path[PATH_MAX + 64];
        snprintf(url, sizeof(url), "https://archive.ubuntu.com/ubuntu/%s", filename);
        snprintf(part_path, sizeof(part_path), "%s.part.%ld", deb_path, (long)getpid());
        char *curl_argv[] = {"curl", "-fsSL", "--retry", "2", url, "-o", part_path, NULL};
        if (eran_spawn_wait(curl_argv) != 0) {
            unlink(part_path);
            fprintf(stderr, "eran-fetch: curl failed for %s\n", job->pkg);
            return -1;
        }
        if (rename(part_path, deb_path) != 0) {
            unlink(part_path);
            return -1;
        }
    }

    char actual_sha[65];
    if (eran_sha256_file(deb_path, actual_sha) != 0 || strcmp(actual_sha, expected_sha) != 0) {
        unlink(deb_path);
        fprintf(stderr, "eran-fetch: SHA256 mismatch for %s\n", job->pkg);
        return -1;
    }

    if (job->extract) {
        pthread_mutex_lock(extract_lock);
        char *dpkg_argv[] = {"dpkg-deb", "-x", deb_path, (char *)job->dest, NULL};
        int rc = eran_spawn_wait(dpkg_argv);
        pthread_mutex_unlock(extract_lock);
        if (rc != 0) {
            fprintf(stderr, "eran-fetch: dpkg-deb failed for %s\n", job->pkg);
            return -1;
        }
    }

    printf("%s %s\n", job->pkg, version);
    fflush(stdout);
    return 0;
}

static void *worker(void *arg) {
    pool_t *pool = (pool_t *)arg;
    for (;;) {
        pthread_mutex_lock(&pool->queue_lock);
        if (pool->failed || pool->next >= pool->count) {
            pthread_mutex_unlock(&pool->queue_lock);
            break;
        }
        size_t idx = pool->next++;
        pthread_mutex_unlock(&pool->queue_lock);
        if (fetch_one(&pool->jobs[idx], &pool->extract_lock) != 0) {
            pthread_mutex_lock(&pool->queue_lock);
            pool->failed = 1;
            pthread_mutex_unlock(&pool->queue_lock);
            break;
        }
    }
    return NULL;
}

int main(int argc, char **argv) {
    const char *dest = "build/tools";
    const char *deb_dir = "build/debs";
    int extract = 1;
    int first_pkg = 1;

    while (first_pkg < argc && argv[first_pkg][0] == '-') {
        if (strcmp(argv[first_pkg], "--dest") == 0 && first_pkg + 1 < argc) {
            dest = argv[first_pkg + 1];
            first_pkg += 2;
        } else if (strcmp(argv[first_pkg], "--deb-dir") == 0 && first_pkg + 1 < argc) {
            deb_dir = argv[first_pkg + 1];
            first_pkg += 2;
        } else if (strcmp(argv[first_pkg], "--no-extract") == 0) {
            extract = 0;
            first_pkg += 1;
        } else {
            fprintf(stderr, "Usage: %s [--dest DIR] [--deb-dir DIR] [--no-extract] pkg...\n", argv[0]);
            return 2;
        }
    }

    if (first_pkg >= argc) return 0;
    if (eran_mkdir_p(deb_dir, 0755) != 0 || (extract && eran_mkdir_p(dest, 0755) != 0)) {
        perror("eran-fetch: mkdir");
        return 1;
    }

    size_t count = (size_t)(argc - first_pkg);
    fetch_job_t *jobs = calloc(count, sizeof(*jobs));
    if (!jobs) return 1;
    for (size_t i = 0; i < count; i++) {
        jobs[i].pkg = argv[first_pkg + (int)i];
        jobs[i].dest = dest;
        jobs[i].deb_dir = deb_dir;
        jobs[i].extract = extract;
    }

    pool_t pool = {.jobs = jobs, .count = count, .next = 0, .failed = 0};
    pthread_mutex_init(&pool.queue_lock, NULL);
    pthread_mutex_init(&pool.extract_lock, NULL);

    size_t nthreads = count < 5 ? count : 5;
    pthread_t threads[5];
    for (size_t i = 0; i < nthreads; i++) pthread_create(&threads[i], NULL, worker, &pool);
    for (size_t i = 0; i < nthreads; i++) pthread_join(threads[i], NULL);

    pthread_mutex_destroy(&pool.queue_lock);
    pthread_mutex_destroy(&pool.extract_lock);
    int failed = pool.failed;
    free(jobs);
    return failed ? 1 : 0;
}
