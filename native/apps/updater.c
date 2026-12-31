#define _POSIX_C_SOURCE 200809L

#include "eran_cfg.h"
#include "eran_ui.h"
#include "eran_util.h"
#include "../tools/eran_sha256.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/statvfs.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    char name[96];
    char ver[96];
} pkg_row_t;

typedef struct {
    pkg_row_t *pkgs;
    size_t pkg_len;
    size_t *filtered;
    size_t filtered_len;
    eran_input_t filter;

    int tab; /* 0 = Packages, 1 = Recovery */
    int scroll_y;
    int total_h;
    char subtitle[160];

    pthread_mutex_t lock;
    int checking;
    int debian, installed, refresh, joinable;
    pthread_t worker;
    int needs_redraw;
    char mirror_msg[256];
    char rec_log[8192];
} updater_state_t;

enum {
    ID_TAB_PKGS = 1,
    ID_TAB_REC = 2,
    ID_CHECK = 3,
    ID_REPAIR = 4,
    ID_RESET_CFG = 5,
    ID_BUNDLE = 6,
    ID_FILTER = 7, ID_APT_REFRESH = 8
};

static void updater_filter(updater_state_t *st) {
    st->filtered_len = 0;
    if (!st->pkgs || st->pkg_len == 0) return;
    free(st->filtered);
    st->filtered = malloc(st->pkg_len * sizeof(size_t));
    if (!st->filtered) return;
    for (size_t i = 0; i < st->pkg_len; i++) {
        if (!st->filter.buf[0] || eran_strcasestr(st->pkgs[i].name, st->filter.buf)) {
            st->filtered[st->filtered_len++] = i;
        }
    }
}

static void updater_load_packages(updater_state_t *st) {
    static const char *const CANDIDATES[] = {
        "/etc/eran-packages.txt",
        "dist/Eran-OS-2.0-packages.txt",
        "../dist/Eran-OS-2.0-packages.txt"
    };
    char *raw = NULL;
    if (st->debian) {
        const size_t limit = 4 * 1024 * 1024;
        char *argv[] = {"/usr/bin/dpkg-query", "-W", "-f=${db:Status-Abbrev} ${binary:Package} ${Version}\\n", NULL};
        raw = malloc(limit);
        if (!raw || eran_capture_cmd(argv, raw, limit) || strlen(raw) >= limit - 1) {
            free(raw);
            return;
        }
    }
    for (size_t i = 0; !raw && i < 3; i++) {
        if (eran_read_file_alloc(CANDIDATES[i], &raw, NULL) == 0 && raw && raw[0]) break;
        free(raw);
        raw = NULL;
    }
    if (!raw) {
        raw = malloc(65536);
        char *argv[] = {"dpkg-query", "-W", NULL};
        if (!raw || eran_capture_cmd(argv, raw, 65536) != 0) {
            free(raw);
            return;
        }
    }

    size_t cap = 64, n = 0;
    pkg_row_t *arr = malloc(cap * sizeof(*arr));
    if (!arr) {
        free(raw);
        return;
    }
    char *p = raw;
    while (*p) {
        char *nl = strchr(p, '\n');
        if (nl) *nl = '\0';
        char pkg[96], ver[96];
        if ((!st->debian || (strlen(p) > 3 && p[1] == 'i')) &&
            sscanf(st->debian ? p + 3 : p, "%95s %95s", pkg, ver) == 2) {
            if (n == cap) {
                cap *= 2;
                pkg_row_t *next = realloc(arr, cap * sizeof(*arr));
                if (!next) { free(arr); free(raw); return; }
                arr = next;
            }
            snprintf(arr[n].name, 96, "%s", pkg);
            snprintf(arr[n].ver, 96, "%s", ver);
            n++;
        }
        p = nl ? nl + 1 : "";
    }
    free(raw);
    st->pkgs = arr;
    st->pkg_len = n;
    updater_filter(st);
}


static int apt_plan_count(const char *plan) {
    int count = 0;
    for (const char *line = plan; line && *line;) {
        if (!strncmp(line, "Inst ", 5)) count++;
        const char *end = strchr(line, '\n');
        line = end ? end + 1 : NULL;
    }
    return count;
}

