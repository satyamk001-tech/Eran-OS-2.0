#define _POSIX_C_SOURCE 200809L

#include "eran_sha256.h"

#include <ctype.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct {
    char *path;
    char sha256[65];
} deb_record_t;

typedef struct {
    char **items;
    size_t len;
    size_t cap;
} strset_t;

static void strset_push(strset_t *s, const char *val) {
    if (s->len == s->cap) {
        size_t next = s->cap ? s->cap * 2 : 1024;
        char **p = realloc(s->items, next * sizeof(char *));
        if (!p) abort();
        s->items = p;
        s->cap = next;
    }
    s->items[s->len++] = strdup(val);
}

static int cmp_str(const void *a, const void *b) {
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static int cmp_rec(const void *a, const void *b) {
    const deb_record_t *ra = (const deb_record_t *)a;
    const deb_record_t *rb = (const deb_record_t *)b;
    return strcmp(ra->path, rb->path);
}

static void url_decode(const char *src, char *dst, size_t cap) {
    size_t di = 0;
    for (size_t si = 0; src[si] && di + 1 < cap; si++) {
        if (src[si] == '%' && isxdigit((unsigned char)src[si + 1]) &&
            isxdigit((unsigned char)src[si + 2])) {
            char hex[3] = {src[si + 1], src[si + 2], '\0'};
            dst[di++] = (char)strtoul(hex, NULL, 16);
            si += 2;
        } else {
            dst[di++] = src[si];
        }
    }
    dst[di] = '\0';
}

typedef struct {
    deb_record_t *recs;
    const char *cache;
    size_t count;
    size_t next;
    int done;
    pthread_mutex_t lock;
} dl_pool_t;

static void *dl_worker(void *arg) {
    dl_pool_t *p = (dl_pool_t *)arg;
    for (;;) {
        pthread_mutex_lock(&p->lock);
        if (p->next >= p->count) {
            pthread_mutex_unlock(&p->lock);
            break;
        }
        size_t i = p->next++;
        pthread_mutex_unlock(&p->lock);

        const deb_record_t *rec = &p->recs[i];
        const char *name = strrchr(rec->path, '/');
        name = name ? name + 1 : rec->path;

        char dest[PATH_MAX], part[PATH_MAX + 16], url[1200], sha[65];
        snprintf(dest, sizeof(dest), "%s/%s", p->cache, name);
        snprintf(part, sizeof(part), "%s.part", dest);
        snprintf(url, sizeof(url), "https://deb.debian.org/debian/%s", rec->path);

        if (access(dest, F_OK) == 0 && eran_sha256_file(dest, sha) == 0 &&
            strcmp(sha, rec->sha256) == 0) {
            pthread_mutex_lock(&p->lock);
            p->done++;
            pthread_mutex_unlock(&p->lock);
            continue;
        }

        char *curl_argv[] = {"curl", "-fsSL", "--retry", "2", "--max-time", "150", url, "-o", part, NULL};
        if (eran_spawn_wait(curl_argv) != 0 || eran_sha256_file(part, sha) != 0 ||
            strcmp(sha, rec->sha256) != 0) {
            unlink(part);
            printf("FAILED %s\n", rec->path);
            fflush(stdout);
            continue;
        }
        if (rename(part, dest) == 0) {
            pthread_mutex_lock(&p->lock);
            p->done++;
            pthread_mutex_unlock(&p->lock);
        }
    }
    return NULL;
}

static void maybe_add_rec(const char *cur_fn, const char *cur_sha,
                          const strset_t *wanted, deb_record_t *recs, size_t *nrecs) {
    if (!cur_fn[0] || !cur_sha[0]) return;
    if (bsearch(&cur_fn, wanted->items, wanted->len, sizeof(char *), cmp_str) && *nrecs < wanted->len) {
        recs[*nrecs].path = strdup(cur_fn);
        snprintf(recs[*nrecs].sha256, sizeof(recs[*nrecs].sha256), "%s", cur_sha);
        (*nrecs)++;
    }
}

int main(int argc, char **argv) {
    int udeb = argc == 2 && !strcmp(argv[1], "--udeb");
    int boot = argc == 2 && !strcmp(argv[1], "--boot");
    if (argc != 1 && !udeb && !boot) return 2;
    const char *kind = udeb ? "di/udeb" : boot ? "di/boot" : "";
    const char *base = "build/trixie";
    char meta[PATH_MAX], release[PATH_MAX], keyring[PATH_MAX], keyring_rel[PATH_MAX], plan[PATH_MAX];
    snprintf(meta, sizeof(meta), "%s/lists/deb.debian.org_debian_dists_trixie_main_binary-amd64_Packages", base);
    if (udeb) snprintf(meta, sizeof(meta), "%s/di/Packages", base);
    snprintf(release, sizeof(release), "%s/InRelease", base);
    snprintf(keyring_rel, sizeof(keyring_rel), "%s/keys/usr/share/keyrings/debian-archive-keyring.gpg", base);
    if (!realpath(keyring_rel, keyring)) {
        fprintf(stderr, "eran-trixie-fetch: missing keyring %s\n", keyring_rel);
        return 1;
    }

    char *gpgv_argv[] = {"gpgv", "--keyring", keyring, release, NULL};
    if (eran_spawn_wait(gpgv_argv) != 0) return 1;

    struct stat st;
    if (stat(meta, &st) != 0) {
        perror("eran-trixie-fetch: stat Packages");
        return 1;
    }
    char meta_sha[65];
    if (eran_sha256_file(meta, meta_sha) != 0) return 1;

    FILE *rfp = fopen(release, "r");
    if (!rfp) return 1;
    int index_ok = 0;
    char line[4096], size_str[64];
    snprintf(size_str, sizeof(size_str), "%lld", (long long)st.st_size);
    while (fgets(line, sizeof(line), rfp)) {
        char h[128], sz[64], p[256];
        if (sscanf(line, " %127s %63s %255s", h, sz, p) == 3 &&
            strcmp(h, meta_sha) == 0 && strcmp(sz, size_str) == 0 &&
            strcmp(p, udeb ? "main/debian-installer/binary-amd64/Packages" : "main/binary-amd64/Packages") == 0) {
            index_ok = 1;
            break;
        }
    }
    fclose(rfp);
    if (!index_ok) {
        fprintf(stderr, "Index digest mismatch\n");
        return 1;
    }

    snprintf(plan, sizeof(plan), "%s/%s/plan.txt", base, kind);
    FILE *pfp = fopen(plan, "r");
    if (!pfp) return 1;
    strset_t wanted = {0};
    while (fgets(line, sizeof(line), pfp)) {
        const char *pfx = "'https://deb.debian.org/debian/";
        if (strncmp(line, pfx, strlen(pfx)) != 0) continue;
        const char *start = line + strlen(pfx);
        const char *end = strchr(start, '\'');
        if (!end) continue;
        char encoded[1024], decoded[1024];
        size_t elen = (size_t)(end - start);
        if (elen >= sizeof(encoded)) continue;
        memcpy(encoded, start, elen);
        encoded[elen] = '\0';
        url_decode(encoded, decoded, sizeof(decoded));
        strset_push(&wanted, decoded);
    }
    fclose(pfp);
    if (wanted.len == 0) return 1;

    qsort(wanted.items, wanted.len, sizeof(char *), cmp_str);
    size_t unique = 0;
    for (size_t i = 0; i < wanted.len; i++) {
        if (i == 0 || strcmp(wanted.items[i], wanted.items[unique - 1]) != 0) {
            wanted.items[unique++] = wanted.items[i];
        } else {
            free(wanted.items[i]);
        }
    }
    wanted.len = unique;

    FILE *mfp = fopen(meta, "r");
    if (!mfp) return 1;
    deb_record_t *recs = calloc(wanted.len, sizeof(*recs));
    if (!recs) return 1;
    size_t nrecs = 0;
    char cur_fn[1024] = "", cur_sha[65] = "";
    while (fgets(line, sizeof(line), mfp)) {
        if (line[0] == '\n') {
            maybe_add_rec(cur_fn, cur_sha, &wanted, recs, &nrecs);
            cur_fn[0] = '\0';
            cur_sha[0] = '\0';
        } else if (strncmp(line, "Filename: ", 10) == 0) {
            sscanf(line + 10, "%1023s", cur_fn);
        } else if (strncmp(line, "SHA256: ", 8) == 0) {
            sscanf(line + 8, "%64s", cur_sha);
        }
    }
    maybe_add_rec(cur_fn, cur_sha, &wanted, recs, &nrecs);
    fclose(mfp);
    if (nrecs != wanted.len || nrecs < (udeb ? 100u : boot ? 2u : 500u)) {
        fprintf(stderr, "Incomplete package plan (%zu vs %zu)\n", nrecs, wanted.len);
        return 1;
    }
    qsort(recs, nrecs, sizeof(*recs), cmp_rec);

    dl_pool_t pool = {.cache = (boot || udeb) ? "build/trixie/di/archives" : "build/trixie/archives", .recs = recs, .count = nrecs, .next = 0, .done = 0};
    pthread_mutex_init(&pool.lock, NULL);
    pthread_t th[6];
    for (int i = 0; i < 6; i++) pthread_create(&th[i], NULL, dl_worker, &pool);
    for (int i = 0; i < 6; i++) pthread_join(th[i], NULL);
    pthread_mutex_destroy(&pool.lock);

    printf("Verified %d of %zu\n", pool.done, nrecs);
    if ((size_t)pool.done != nrecs) return 1;

    char out_sums[PATH_MAX];
    snprintf(out_sums, sizeof(out_sums), "%s/%s/packages.sha256", base, kind);
    FILE *sfp = fopen(out_sums, "w");
    if (!sfp) return 1;
    for (size_t i = 0; i < nrecs; i++) {
        const char *name = strrchr(recs[i].path, '/');
        name = name ? name + 1 : recs[i].path;
        fprintf(sfp, "%s  %s\n", recs[i].sha256, name);
    }
    fclose(sfp);
    return 0;
}
