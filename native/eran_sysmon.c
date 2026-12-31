#define _GNU_SOURCE
#include "eran_native.h"
#include "eran_util.h"

#include <ctype.h>
#include <dirent.h>
#include <fcntl.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

static void append_sanitized(eran_buf_t *b, const char *s) {
    if (!s) return;
    for (; *s; s++) {
        char c = (*s == '\t' || *s == '\n' || *s == '\r') ? ' ' : *s;
        eran_buf_append(b, &c, 1);
    }
}

int eran_read_cpu_times(uint64_t *total_out, uint64_t *idle_out) {
    if (!total_out || !idle_out) return -1;
    FILE *fp = fopen("/proc/stat", "r");
    if (!fp) return -1;
    char line[512];
    if (!fgets(line, sizeof(line), fp)) {
        fclose(fp);
        return -1;
    }
    fclose(fp);

    uint64_t total = 0, idle = 0;
    char *p = line;
    /* Skip leading "cpu" label. */
    while (*p && !isspace((unsigned char)*p)) p++;
    int idx = 0;
    while (*p) {
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p) break;
        char *end = NULL;
        uint64_t v = strtoull(p, &end, 10);
        if (end == p) break;
        total += v;
        if (idx == 3 || idx == 4) idle += v;
        idx++;
        p = end;
    }
    if (idx < 4) return -1;
    *total_out = total;
    *idle_out = idle;
    return 0;
}

int eran_read_meminfo(eran_meminfo_t *out) {
    if (!out) return -1;
    memset(out, 0, sizeof(*out));
    FILE *fp = fopen("/proc/meminfo", "r");
    if (!fp) return -1;
    char line[256];
    int has_avail = 0;
    while (fgets(line, sizeof(line), fp)) {
        char key[64];
        unsigned long long val = 0;
        if (sscanf(line, "%63[^:]: %llu", key, &val) == 2) {
            if (strcmp(key, "MemTotal") == 0) out->mem_total_kib = (uint64_t)val;
            else if (strcmp(key, "MemAvailable") == 0) {
                out->mem_avail_kib = (uint64_t)val;
                has_avail = 1;
            } else if (strcmp(key, "MemFree") == 0) out->mem_free_kib = (uint64_t)val;
            else if (strcmp(key, "Buffers") == 0) out->buffers_kib = (uint64_t)val;
            else if (strcmp(key, "Cached") == 0) out->cached_kib = (uint64_t)val;
            else if (strcmp(key, "SwapTotal") == 0) out->swap_total_kib = (uint64_t)val;
            else if (strcmp(key, "SwapFree") == 0) out->swap_free_kib = (uint64_t)val;
        }
    }
    fclose(fp);
    if (!has_avail) out->mem_avail_kib = out->mem_free_kib;
    return 0;
}

int eran_read_uptime(double *uptime_sec, char *load1, size_t load1_cap) {
    if (!uptime_sec || !load1 || load1_cap == 0) return -1;
    FILE *fp = fopen("/proc/uptime", "r");
    if (!fp) return -1;
    double up = 0.0;
    if (fscanf(fp, "%lf", &up) != 1) {
        fclose(fp);
        return -1;
    }
    fclose(fp);
    *uptime_sec = up;

    fp = fopen("/proc/loadavg", "r");
    if (!fp) {
        snprintf(load1, load1_cap, "0.00");
        return 0;
    }
    char l1[32] = "0.00";
    if (fscanf(fp, "%31s", l1) != 1) snprintf(l1, sizeof(l1), "0.00");
    fclose(fp);
    snprintf(load1, load1_cap, "%s", l1);
    return 0;
}