static void *mirror_worker(void *arg) {
    updater_state_t *st = arg;
    char msg[256];
    if (st->debian) {
        char *auth[] = {"/usr/bin/pkexec", "/usr/lib/eran/apt-refresh", NULL};
        char *simulate[] = {"/usr/bin/apt-get", "-s", "upgrade", NULL};
        size_t cap = 4 * 1024 * 1024;
        char *plan = malloc(cap);
        if (!plan) snprintf(msg, sizeof(msg), "Not enough memory to preview updates.");
        else if (st->refresh && (!st->installed || eran_capture_cmd(auth, plan, cap)))
            snprintf(msg, sizeof(msg), "Refresh cancelled or failed. Check authorization and network.");
        else if (eran_capture_cmd(simulate, plan, cap) || strlen(plan) >= cap - 1)
            snprintf(msg, sizeof(msg), "Could not read a complete APT upgrade plan.");
        else snprintf(msg, sizeof(msg), "%s • %d packages in upgrade plan",
                      st->refresh ? "Refreshed" : "Cached indexes", apt_plan_count(plan));
        free(plan);
    } else {
        char out[4096];
        char *argv[] = {"curl", "-fsSI", "--max-time", "6", "-A", "Eran-Updater/2.0",
                        "https://archive.ubuntu.com/ubuntu/", NULL};
        snprintf(msg, sizeof(msg), "%s", eran_capture_cmd(argv, out, sizeof(out)) ?
                 "Mirror unavailable. Check network access." : "Ubuntu mirror reachable over HTTPS.");
    }
    pthread_mutex_lock(&st->lock);
    snprintf(st->mirror_msg, sizeof(st->mirror_msg), "%s", msg);
    st->checking = 0;
    st->needs_redraw = 1;
    pthread_mutex_unlock(&st->lock);
    return NULL;
}

static void append_rec_log(updater_state_t *st, const char *msg) {
    size_t cur = strlen(st->rec_log);
    if (cur + strlen(msg) + 2 < sizeof(st->rec_log)) {
        snprintf(st->rec_log + cur, sizeof(st->rec_log) - cur, "%s%s", cur ? "\n" : "", msg);
    }
}

static void repair_user_folders(updater_state_t *st) {
    static const char *const RELS[] = {
        "Desktop", "Documents", "Downloads", ".cache/fontconfig",
        ".config/Eran", ".local/share/Trash/files", ".local/share/Trash/info"
    };
    const char *home = getenv("HOME");
    if (!home || !home[0]) home = "/home/eran";
    int created = 0;
    for (size_t i = 0; i < sizeof(RELS) / sizeof(RELS[0]); i++) {
        char path[PATH_MAX];
        snprintf(path, sizeof(path), "%s/%s", home, RELS[i]);
        if (access(path, F_OK) != 0 && eran_mkdir_p(path, 0755) == 0) created++;
    }
    if (created) {
        char msg[128];
        snprintf(msg, sizeof(msg), "Created %d missing standard user folder(s).", created);
        append_rec_log(st, msg);
    } else {
        append_rec_log(st, "All standard user directories are intact.");
    }
}

static void reset_desktop_config(updater_state_t *st) {
    char path[PATH_MAX], bak[PATH_MAX + 16];
    if (eran_cfg_path(path, sizeof(path)) != 0 || access(path, F_OK) != 0) {
        append_rec_log(st, "No saved Desktop.conf found (already using defaults).");
        return;
    }
    snprintf(bak, sizeof(bak), "%s.bak", path);
    FILE *in = fopen(path, "rb");
    FILE *out = fopen(bak, "wb");
    if (in && out) {
        char buf[4096];
        size_t n;
        while ((n = fread(buf, 1, sizeof(buf), in)) > 0) fwrite(buf, 1, n, out);
    }
    if (in) fclose(in);
    if (out) fclose(out);
    unlink(path);
    append_rec_log(st, "Backed up Desktop.conf to .bak and reset desktop preferences.");
}

static void export_bundle(updater_state_t *st) {
    const char *home = getenv("HOME");
    if (!home || !home[0]) home = "/home/eran";
    char dir[PATH_MAX], dest[PATH_MAX + 64];
    snprintf(dir, sizeof(dir), "%s/Documents", home);
    eran_mkdir_p(dir, 0755);
    snprintf(dest, sizeof(dest), "%s/eran-support-bundle.txt", dir);
    FILE *fp = fopen(dest, "w");
    if (!fp) {
        append_rec_log(st, "Export failed.");
        return;
    }
    struct utsname uts = {0};
    uname(&uts);
    fprintf(fp, "=== Kernel ===\n%s %s %s\n\n", uts.sysname, uts.release, uts.machine);
    static const char *const LOGS[] = {"/etc/os-release", "/proc/mounts", "/proc/meminfo", "/etc/resolv.conf"};
    for (size_t i = 0; i < 4; i++) {
        char *txt = NULL;
        if (eran_read_file_alloc(LOGS[i], &txt, NULL) == 0 && txt) {
            fprintf(fp, "=== %s ===\n%s\n\n", LOGS[i], txt);
            free(txt);
        }
    }
    fclose(fp);
    char msg[PATH_MAX + 96];
    snprintf(msg, sizeof(msg), "Exported support bundle to %s", dest);
    append_rec_log(st, msg);
}

