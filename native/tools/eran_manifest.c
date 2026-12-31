#define _POSIX_C_SOURCE 200809L
#define _XOPEN_SOURCE 700

#include "eran_sha256.h"

#include <dirent.h>
#include <ftw.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct {
    char **items;
    size_t len;
    size_t cap;
} strlist_t;

static void list_push(strlist_t *list, const char *s) {
    if (list->len == list->cap) {
        size_t next = list->cap ? list->cap * 2 : 128;
        char **p = realloc(list->items, next * sizeof(char *));
        if (!p) abort();
        list->items = p;
        list->cap = next;
    }
    list->items[list->len++] = strdup(s);
    if (!list->items[list->len - 1]) abort();
}

static int cmp_str_ptr(const void *a, const void *b) {
    const char *sa = *(const char *const *)a;
    const char *sb = *(const char *const *)b;
    return strcmp(sa, sb);
}

static strlist_t g_wanted;
static const char *g_root = "build/root";
static size_t g_root_len = 0;

static int collect_cb(const char *fpath, const struct stat *sb, int typeflag, struct FTW *ftwbuf) {
    (void)sb;
    (void)ftwbuf;
    if (typeflag != FTW_F) {
        struct stat tst;
        if (typeflag != FTW_SL || stat(fpath, &tst) != 0 || !S_ISREG(tst.st_mode)) return 0;
    }
    const char *rel = fpath + g_root_len;
    if (*rel == '/') rel++;
    char dest[PATH_MAX];
    snprintf(dest, sizeof(dest), "/%s", rel);
    list_push(&g_wanted, dest);

    char resolved[PATH_MAX];
    if (realpath(dest, resolved) != NULL && strcmp(resolved, dest) != 0) {
        list_push(&g_wanted, resolved);
    }
    return 0;
}

static int list_contains(const strlist_t *sorted, const char *key) {
    if (sorted->len == 0) return 0;
    return bsearch(&key, sorted->items, sorted->len, sizeof(char *), cmp_str_ptr) != NULL;
}

int main(int argc, char **argv) {
    if (argc > 1) g_root = argv[1];
    g_root_len = strlen(g_root);

    nftw(g_root, collect_cb, 64, FTW_PHYS);
    list_push(&g_wanted, "/usr/bin/grub-mkrescue");
    list_push(&g_wanted, "/usr/lib/grub/i386-pc/boot.img");
    if (access("build/root/usr/bin/python3", F_OK) == 0) {
        list_push(&g_wanted, "/usr/bin/python3");
    }
    qsort(g_wanted.items, g_wanted.len, sizeof(char *), cmp_str_ptr);

    strlist_t pkgs = {0};
    DIR *dp = opendir("/var/lib/dpkg/info");
    if (!dp) {
        perror("eran-manifest: /var/lib/dpkg/info");
        return 1;
    }

    struct dirent *de;
    char path[PATH_MAX], line[4096];
    while ((de = readdir(dp)) != NULL) {
        size_t nlen = strlen(de->d_name);
        if (nlen <= 5 || strcmp(de->d_name + nlen - 5, ".list") != 0) continue;
        snprintf(path, sizeof(path), "/var/lib/dpkg/info/%s", de->d_name);
        FILE *fp = fopen(path, "r");
        if (!fp) continue;
        int matched = 0;
        while (fgets(line, sizeof(line), fp)) {
            size_t len = strlen(line);
            while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = '\0';
            if (len > 0 && list_contains(&g_wanted, line)) {
                matched = 1;
                break;
            }
        }
        fclose(fp);
        if (matched) {
            char stem[512];
            size_t stem_len = nlen - 5;
            if (stem_len >= sizeof(stem)) stem_len = sizeof(stem) - 1;
            memcpy(stem, de->d_name, stem_len);
            stem[stem_len] = '\0';
            list_push(&pkgs, stem);
        }
    }
    closedir(dp);

    int rc = 0;
    if (pkgs.len > 0) {
        char **dargv = calloc(pkgs.len + 3, sizeof(char *));
        if (!dargv) return 1;
        dargv[0] = "dpkg-query";
        dargv[1] = "-W";
        for (size_t i = 0; i < pkgs.len; i++) dargv[2 + i] = pkgs.items[i];
        dargv[2 + pkgs.len] = NULL;
        rc = eran_spawn_wait(dargv);
        free(dargv);
    }

    for (size_t i = 0; i < g_wanted.len; i++) free(g_wanted.items[i]);
    free(g_wanted.items);
    for (size_t i = 0; i < pkgs.len; i++) free(pkgs.items[i]);
    free(pkgs.items);
    return rc == 0 ? 0 : 1;
}