int eran_read_net_stats(uint64_t *rx_total, uint64_t *tx_total, char **ifaces_tsv) {
    if (!rx_total || !tx_total) return -1;
    *rx_total = 0;
    *tx_total = 0;
    if (ifaces_tsv) *ifaces_tsv = NULL;

    FILE *fp = fopen("/proc/net/dev", "r");
    if (!fp) return -1;
    eran_buf_t b;
    eran_buf_init(&b);

    char line[512];
    int lineno = 0;
    while (fgets(line, sizeof(line), fp)) {
        lineno++;
        if (lineno <= 2) continue;
        char *colon = strchr(line, ':');
        if (!colon) continue;
        *colon = '\0';
        char *iface = line;
        while (*iface && isspace((unsigned char)*iface)) iface++;
        char *end_if = colon;
        while (end_if > iface && isspace((unsigned char)end_if[-1])) *--end_if = '\0';

        unsigned long long cols[16] = {0};
        int ncol = 0;
        char *p = colon + 1;
        while (*p && ncol < 16) {
            while (*p && isspace((unsigned char)*p)) p++;
            if (!*p) break;
            char *next = NULL;
            cols[ncol++] = strtoull(p, &next, 10);
            if (next == p) break;
            p = next;
        }
        if (ncol >= 9) {
            uint64_t rx = (uint64_t)cols[0];
            uint64_t tx = (uint64_t)cols[8];
            if (strcmp(iface, "lo") != 0) {
                *rx_total += rx;
                *tx_total += tx;
            }
            if (ifaces_tsv) {
                append_sanitized(&b, iface);
                eran_buf_printf(&b, "\t%llu\t%llu\n",
                                (unsigned long long)rx, (unsigned long long)tx);
            }
        }
    }
    fclose(fp);
    if (ifaces_tsv) {
        *ifaces_tsv = eran_buf_take(&b);
        if (!*ifaces_tsv) return -1;
    }
    return 0;
}

typedef struct {
    uid_t uid;
    char name[64];
} uid_cache_entry_t;

static void lookup_uid_name(uid_t uid, uid_cache_entry_t *cache, size_t *cache_len,
                            size_t cache_cap, char *out, size_t out_cap) {
    for (size_t i = 0; i < *cache_len; i++) {
        if (cache[i].uid == uid) {
            snprintf(out, out_cap, "%s", cache[i].name);
            return;
        }
    }
    char pwbuf[1024];
    struct passwd pwd;
    struct passwd *res = NULL;
    if (getpwuid_r(uid, &pwd, pwbuf, sizeof(pwbuf), &res) == 0 && res && res->pw_name) {
        snprintf(out, out_cap, "%s", res->pw_name);
    } else {
        snprintf(out, out_cap, "%u", (unsigned)uid);
    }
    if (*cache_len < cache_cap) {
        cache[*cache_len].uid = uid;
        snprintf(cache[*cache_len].name, sizeof(cache[*cache_len].name), "%s", out);
        (*cache_len)++;
    }
}

typedef struct {
    uint64_t pid;
    uint64_t jiffies;
} pid_jiff_t;

static int cmp_pid_jiff(const void *a, const void *b) {
    const pid_jiff_t *pa = (const pid_jiff_t *)a;
    const pid_jiff_t *pb = (const pid_jiff_t *)b;
    if (pa->pid < pb->pid) return -1;
    if (pa->pid > pb->pid) return 1;
    return 0;
}

static int find_prev_jiffies(uint64_t pid, const pid_jiff_t *arr, size_t n, uint64_t *out) {
    size_t lo = 0, hi = n;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (arr[mid].pid == pid) {
            *out = arr[mid].jiffies;
            return 1;
        }
        if (arr[mid].pid < pid) lo = mid + 1;
        else hi = mid;
    }
    return 0;
}

static int is_digits(const char *s) {
    if (!s || !*s) return 0;
    for (; *s; s++) {
        if (!isdigit((unsigned char)*s)) return 0;
    }
    return 1;
}