static const char *pkg_cell(int row, int col, char *buf, size_t cap, void *user) {
    (void)buf;
    (void)cap;
    updater_state_t *st = (updater_state_t *)user;
    const pkg_row_t *r = &st->pkgs[st->filtered[row]];
    return col == 0 ? r->name : r->ver;
}

static void updater_draw(eran_win_t *win, cairo_t *cr, int w, int h, void *user) {
    updater_state_t *st = (updater_state_t *)user;
    int pad = 16;
    eran_draw_text(cr, (eran_rect_t){pad, pad, w - pad * 2, 24},
                   "Eran OS 2.0 · System Updates & Recovery", 18.0, 1, ERAN_ALIGN_LEFT, ERAN_COL_FG, 0);
    eran_draw_text(cr, (eran_rect_t){pad, pad + 26, w - pad * 2, 18},
                   st->subtitle, 12.0, 0, ERAN_ALIGN_LEFT, ERAN_COL_MUTED, 0);

    int ty = pad + 56;
    eran_draw_button(win, cr, (eran_rect_t){pad, ty, 150, 34},
                     "Packages", ERAN_BTN_TAB, ID_TAB_PKGS, st->tab == 0, 13.0);
    eran_draw_button(win, cr, (eran_rect_t){pad + 158, ty, 150, 34},
                     "Recovery", ERAN_BTN_TAB, ID_TAB_REC, st->tab == 1, 13.0);

    if (st->installed) eran_draw_button(win, cr, (eran_rect_t){w - pad - 180, ty, 180, 34},
        "Refresh APT Indexes", ERAN_BTN_DEFAULT, ID_APT_REFRESH, 0, 12.5);
    if (st->tab == 0) {
        int ry = ty + 46;
        pthread_mutex_lock(&st->lock);
        char msg[256];
        snprintf(msg, sizeof(msg), "%s", st->mirror_msg);
        int checking = st->checking;
        pthread_mutex_unlock(&st->lock);

        eran_draw_text(cr, (eran_rect_t){pad, ry, w - pad * 2 - 200, 34},
                       msg, 12.5, 0, ERAN_ALIGN_LEFT, ERAN_COL_MUTED, 0);
        eran_draw_button(win, cr, (eran_rect_t){w - pad - 190, ry, 190, 34},
                         checking ? "Checking…" : st->debian ? "Preview Upgrades" : "Check Upstream Mirror",
                         ERAN_BTN_PRIMARY, ID_CHECK, 0, 12.5);

        eran_input_draw(win, cr, (eran_rect_t){pad, ry + 44, w - pad * 2, 34},
                        &st->filter, ID_FILTER, 13.0, ERAN_ALIGN_LEFT);

        static const char *const HDRS[2] = {"Package", "Version"};
        static const int WIDTHS[2] = {0, 240};
        eran_rect_t tr = {pad, ry + 88, w - pad * 2, h - (ry + 88) - pad};
        eran_draw_table(win, cr, tr, 2, HDRS, WIDTHS, (int)st->filtered_len,
                        pkg_cell, st, -1, st->scroll_y, 0, &st->total_h);
    } else {
        int ry = ty + 46;
        eran_draw_button(win, cr, (eran_rect_t){pad, ry, 165, 36},
                         "Repair User Folders", ERAN_BTN_DEFAULT, ID_REPAIR, 0, 12.5);
        eran_draw_button(win, cr, (eran_rect_t){pad + 175, ry, 175, 36},
                         "Reset Desktop Config", ERAN_BTN_DEFAULT, ID_RESET_CFG, 0, 12.5);
        eran_draw_button(win, cr, (eran_rect_t){pad + 360, ry, 185, 36},
                         "Export Support Bundle", ERAN_BTN_PRIMARY, ID_BUNDLE, 0, 12.5);

        eran_rect_t lr = {pad, ry + 48, w - pad * 2, h - (ry + 48) - pad};
        st->scroll_y = eran_draw_text_view(win, cr, lr, st->rec_log, 12.5, 1, st->scroll_y, &st->total_h);
    }
}

