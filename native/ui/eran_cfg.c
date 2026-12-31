#define _POSIX_C_SOURCE 200809L

#include "eran_cfg.h"
#include "../tools/eran_sha256.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int eran_cfg_path(char *out, size_t cap) {
    const char *home = getenv("HOME");
    if (!home || !home[0]) home = "/home/eran";
    int n = snprintf(out, cap, "%s/.config/Eran/Desktop.conf", home);
    return (n > 0 && (size_t)n < cap) ? 0 : -1;
}

int eran_cfg_get(const char *key, char *out, size_t cap, const char *def_val) {
    if (!out || cap == 0) return -1;
    snprintf(out, cap, "%s", def_val ? def_val : "");
    char path[PATH_MAX];
    if (eran_cfg_path(path, sizeof(path)) != 0) return -1;
    FILE *fp = fopen(path, "r");
    if (!fp) return 0;

    char line[4096];
    size_t klen = strlen(key);
    while (fgets(line, sizeof(line), fp)) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = '\0';
        if (strncmp(line, key, klen) == 0 && line[klen] == '=') {
            snprintf(out, cap, "%s", line + klen + 1);
            fclose(fp);
            return 1;
        }
    }
    fclose(fp);
    return 0;
}

int eran_cfg_set(const char *key, const char *val) {
    char path[PATH_MAX], dir[PATH_MAX];
    if (eran_cfg_path(path, sizeof(path)) != 0) return -1;
    snprintf(dir, sizeof(dir), "%s", path);
    char *slash = strrchr(dir, '/');
    if (slash) {
        *slash = '\0';
        if (eran_mkdir_p(dir, 0755) != 0) return -1;
    }

    typedef struct { char *k; char *v; } kv_t;
    kv_t entries[128];
    size_t count = 0;
    int replaced = 0;

    FILE *fp = fopen(path, "r");
    if (fp) {
        char line[4096];
        while (fgets(line, sizeof(line), fp)) {
            size_t len = strlen(line);
            while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = '\0';
            if (!line[0] || line[0] == '[') continue;
            char *eq = strchr(line, '=');
            if (!eq) continue;
            *eq = '\0';
            if (strcmp(line, key) == 0) {
                if (!replaced && count < 128) {
                    entries[count].k = strdup(key);
                    entries[count].v = strdup(val ? val : "");
                    count++;
                    replaced = 1;
                }
            } else if (count < 128) {
                entries[count].k = strdup(line);
                entries[count].v = strdup(eq + 1);
                count++;
            }
        }
        fclose(fp);
    }
    if (!replaced && count < 128) {
        entries[count].k = strdup(key);
        entries[count].v = strdup(val ? val : "");
        count++;
    }

    char tmp[PATH_MAX + 32];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE *out = fopen(tmp, "w");
    if (!out) {
        for (size_t i = 0; i < count; i++) { free(entries[i].k); free(entries[i].v); }
        return -1;
    }
    fputs("[General]\n", out);
    for (size_t i = 0; i < count; i++) {
        fprintf(out, "%s=%s\n", entries[i].k, entries[i].v);
        free(entries[i].k);
        free(entries[i].v);
    }
    if (fclose(out) != 0 || rename(tmp, path) != 0) {
        remove(tmp);
        return -1;
    }
    return 0;
}