int eran_scan_procs(uint64_t d_total, const uint64_t *prev_pids,
                    const uint64_t *prev_jiffies, size_t prev_count,
                    int ncpu, long page_kb, char **procs_tsv) {
    if (!procs_tsv) return -1;
    *procs_tsv = NULL;
    if (ncpu < 1) ncpu = 1;
    if (page_kb < 1) page_kb = 4;
    if (d_total < 1) d_total = 1;

    pid_jiff_t *prev_arr = NULL;
    if (prev_count > 0 && prev_pids && prev_jiffies) {
        prev_arr = malloc(prev_count * sizeof(*prev_arr));
        if (!prev_arr) return -1;
        for (size_t i = 0; i < prev_count; i++) {
            prev_arr[i].pid = prev_pids[i];
            prev_arr[i].jiffies = prev_jiffies[i];
        }
        qsort(prev_arr, prev_count, sizeof(*prev_arr), cmp_pid_jiff);
    }

    DIR *dir = opendir("/proc");
    if (!dir) {
        free(prev_arr);
        return -1;
    }

    uid_cache_entry_t uid_cache[64];
    size_t uid_cache_len = 0;
    eran_buf_t b;
    eran_buf_init(&b);

    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL) {
        if (!is_digits(ent->d_name)) continue;
        uint64_t pid = strtoull(ent->d_name, NULL, 10);

        char path[512];
        snprintf(path, sizeof(path), "/proc/%s", ent->d_name);
        struct stat st;
        if (stat(path, &st) != 0) continue;

        snprintf(path, sizeof(path), "/proc/%s/stat", ent->d_name);
        int fd = open(path, O_RDONLY);
        if (fd < 0) continue;
        char stat_buf[2048];
        ssize_t nread = read(fd, stat_buf, sizeof(stat_buf) - 1);
        close(fd);
        if (nread <= 0) continue;
        stat_buf[nread] = '\0';

        char *lparen = strchr(stat_buf, '(');
        char *rparen = strrchr(stat_buf, ')');
        if (!lparen || !rparen || rparen <= lparen || rparen[1] != ' ') continue;
        *rparen = '\0';
        const char *comm = lparen + 1;

        char *p = rparen + 2;
        char *fields[24];
        int nf = 0;
        while (*p && nf < 24) {
            while (*p && isspace((unsigned char)*p)) p++;
            if (!*p) break;
            fields[nf++] = p;
            while (*p && !isspace((unsigned char)*p)) p++;
            if (*p) *p++ = '\0';
        }
        if (nf <= 21) continue;

        char state = fields[0][0];
        uint64_t proc_jiff = strtoull(fields[11], NULL, 10) + strtoull(fields[12], NULL, 10);
        uint64_t rss_pages = strtoull(fields[21], NULL, 10);
        uint64_t rss_kib = rss_pages * (uint64_t)page_kb;

        double p_cpu = 0.0;
        uint64_t prev_j = 0;
        if (prev_arr && find_prev_jiffies(pid, prev_arr, prev_count, &prev_j)) {
            if (proc_jiff >= prev_j) {
                p_cpu = 100.0 * (double)ncpu * (double)(proc_jiff - prev_j) / (double)d_total;
            }
        }

        char cmd_buf[1024];
        cmd_buf[0] = '\0';
        snprintf(path, sizeof(path), "/proc/%s/cmdline", ent->d_name);
        fd = open(path, O_RDONLY);
        if (fd >= 0) {
            ssize_t cn = read(fd, cmd_buf, sizeof(cmd_buf) - 1);
            close(fd);
            if (cn > 0) {
                for (ssize_t i = 0; i < cn; i++) {
                    if (cmd_buf[i] == '\0') cmd_buf[i] = ' ';
                }
                cmd_buf[cn] = '\0';
                while (cn > 0 && isspace((unsigned char)cmd_buf[cn - 1])) {
                    cmd_buf[--cn] = '\0';
                }
            }
        }

        char uname_buf[64];
        lookup_uid_name(st.st_uid, uid_cache, &uid_cache_len,
                        sizeof(uid_cache) / sizeof(uid_cache[0]), uname_buf, sizeof(uname_buf));

        const char *display_name = cmd_buf[0] ? cmd_buf : comm;
        eran_buf_printf(&b, "%llu\t%llu\t", (unsigned long long)pid, (unsigned long long)proc_jiff);
        append_sanitized(&b, display_name);
        eran_buf_append(&b, "\t", 1);
        append_sanitized(&b, uname_buf);
        eran_buf_printf(&b, "\t%c\t%.2f\t%llu\n", state, p_cpu, (unsigned long long)rss_kib);
        if (b.oom) break;
    }

    closedir(dir);
    free(prev_arr);
    *procs_tsv = eran_buf_take(&b);
    return *procs_tsv ? 0 : -1;
}