static void updater_click(eran_win_t *win, int id, int x, int y, int button, void *user) {
    (void)x;
    (void)y;
    if (button != 1) return;
    updater_state_t *st = (updater_state_t *)user;
    if (id == ID_TAB_PKGS) {
        st->tab = 0;
        st->scroll_y = 0;
    } else if (id == ID_TAB_REC) {
        st->tab = 1;
        st->scroll_y = 0;
    } else if (id == ID_CHECK || (id == ID_APT_REFRESH && st->installed)) {
        pthread_mutex_lock(&st->lock);
        if (!st->checking) {
            if (st->joinable) pthread_join(st->worker, NULL);
            st->checking = 1;
            st->refresh = id == ID_APT_REFRESH;
            snprintf(st->mirror_msg, sizeof(st->mirror_msg), "%s",
                     st->refresh ? "Waiting for authorization and APT…" : "Checking…");
            st->joinable = pthread_create(&st->worker, NULL, mirror_worker, st) == 0;
            if (!st->joinable) {
                st->checking = 0;
                snprintf(st->mirror_msg, sizeof(st->mirror_msg), "Could not start the check.");
            }
        }
        pthread_mutex_unlock(&st->lock);
    } else if (id == ID_REPAIR) {
        repair_user_folders(st);
    } else if (id == ID_RESET_CFG) {
        reset_desktop_config(st);
    } else if (id == ID_BUNDLE) {
        export_bundle(st);
    }
    eran_win_invalidate(win);
}

static void updater_key(eran_win_t *win, int special_key, const char *utf8, unsigned mods, void *user) {
    updater_state_t *st = (updater_state_t *)user;
    if (st->tab == 0 && eran_input_handle_key(&st->filter, special_key, utf8, mods)) {
        st->scroll_y = 0;
        updater_filter(st);
        eran_win_invalidate(win);
    }
}

static void updater_scroll(eran_win_t *win, int delta_y, int x, int y, void *user) {
    (void)x;
    (void)y;
    updater_state_t *st = (updater_state_t *)user;
    st->scroll_y += delta_y;
    if (st->scroll_y < 0) st->scroll_y = 0;
    eran_win_invalidate(win);
}

static void updater_timer(eran_win_t *win, void *user) {
    updater_state_t *st = (updater_state_t *)user;
    pthread_mutex_lock(&st->lock);
    int dirty = st->needs_redraw;
    st->needs_redraw = 0;
    pthread_mutex_unlock(&st->lock);
    if (dirty) eran_win_invalidate(win);
}

static eran_win_t *updater_create_window(updater_state_t *st, unsigned flags) {
    memset(st, 0, sizeof(*st));
    pthread_mutex_init(&st->lock, NULL);
    eran_input_init(&st->filter, "Filter staged/installed packages…");
    st->filter.focused = 1;
    snprintf(st->mirror_msg, sizeof(st->mirror_msg),
             "Click \"Check Upstream Mirror\" to verify HTTPS repository connectivity.");

    struct utsname uts = {0};
    uname(&uts);
    struct statvfs vfs = {0};
    statvfs("/", &vfs);
    unsigned long long free_mib = ((unsigned long long)vfs.f_bavail * (unsigned long long)vfs.f_frsize) >> 20;
    const char *env_inst = getenv("ERAN_INSTALLED");
    const char *mode = (env_inst && strcmp(env_inst, "1") == 0) ? "Installed Disk" : "Live / Local Session";
    snprintf(st->subtitle, sizeof(st->subtitle), "%s  ·  Kernel %.48s  ·  Root free: %llu MiB",
             mode, uts.release, free_mib);

    st->debian = access("/usr/lib/eran/apt-refresh", X_OK) == 0;
    st->installed = st->debian && access("/run/live/medium", F_OK) != 0;
    if (st->debian) snprintf(st->mirror_msg, sizeof(st->mirror_msg), "Preview uses local APT indexes. No changes are applied.");
    updater_load_packages(st);

    eran_callbacks_t cbs = {
        .on_draw = updater_draw,
        .on_click = updater_click,
        .on_key = updater_key,
        .on_scroll = updater_scroll,
        .on_timer = updater_timer,
        .user = st
    };
    eran_win_t *win = eran_win_create("Eran Updater & Recovery", 820, 540, 620, 420, flags, &cbs);
    if (win && !(flags & ERAN_WIN_OFFSCREEN)) {
        char icon[512];
        if (eran_find_asset("store.svg", icon, sizeof(icon))) eran_win_set_icon_svg(win, icon);
        eran_win_set_timer(win, 500);
    }
    return win;
}

#ifndef ERAN_APP_LIB
int main(void) {
    updater_state_t st;
    eran_win_t *win = updater_create_window(&st, ERAN_WIN_NORMAL);
    if (!win) return 1;
    eran_win_run(win);
    if (st.joinable) pthread_join(st.worker, NULL);
    free(st.pkgs);
    free(st.filtered);
    pthread_mutex_destroy(&st.lock);
    eran_win_destroy(win);
    return 0;
}
#endif