static int is_pseudo_fs(const char *fstype) {
    static const char *const skip[] = {
        "proc", "sysfs", "devpts", "cgroup", "cgroup2", "pstore",
        "securityfs", "efivarfs", "debugfs", "tracefs", "configfs", "fusectl"
    };
    for (size_t i = 0; i < sizeof(skip) / sizeof(skip[0]); i++) {
        if (strcmp(fstype, skip[i]) == 0) return 1;
    }
    return 0;
}

static void unescape_mount_str(char *s) {
    char *dst = s;
    for (char *src = s; *src; ) {
        if (src[0] == '\\' && src[1] >= '0' && src[1] <= '7' &&
            src[2] >= '0' && src[2] <= '7' && src[3] >= '0' && src[3] <= '7') {
            *dst++ = (char)(((src[1] - '0') << 6) | ((src[2] - '0') << 3) | (src[3] - '0'));
            src += 4;
        } else {
            *dst++ = *src++;
        }
    }
    *dst = '\0';
}

int eran_scan_mounts(char **mounts_tsv) {
    if (!mounts_tsv) return -1;
    *mounts_tsv = NULL;
    FILE *fp = fopen("/proc/mounts", "r");
    if (!fp) return -1;

    eran_buf_t b;
    eran_buf_init(&b);

    char **seen = NULL;
    size_t seen_len = 0, seen_cap = 0;
    char line[1024];
    while (fgets(line, sizeof(line), fp)) {
        char dev[256], mnt[512], fstype[64];
        if (sscanf(line, "%255s %511s %63s", dev, mnt, fstype) != 3) continue;
        unescape_mount_str(mnt);
        unescape_mount_str(dev);
        if (is_pseudo_fs(fstype)) continue;

        int dup = 0;
        for (size_t i = 0; i < seen_len; i++) {
            if (strcmp(seen[i], mnt) == 0) {
                dup = 1;
                break;
            }
        }
        if (dup) continue;

        if (seen_len == seen_cap) {
            size_t ncap = seen_cap ? seen_cap * 2 : 16;
            char **np = realloc(seen, ncap * sizeof(*seen));
            if (!np) { b.oom = 1; break; }
            seen = np;
            seen_cap = ncap;
        }
        seen[seen_len] = strdup(mnt);
        if (!seen[seen_len]) { b.oom = 1; break; }
        seen_len++;

        struct statvfs vfs;
        if (statvfs(mnt, &vfs) != 0) continue;
        uint64_t total_b = (uint64_t)vfs.f_blocks * (uint64_t)vfs.f_frsize;
        uint64_t free_b = (uint64_t)vfs.f_bfree * (uint64_t)vfs.f_frsize;
        uint64_t used_b = total_b >= free_b ? total_b - free_b : 0;

        append_sanitized(&b, mnt);
        eran_buf_printf(&b, "\t%llu\t%llu\t", (unsigned long long)used_b, (unsigned long long)total_b);
        append_sanitized(&b, dev);
        eran_buf_append(&b, "\t", 1);
        append_sanitized(&b, fstype);
        eran_buf_append(&b, "\n", 1);
        if (b.oom) break;
    }

    fclose(fp);
    for (size_t i = 0; i < seen_len; i++) free(seen[i]);
    free(seen);

    *mounts_tsv = eran_buf_take(&b);
    return *mounts_tsv ? 0 : -1;
}
