#define _POSIX_C_SOURCE 200809L

#include "eran_cfg.h"
#include "eran_ui.h"
#include "eran_util.h"
#include "../tools/eran_sha256.h"

#include <ctype.h>
#include <dirent.h>
#include <limits.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

enum {
    POPUP_NONE = 0,
    POPUP_COMMANDS = 1,
    POPUP_LAUNCHER = 2,
    POPUP_SETTINGS = 3,
    POPUP_CALENDAR = 4,
    POPUP_WINDOWS = 5,
    POPUP_FOCUS = 6,
    POPUP_NOTES = 7,
    POPUP_POWER = 8
};

enum {
    SET_APPEARANCE = 0,
    SET_DOCK = 1,
    SET_SYSTEM = 2,
    SET_ABOUT = 3,
    SET_KEYBOARD = 4
};

enum {
    DID_CLOSE_POPUP = 1,
    DID_OPEN_SETTINGS = 2,
    DID_OPEN_LAUNCHER = 3,
    DID_OPEN_WINDOWS = 4,
    DID_OPEN_COMMANDS = 5,
    DID_CYCLE_WALL = 6,
    DID_OPEN_POWER = 7,
    DID_OPEN_CALENDAR = 8,
    DID_OPEN_FOCUS = 9,
    DID_OPEN_NOTES = 10,
    DID_FOCUS_TOGGLE = 11,
    DID_FOCUS_RESET = 12,
    DID_INPUT_PRIMARY = 13,
    DID_POWER_REBOOT = 14,
    DID_POWER_OFF = 15,
    DID_CLOCK_12 = 20,
    DID_CLOCK_24 = 21,
    DID_CLOCK_HID = 22,
    DID_EDGE_LEFT = 23,
    DID_EDGE_BOT = 24,
    DID_EDGE_RIGHT = 25,
    DID_SZ_SM = 26,
    DID_SZ_MD = 27,
    DID_SZ_LG = 28,
    DID_KB_US = 30,
    DID_KB_GB = 31,
    DID_KB_IN = 32,
    DID_SET_TAB_BASE = 40,
    DID_WALL_BASE = 50,
    DID_ACCENT_BASE = 60,
    DID_DOCK_BASE = 80,
    DID_CMD_BASE = 120,
    DID_SYS_TOOL_BASE = 400,
    DID_WIN_ITEM_BASE = 440
};

typedef struct {
    char name[96];
    char exec_cmd[256];
    char icon_name[64];
} desktop_app_t;

typedef struct {
    char id[32];
    char title[128];
} x_win_t;

typedef struct {
    int session;
    int ram_mode;
    int offscreen;
    int exit_code;

    eran_win_t *wall_win;
    eran_win_t *panel_win;
    eran_win_t *dock_win;
    eran_win_t *popup_win;

    int scr_w;
    int scr_h;

    /* Preferences */
    char wall_path[PATH_MAX];
    char accent_name[32];
    uint32_t accent_rgb;
    char edge[16];     /* Left, Bottom, Right */
    int dock_size;     /* 36, 48, 56 */
    char clock_mode[16]; /* 12-hour, 24-hour, Hidden */
    char keyboard[16]; /* us, gb, us,in */
    char kb_err[128];
    char quick_note[2048];

    /* Cached artwork surfaces */
    cairo_surface_t *wall_img;
    int wall_w;
    int wall_h;
    cairo_surface_t *thumb_img[3];
    int thumb_w[3];
    int thumb_h[3];

    /* Live status */
    char clock_str[24];
    char time_str[16];
    char date_str[48];
    int day_num;
    char battery_str[16];
    char wmctrl_lx[4096];
    int printed_ready;

    /* Focus timer */
    int focus_left;
    int focus_running;

    /* Popup state */
    int popup_kind;
    int settings_page;
    eran_input_t search_in;
    eran_input_t kb_test_in;
    eran_input_t note_in;
    int cmd_selected;

    /* Discovered .desktop apps */
    desktop_app_t apps[256];
    int app_count;
    int filtered_apps[256];
    int filtered_count;

    /* Open windows */
    x_win_t xwins[32];
    int xwin_count;
} desktop_state_t;

static volatile sig_atomic_t g_pending_sig = 0;

static void on_posix_sig(int sig) {
    g_pending_sig = sig;
}

static const struct { const char *name; uint32_t rgb; } ACCENTS[8] = {
    {"Ember", 0xda542aU}, {"Ocean", 0x307ce5U}, {"Iris", 0x8369edU}, {"Berry", 0xbc4996U},
    {"Rose", 0xd84b65U}, {"Amber", 0xd06724U}, {"Pine", 0x198964U}, {"Lagoon", 0x148eacU}
};

static const struct { const char *file; const char *title; } WALL_PRESETS[3] = {
    {"afterglow.png", "Afterglow"},
    {"horizon.png", "Horizon"},
    {"alpine.png", "Alpine"}
};

static const struct { const char *code; const char *label; } KB_LAYOUTS[3] = {
    {"us", "English (US)"},
    {"gb", "English (UK)"},
    {"us,in", "English + Hindi (InScript)"}
};

static const char *match_app_icon(const char *name, const char *exec_cmd) {
    static const struct { const char *tok; const char *art; } MAP[] = {
        {"eran-files", "files"}, {"this pc", "files"}, {"files", "files"},
        {"trash", "archive"}, {"terminal", "terminal"}, {"xterm", "terminal"},
        {"calc", "calc"}, {"task", "monitor"}, {"monitor", "monitor"},
        {"device", "radio"}, {"radio", "radio"}, {"photos", "photos"},
        {"updater", "store"}, {"store", "store"}, {"install", "eran"},
        {"assistant", "eran"}, {"editor", "editor"}, {"web", "web"},
        {"music", "music"}, {"settings", "settings"}
    };
    char low[320];
    snprintf(low, sizeof(low), "%s %s", name, exec_cmd);
    for (size_t i = 0; low[i]; i++) low[i] = (char)tolower((unsigned char)low[i]);
    for (size_t i = 0; i < sizeof(MAP) / sizeof(MAP[0]); i++) {
        if (strstr(low, MAP[i].tok)) return MAP[i].art;
    }
    return "generic";
}

static int cmp_app_ci(const void *a, const void *b) {
    return strcasecmp(((const desktop_app_t *)a)->name, ((const desktop_app_t *)b)->name);
}

static void scan_desktop_dir(desktop_state_t *st, const char *dir_path) {
    DIR *dp = opendir(dir_path);
    if (!dp) return;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL && st->app_count < 248) {
        size_t nl = strlen(de->d_name);
        if (nl < 9 || strcmp(de->d_name + nl - 8, ".desktop") != 0) continue;
        char full[PATH_MAX];
        snprintf(full, sizeof(full), "%s/%.255s", dir_path, de->d_name);
        FILE *fp = fopen(full, "r");
        if (!fp) continue;
        char name[96] = "", exec_cmd[256] = "", icon[64] = "";
        int no_disp = 0, in_entry = 0;
        char line[512];
        while (fgets(line, sizeof(line), fp)) {
            size_t l = strlen(line);
            while (l > 0 && (line[l - 1] == '\n' || line[l - 1] == '\r')) line[--l] = '\0';
            if (line[0] == '[') { in_entry = (strcmp(line, "[Desktop Entry]") == 0); continue; }
            if (!in_entry) continue;
            if (strncmp(line, "Name=", 5) == 0 && !name[0]) snprintf(name, sizeof(name), "%.95s", line + 5);
            else if (strncmp(line, "Exec=", 5) == 0 && !exec_cmd[0]) snprintf(exec_cmd, sizeof(exec_cmd), "%.255s", line + 5);
            else if (strncmp(line, "Icon=", 5) == 0 && !icon[0]) snprintf(icon, sizeof(icon), "%.63s", line + 5);
            else if (strcmp(line, "NoDisplay=true") == 0 || strcmp(line, "Hidden=true") == 0) no_disp = 1;
        }
        fclose(fp);
        if (!no_disp && name[0] && exec_cmd[0]) {
            desktop_app_t *a = &st->apps[st->app_count++];
            snprintf(a->name, sizeof(a->name), "%s", name);
            snprintf(a->exec_cmd, sizeof(a->exec_cmd), "%s", exec_cmd);
            snprintf(a->icon_name, sizeof(a->icon_name), "%s", icon[0] ? icon : match_app_icon(name, exec_cmd));
        }
    }
    closedir(dp);
}

static void refresh_apps(desktop_state_t *st) {
    st->app_count = 0;
    scan_desktop_dir(st, "/usr/share/applications");
    const char *home = getenv("HOME");
    if (home && home[0]) {
        char local[PATH_MAX];
        snprintf(local, sizeof(local), "%.3800s/.local/share/applications", home);
        scan_desktop_dir(st, local);
    }
    if (st->app_count > 1) qsort(st->apps, (size_t)st->app_count, sizeof(st->apps[0]), cmp_app_ci);
    static const struct { const char *name; const char *cmd; const char *icon; } BUILTINS[] = {
        {"Keyboard layout", "@keyboard", "editor"},
        {"Appearance", "@appearance", "desktop"},
        {"Dock settings", "@dock", "dock"},
        {"Focus timer", "@focus", "focus"},
        {"Quick notes", "@notes", "notes"},
        {"Switch wallpaper", "@cycle", "swap"},
        {"Toggle high contrast text", "@contrast", "settings"},
        {"Lock screen", "@lock", "settings"},
    };
    for (size_t i = 0; i < sizeof(BUILTINS) / sizeof(BUILTINS[0]) && st->app_count < 256; i++) {
        if (!strcmp(BUILTINS[i].cmd, "@lock") &&
            (st->ram_mode || access("/run/live/medium", F_OK) == 0 ||
             access("/usr/lib/eran/apt-refresh", X_OK) || access("/usr/bin/i3lock", X_OK) ||
             access("/etc/pam.d/i3lock", R_OK))) continue;
        desktop_app_t *a = &st->apps[st->app_count++];
        snprintf(a->name, sizeof(a->name), "%s", BUILTINS[i].name);
        snprintf(a->exec_cmd, sizeof(a->exec_cmd), "%s", BUILTINS[i].cmd);
        snprintf(a->icon_name, sizeof(a->icon_name), "%s", BUILTINS[i].icon);
    }
}

static void launch_cmd_line(const char *raw_cmd) {
    if (!raw_cmd || !raw_cmd[0]) return;
    char buf[512];
    snprintf(buf, sizeof(buf), "%s", raw_cmd);
    char *argv[16];
    int argc = 0;
    char *save = NULL;
    for (char *tok = strtok_r(buf, " \t", &save); tok && argc < 15; tok = strtok_r(NULL, " \t", &save)) {
        if (tok[0] == '%') continue;
        argv[argc++] = tok;
    }
    argv[argc] = NULL;
    if (argc > 0) eran_spawn_detached(argv);
}

static void apply_accent(desktop_state_t *st, const char *name) {
    for (size_t i = 0; i < 8; i++) {
        if (strcmp(ACCENTS[i].name, name) == 0) {
            snprintf(st->accent_name, sizeof(st->accent_name), "%s", ACCENTS[i].name);
            st->accent_rgb = ACCENTS[i].rgb;
            return;
        }
    }
    snprintf(st->accent_name, sizeof(st->accent_name), "Ember");
    st->accent_rgb = 0xda542aU;
}

static int apply_keyboard_layout(desktop_state_t *st, const char *layout) {
    int valid = 0;
    for (size_t i = 0; i < 3; i++) {
        if (strcmp(KB_LAYOUTS[i].code, layout) == 0) valid = 1;
    }
    if (!valid) {
        snprintf(st->kb_err, sizeof(st->kb_err), "Unsupported keyboard layout");
        return -1;
    }
    if (!st->session || st->offscreen) {
        snprintf(st->keyboard, sizeof(st->keyboard), "%s", layout);
        st->kb_err[0] = '\0';
        return 0;
    }
    char *argv_plain[] = {"setxkbmap", "-layout", (char *)layout, "-option", "", NULL};
    char *argv_grp[] = {"setxkbmap", "-layout", (char *)layout, "-option", "", "-option", "grp:alt_shift_toggle", NULL};
    char **argv = strchr(layout, ',') ? argv_grp : argv_plain;
    if (eran_spawn_wait(argv) != 0) {
        snprintf(st->kb_err, sizeof(st->kb_err), "Layout could not be applied. Try English (US).");
        return -1;
    }
    char qout[1024];
    char *qargv[] = {"setxkbmap", "-query", NULL};
    if (eran_capture_cmd(qargv, qout, sizeof(qout)) == 0 && strstr(qout, layout)) {
        snprintf(st->keyboard, sizeof(st->keyboard), "%s", layout);
        st->kb_err[0] = '\0';
        eran_cfg_set("keyboard", layout);
        return 0;
    }
    snprintf(st->kb_err, sizeof(st->kb_err), "The X server did not confirm the selected layout.");
    return -1;
}

static int set_wallpaper(desktop_state_t *st, const char *path) {
    if (!path || !path[0]) return 0;
    int iw = 0, ih = 0;
    cairo_surface_t *s = eran_load_image(path, &iw, &ih);
    if (!s) return 0;
    if (st->wall_img) cairo_surface_destroy(st->wall_img);
    st->wall_img = s;
    st->wall_w = iw;
    st->wall_h = ih;
    snprintf(st->wall_path, sizeof(st->wall_path), "%s", path);
    if (st->session) eran_cfg_set("wall", st->wall_path);
    if (st->wall_win) eran_win_invalidate(st->wall_win);
    return 1;
}

static void cycle_wallpaper(desktop_state_t *st) {
    int cur = -1;
    for (int i = 0; i < 3; i++) {
        char cand[512];
        if (eran_find_asset(WALL_PRESETS[i].file, cand, sizeof(cand)) &&
            strcmp(st->wall_path, cand) == 0) {
            cur = i;
            break;
        }
    }
    int next = (cur + 1) % 3;
    char next_p[512];
    if (eran_find_asset(WALL_PRESETS[next].file, next_p, sizeof(next_p))) set_wallpaper(st, next_p);
}

static void tick_status(desktop_state_t *st) {
    time_t now = time(NULL);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    st->day_num = tm_now.tm_mday;
    int is_12 = strcmp(st->clock_mode, "12-hour") == 0;
    strftime(st->clock_str, sizeof(st->clock_str), is_12 ? "%I:%M %p" : "%H:%M", &tm_now);
    strftime(st->time_str, sizeof(st->time_str), is_12 ? "%I:%M" : "%H:%M", &tm_now);
    strftime(st->date_str, sizeof(st->date_str), "%A   /   %d %b", &tm_now);
    for (size_t i = 0; st->date_str[i]; i++) st->date_str[i] = (char)toupper((unsigned char)st->date_str[i]);

    if (st->focus_running && st->focus_left > 0) {
        st->focus_left--;
        if (st->focus_left == 0) st->focus_running = 0;
    }

    if (st->session && !st->offscreen) {
        st->battery_str[0] = '\0';
        DIR *dp = opendir("/sys/class/power_supply");
        if (dp) {
            struct dirent *de;
            while ((de = readdir(dp)) != NULL) {
                if (strncmp(de->d_name, "BAT", 3) != 0) continue;
                char p[320], cap[16];
                snprintf(p, sizeof(p), "/sys/class/power_supply/%.64s/capacity", de->d_name);
                if (eran_read_trimmed(p, cap, sizeof(cap)) > 0) {
                    snprintf(st->battery_str, sizeof(st->battery_str), "%.8s%%", cap);
                    break;
                }
            }
            closedir(dp);
        }
        char *wm_a[] = {"wmctrl", "-lx", NULL};
        eran_capture_cmd(wm_a, st->wmctrl_lx, sizeof(st->wmctrl_lx));
        for (size_t i = 0; st->wmctrl_lx[i]; i++) st->wmctrl_lx[i] = (char)tolower((unsigned char)st->wmctrl_lx[i]);

        if (!st->printed_ready && st->ram_mode) {
            st->printed_ready = 1;
            printf("ERAN_EDE %u [", (unsigned)getuid());
            int first = 1;
            for (int i = 0; i < st->app_count; i++) {
                if (st->apps[i].exec_cmd[0] == '@') continue;
                printf("%s'%s'", first ? "" : ", ", st->apps[i].name);
                first = 0;
            }
            printf("]\n");
            fflush(stdout);
        }
    }
}

static void draw_svg_at(cairo_t *cr, const char *svg_rel, int x, int y, int sz) {
    char p[512];
    if (!eran_find_asset(svg_rel, p, sizeof(p))) return;
    cairo_surface_t *s = eran_load_svg(p, sz, sz);
    if (!s) return;
    cairo_set_source_surface(cr, s, x, y);
    cairo_paint(cr);
    cairo_surface_destroy(s);
}

static void layout_dock_and_panel(desktop_state_t *st) {
    if (!st->session || st->offscreen) return;
    int sw = st->scr_w, sh = st->scr_h;
    eran_win_move_resize(st->wall_win, 0, 0, sw, sh);
    eran_win_move_resize(st->panel_win, 0, 0, sw, 38);
    eran_win_set_strut(st->panel_win, 0, 0, 38, 0);

    int unit = st->dock_size;
    if (strcmp(st->edge, "Bottom") != 0) {
        int lim = (sh - 98) / 9 - 10;
        if (unit > lim) unit = lim;
    }
    if (unit < 30) unit = 30;
    int n_pins = st->ram_mode ? 7 : 9;
    int span = 16 + n_pins * (unit + 10) + 18;
    int thick = unit + 20;

    if (strcmp(st->edge, "Bottom") == 0) {
        eran_win_move_resize(st->dock_win, (sw - span) / 2, sh - thick - 14, span, thick);
        eran_win_set_strut(st->dock_win, 0, 0, 0, (unsigned long)(thick + 22));
    } else if (strcmp(st->edge, "Left") == 0) {
        eran_win_move_resize(st->dock_win, 14, (sh - span + 38) / 2, thick, span);
        eran_win_set_strut(st->dock_win, (unsigned long)(thick + 22), 0, 0, 0);
    } else {
        eran_win_move_resize(st->dock_win, sw - thick - 14, (sh - span + 38) / 2, thick, span);
        eran_win_set_strut(st->dock_win, 0, (unsigned long)(thick + 22), 0, 0);
    }
}

static void open_popup(desktop_state_t *st, int kind, int settings_page) {
    st->popup_kind = kind;
    if (kind == POPUP_SETTINGS && settings_page >= 0) st->settings_page = settings_page;
    if (kind == POPUP_COMMANDS) {
        refresh_apps(st);
        eran_input_clear(&st->search_in);
        st->search_in.focused = 1;
        st->cmd_selected = 0;
    } else if (kind == POPUP_LAUNCHER) {
        refresh_apps(st);
        eran_input_clear(&st->search_in);
        st->search_in.focused = 1;
    } else if (kind == POPUP_WINDOWS && st->session && !st->offscreen) {
        char out[8192];
        char *argv[] = {"wmctrl", "-l", NULL};
        st->xwin_count = 0;
        if (eran_capture_cmd(argv, out, sizeof(out)) == 0) {
            char *p = out;
            while (*p && st->xwin_count < 32) {
                char *nl = strchr(p, '\n');
                if (nl) *nl = '\0';
                char id[32], desk[16], host[64], title[128];
                if (sscanf(p, "%31s %15s %63s %127[^\n]", id, desk, host, title) == 4 &&
                    strcmp(desk, "-1") != 0 && title[0]) {
                    snprintf(st->xwins[st->xwin_count].id, 32, "%s", id);
                    snprintf(st->xwins[st->xwin_count].title, 128, "%s", title);
                    st->xwin_count++;
                }
                p = nl ? nl + 1 : "";
            }
        }
    }

    if (st->popup_win && !st->offscreen) {
        int pw = 548, ph = 421, px = 0, py = 46;
        if (kind == POPUP_LAUNCHER) { pw = 704; ph = 506; }
        else if (kind == POPUP_SETTINGS) { pw = 762; ph = 510; }
        else if (kind == POPUP_CALENDAR) { pw = 395; ph = 340; }
        else if (kind == POPUP_WINDOWS) { pw = 410; ph = 340; px = 14; }
        else if (kind == POPUP_FOCUS) { pw = 340; ph = 240; }
        else if (kind == POPUP_NOTES) { pw = 460; ph = 320; }
        else if (kind == POPUP_POWER) { pw = 290; ph = 228; px = st->scr_w - pw - 14; }

        if (px == 0) {
            px = (st->scr_w - pw) / 2;
            py = (st->scr_h - ph - 30) / 2;
            if (py < 44) py = 44;
        }
        eran_win_move_resize(st->popup_win, px, py, pw, ph);
        eran_win_show(st->popup_win, 1);
    }
    if (st->wall_win) eran_win_invalidate(st->wall_win);
}

static void dismiss_popup(desktop_state_t *st) {
    st->popup_kind = POPUP_NONE;
    if (st->popup_win && !st->offscreen) eran_win_show(st->popup_win, 0);
    if (st->wall_win) eran_win_invalidate(st->wall_win);
}

static void draw_panel(eran_win_t *win, cairo_t *cr, int w, int h, void *user);
static void draw_dock(eran_win_t *win, cairo_t *cr, int w, int h, void *user);
static void draw_popup(eran_win_t *win, cairo_t *cr, int w, int h, void *user);

static void draw_wall_canvas(eran_win_t *win, cairo_t *cr, int w, int h, void *user) {
    desktop_state_t *st = (desktop_state_t *)user;
    if (st->wall_img && st->wall_w > 0 && st->wall_h > 0) {
        double scale = (double)w / st->wall_w;
        if ((double)h / st->wall_h > scale) scale = (double)h / st->wall_h;
        double dw = st->wall_w * scale, dh = st->wall_h * scale;
        cairo_save(cr);
        cairo_translate(cr, (w - dw) * 0.5, (h - dh) * 0.5);
        cairo_scale(cr, scale, scale);
        cairo_set_source_surface(cr, st->wall_img, 0, 0);
        cairo_paint(cr);
        cairo_restore(cr);
    }

    int d = (int)((double)h * 0.15 < (double)w * 0.093 ? (double)h * 0.15 : (double)w * 0.093);
    if (d < 64) d = 64;
    if (d > 160) d = 160;
    int x = (int)(0.068 * w);
    int min_x = strcmp(st->edge, "Left") == 0 ? 116 : 30;
    if (x < min_x) x = min_x;
    int y = (int)(0.139 * h);

    if (strcmp(st->clock_mode, "Hidden") != 0 && st->popup_kind == POPUP_NONE) {
        eran_draw_text(cr, (eran_rect_t){x, y, d * 4, d / 3}, st->date_str,
                       d / 8.0 > 12.0 ? d / 8.0 : 12.0, 1, ERAN_ALIGN_LEFT, 0xe8edf7U, 0);
        eran_draw_text(cr, (eran_rect_t){x - 2, y + (int)(d * 0.22), d * 4, (int)(d * 1.15)},
                       st->time_str, (double)d, 1, ERAN_ALIGN_LEFT, 0xffffffU, 0);
    }

    int ty = strcmp(st->clock_mode, "Hidden") == 0 ? y : y + (int)(1.45 * d);
    if (st->popup_kind == POPUP_NONE) {
        eran_rect_t pill = {x, ty, 215, 42};
        eran_fill_round(cr, pill, 21.0, 0x101322U, 0.72);
        eran_stroke_round(cr, pill, 21.0, 0x3b4263U, 0.8, 1.0);
        eran_draw_button(win, cr, (eran_rect_t){x + 6, ty + 5, 96, 32},
                         "Focus", ERAN_BTN_GHOST, DID_OPEN_FOCUS, 0, 13.0);
        eran_draw_button(win, cr, (eran_rect_t){x + 110, ty + 5, 98, 32},
                         "Notes", ERAN_BTN_GHOST, DID_OPEN_NOTES, 0, 13.0);
    }

    if (!st->session || st->offscreen) {
        draw_panel(win, cr, w, 38, st);
        int dw = 16 + 7 * (st->dock_size + 12) + 8;
        int dh = st->dock_size + 20;
        cairo_save(cr);
        cairo_translate(cr, (w - dw) / 2, h - dh - 14);
        draw_dock(win, cr, dw, dh, st);
        cairo_restore(cr);
        if (st->popup_kind != POPUP_NONE) {
            int pw = st->popup_kind == POPUP_SETTINGS ? 762 : st->popup_kind == POPUP_LAUNCHER ? 704 : 548;
            int ph = st->popup_kind == POPUP_SETTINGS ? 510 : st->popup_kind == POPUP_LAUNCHER ? 506 : 421;
            cairo_save(cr);
            cairo_translate(cr, (w - pw) / 2, (h - ph) / 2);
            draw_popup(win, cr, pw, ph, st);
            cairo_restore(cr);
        }
    }
}

static void draw_panel(eran_win_t *win, cairo_t *cr, int w, int h, void *user) {
    (void)h;
    desktop_state_t *st = (desktop_state_t *)user;
    eran_fill_round(cr, (eran_rect_t){0, 0, w, 38}, 0.0, 0x0e101cU, 0.94);
    eran_fill_round(cr, (eran_rect_t){0, 37, w, 1}, 0.0, 0x2b304cU, 1.0);

    draw_svg_at(cr, "mark.svg", 14, 8, 22);
    eran_draw_button(win, cr, (eran_rect_t){40, 4, 84, 30}, "Eran OS", ERAN_BTN_GHOST, DID_OPEN_SETTINGS, 0, 13.0);
    eran_draw_button(win, cr, (eran_rect_t){130, 4, 114, 30}, "Applications", ERAN_BTN_GHOST, DID_OPEN_LAUNCHER, 0, 12.5);
    if (w >= 970) {
        eran_draw_button(win, cr, (eran_rect_t){250, 4, 84, 30}, "Windows", ERAN_BTN_GHOST, DID_OPEN_WINDOWS, 0, 12.5);
    }
    if (w > 800) {
        eran_draw_button(win, cr, (eran_rect_t){(w - 176) / 2, 4, 176, 30},
                         "Search   Ctrl K", ERAN_BTN_DEFAULT, DID_OPEN_COMMANDS, 0, 12.0);
    }

    int rx = w - 12;
    eran_draw_button(win, cr, (eran_rect_t){rx - 76, 4, 76, 30},
                     st->clock_str, ERAN_BTN_GHOST, DID_OPEN_CALENDAR, 0, 12.5);
    rx -= 82;
    eran_draw_button(win, cr, (eran_rect_t){rx - 32, 4, 32, 30}, "", ERAN_BTN_GHOST, DID_OPEN_POWER, 0, 12.0);
    draw_svg_at(cr, "ui-power.svg", rx - 25, 10, 18);
    rx -= 36;
    eran_draw_button(win, cr, (eran_rect_t){rx - 32, 4, 32, 30}, "", ERAN_BTN_GHOST, DID_OPEN_SETTINGS, 0, 12.0);
    draw_svg_at(cr, "ui-control.svg", rx - 25, 10, 18);
    rx -= 36;
    eran_draw_button(win, cr, (eran_rect_t){rx - 32, 4, 32, 30}, "", ERAN_BTN_GHOST, DID_CYCLE_WALL, 0, 12.0);
    draw_svg_at(cr, "ui-swap.svg", rx - 25, 10, 18);
    if (w >= 970 && st->battery_str[0]) {
        rx -= 58;
        eran_draw_text(cr, (eran_rect_t){rx, 4, 48, 30}, st->battery_str, 12.0, 1, ERAN_ALIGN_RIGHT, ERAN_COL_FG, 0);
    }
}

static void draw_dock(eran_win_t *win, cairo_t *cr, int w, int h, void *user) {
    desktop_state_t *st = (desktop_state_t *)user;
    eran_fill_round(cr, (eran_rect_t){0, 0, w, h}, 18.0, 0x101322U, 0.92);
    eran_stroke_round(cr, (eran_rect_t){0, 0, w, h}, 18.0, 0x353d60U, 0.9, 1.0);

    static const struct { const char *svg; const char *wm; } DOCK_PINS[7] = {
        {"grid.svg", ""},
        {"files.svg", "eran-files"},
        {"calendar.svg", ""},
        {"terminal.svg", "xterm"},
        {"monitor.svg", "eran-taskmgr"},
        {"calc.svg", "eran-calc"},
        {"settings.svg", ""}
    };

    int horiz = (strcmp(st->edge, "Bottom") == 0);
    int unit = horiz ? h - 20 : w - 20;
    if (unit < 28) unit = 28;
    int step = unit + 12;

    for (int i = 0; i < 7; i++) {
        int ix = horiz ? (12 + i * step) : 10;
        int iy = horiz ? 10 : (12 + i * step);
        eran_rect_t ir = {ix, iy, unit, unit};
        eran_add_hit(win, DID_DOCK_BASE + i, ir);
        if (eran_win_hovered(win, ir)) {
            eran_fill_round(cr, ir, 10.0, 0xffffffU, 0.14);
        }
        draw_svg_at(cr, DOCK_PINS[i].svg, ix + 2, iy + 2, unit - 4);
        if (i == 2) {
            char day[16];
            snprintf(day, sizeof(day), "%d", st->day_num > 0 ? st->day_num : 1);
            eran_draw_text(cr, (eran_rect_t){ix, iy + unit / 4, unit, unit / 2},
                           day, unit * 0.36, 1, ERAN_ALIGN_CENTER, 0x090915U, 0);
        }
        if (DOCK_PINS[i].wm[0] && strstr(st->wmctrl_lx, DOCK_PINS[i].wm)) {
            eran_fill_round(cr, (eran_rect_t){ix + unit / 2 - 6, iy + unit + 2, 12, 3}, 1.5, 0xffffffU, 0.9);
        }
    }
}

static void filter_commands(desktop_state_t *st) {
    st->filtered_count = 0;
    for (int i = 0; i < st->app_count && st->filtered_count < 64; i++) {
        if (eran_strcasestr(st->apps[i].name, st->search_in.buf)) {
            st->filtered_apps[st->filtered_count++] = i;
        }
    }
    if (st->cmd_selected >= st->filtered_count) st->cmd_selected = 0;
}

static void draw_popup(eran_win_t *win, cairo_t *cr, int w, int h, void *user) {
    desktop_state_t *st = (desktop_state_t *)user;
    if (st->popup_kind == POPUP_NONE) return;

    eran_fill_round(cr, (eran_rect_t){0, 0, w, h}, 16.0, 0x151829U, 0.98);
    eran_stroke_round(cr, (eran_rect_t){0, 0, w, h}, 16.0, 0x394166U, 1.0, 1.2);

    const char *title = "Eran OS";
    if (st->popup_kind == POPUP_COMMANDS) title = "Command palette";
    else if (st->popup_kind == POPUP_LAUNCHER) title = "Applications";
    else if (st->popup_kind == POPUP_SETTINGS) title = "Settings";
    else if (st->popup_kind == POPUP_CALENDAR) title = "Calendar";
    else if (st->popup_kind == POPUP_WINDOWS) title = "Open windows";
    else if (st->popup_kind == POPUP_FOCUS) title = "Focus timer";
    else if (st->popup_kind == POPUP_NOTES) title = "Quick notes";
    else if (st->popup_kind == POPUP_POWER) title = "Power";

    eran_draw_text(cr, (eran_rect_t){20, 14, w - 70, 28}, title, 18.0, 1, ERAN_ALIGN_LEFT, 0xffffffU, 0);
    eran_draw_button(win, cr, (eran_rect_t){w - 46, 14, 28, 28}, "×", ERAN_BTN_DEFAULT, DID_CLOSE_POPUP, 0, 15.0);

    int bx = 20, by = 54, bw = w - 40, bh = h - 70;
    if (st->popup_kind == POPUP_COMMANDS) {
        eran_input_draw(win, cr, (eran_rect_t){bx, by, bw, 38}, &st->search_in, DID_INPUT_PRIMARY, 14.0, ERAN_ALIGN_LEFT);
        filter_commands(st);
        int ry = by + 48;
        int max_rows = (bh - 52) / 36;
        for (int i = 0; i < st->filtered_count && i < max_rows; i++) {
            const desktop_app_t *a = &st->apps[st->filtered_apps[i]];
            int sel = (i == st->cmd_selected);
            eran_draw_button(win, cr, (eran_rect_t){bx, ry + i * 36, bw, 32},
                             a->name, sel ? ERAN_BTN_PRIMARY : ERAN_BTN_GHOST, DID_CMD_BASE + i, sel, 13.5);
        }
        if (st->filtered_count == 0) {
            eran_draw_text(cr, (eran_rect_t){bx + 8, ry, bw, 32}, "No matches", 13.5, 0, ERAN_ALIGN_LEFT, ERAN_COL_MUTED, 0);
        }
    } else if (st->popup_kind == POPUP_LAUNCHER) {
        eran_input_draw(win, cr, (eran_rect_t){bx, by, bw, 36}, &st->search_in, DID_INPUT_PRIMARY, 13.5, ERAN_ALIGN_LEFT);
        filter_commands(st);
        int cols = 4, cw = (bw - 30) / 4, ch = 84, gy = by + 48;
        for (int i = 0; i < st->filtered_count && i < 16; i++) {
            const desktop_app_t *a = &st->apps[st->filtered_apps[i]];
            int cx = bx + (i % cols) * (cw + 10);
            int cy = gy + (i / cols) * (ch + 10);
            eran_rect_t cr_r = {cx, cy, cw, ch};
            eran_fill_round(cr, cr_r, 12.0, ERAN_COL_CARD, 1.0);
            eran_add_hit(win, DID_CMD_BASE + i, cr_r);
            char svg[64];
            snprintf(svg, sizeof(svg), "%.55s.svg", match_app_icon(a->name, a->exec_cmd));
            draw_svg_at(cr, svg, cx + (cw - 38) / 2, cy + 10, 38);
            eran_draw_text(cr, (eran_rect_t){cx + 6, cy + 54, cw - 12, 24},
                           a->name, 12.0, 0, ERAN_ALIGN_CENTER, ERAN_COL_FG, 0);
        }
    } else if (st->popup_kind == POPUP_SETTINGS) {
        int nav_w = 154;
        static const struct { const char *lbl; int page; } NAV[5] = {
            {"Appearance", SET_APPEARANCE},
            {"Dock", SET_DOCK},
            {"Keyboard", SET_KEYBOARD},
            {"System", SET_SYSTEM},
            {"About", SET_ABOUT}
        };
        for (int i = 0; i < 5; i++) {
            int active = (st->settings_page == NAV[i].page);
            eran_draw_button(win, cr, (eran_rect_t){bx, by + i * 40, nav_w, 34},
                             NAV[i].lbl, active ? ERAN_BTN_PRIMARY : ERAN_BTN_GHOST,
                             DID_SET_TAB_BASE + NAV[i].page, active, 13.0);
        }
        eran_rect_t card = {bx + nav_w + 18, by, bw - nav_w - 18, bh};
        eran_fill_round(cr, card, 14.0, ERAN_COL_CARD, 1.0);
        eran_stroke_round(cr, card, 14.0, ERAN_COL_BORDER, 1.0, 1.0);
        int rx = card.x + 18, ry = card.y + 16, rw = card.w - 36;

        if (st->settings_page == SET_APPEARANCE) {
            eran_draw_text(cr, (eran_rect_t){rx, ry, rw, 22}, "Wallpaper", 14.0, 1, ERAN_ALIGN_LEFT, ERAN_COL_FG, 0);
            int tw = (rw - 24) / 3;
            for (int i = 0; i < 3; i++) {
                eran_rect_t tr = {rx + i * (tw + 12), ry + 30, tw, 92};
                eran_add_hit(win, DID_WALL_BASE + i, tr);
                if (st->thumb_img[i] && st->thumb_w[i] > 0) {
                    cairo_save(cr);
                    eran_round_rect(cr, tr.x, tr.y, tr.w, tr.h, 10.0);
                    cairo_clip(cr);
                    double sc = fmax((double)tr.w / st->thumb_w[i], (double)tr.h / st->thumb_h[i]);
                    cairo_translate(cr, tr.x, tr.y);
                    cairo_scale(cr, sc, sc);
                    cairo_set_source_surface(cr, st->thumb_img[i], 0, 0);
                    cairo_paint(cr);
                    cairo_restore(cr);
                }
                int sel = strstr(st->wall_path, WALL_PRESETS[i].file) != NULL;
                eran_stroke_round(cr, tr, 10.0, sel ? st->accent_rgb : ERAN_COL_BORDER, 1.0, sel ? 2.5 : 1.0);
                eran_draw_text(cr, (eran_rect_t){tr.x, tr.y + tr.h + 4, tr.w, 18},
                               WALL_PRESETS[i].title, 12.0, sel, ERAN_ALIGN_CENTER,
                               sel ? st->accent_rgb : ERAN_COL_MUTED, 0);
            }

            eran_draw_text(cr, (eran_rect_t){rx, ry + 160, 140, 28}, "Accent color", 14.0, 1, ERAN_ALIGN_LEFT, ERAN_COL_FG, 0);
            for (int i = 0; i < 8; i++) {
                eran_rect_t sw = {rx + rw - 8 * 34 + i * 34, ry + 160, 28, 28};
                eran_add_hit(win, DID_ACCENT_BASE + i, sw);
                eran_fill_round(cr, sw, 14.0, ACCENTS[i].rgb, 1.0);
                if (strcmp(st->accent_name, ACCENTS[i].name) == 0) {
                    eran_stroke_round(cr, sw, 14.0, 0xffffffU, 1.0, 2.0);
                }
            }

            eran_draw_text(cr, (eran_rect_t){rx, ry + 216, rw, 22}, "Desktop clock", 14.0, 1, ERAN_ALIGN_LEFT, ERAN_COL_FG, 0);
            static const struct { const char *l; int id; } CLKS[3] = {
                {"12-hour", DID_CLOCK_12}, {"24-hour", DID_CLOCK_24}, {"Hidden", DID_CLOCK_HID}
            };
            for (int i = 0; i < 3; i++) {
                int act = strcmp(st->clock_mode, CLKS[i].l) == 0;
                eran_draw_button(win, cr, (eran_rect_t){rx + i * 116, ry + 246, 108, 34},
                                 CLKS[i].l, act ? ERAN_BTN_PRIMARY : ERAN_BTN_DEFAULT, CLKS[i].id, act, 12.5);
            }
        } else if (st->settings_page == SET_DOCK) {
            eran_draw_text(cr, (eran_rect_t){rx, ry, rw, 22}, "Dock position", 14.0, 1, ERAN_ALIGN_LEFT, ERAN_COL_FG, 0);
            static const struct { const char *l; int id; } EDGES[3] = {
                {"Left", DID_EDGE_LEFT}, {"Bottom", DID_EDGE_BOT}, {"Right", DID_EDGE_RIGHT}
            };
            for (int i = 0; i < 3; i++) {
                int act = strcmp(st->edge, EDGES[i].l) == 0;
                eran_draw_button(win, cr, (eran_rect_t){rx + i * 116, ry + 32, 108, 36},
                                 EDGES[i].l, act ? ERAN_BTN_PRIMARY : ERAN_BTN_DEFAULT, EDGES[i].id, act, 13.0);
            }
            eran_draw_text(cr, (eran_rect_t){rx, ry + 96, rw, 22}, "Icon size", 14.0, 1, ERAN_ALIGN_LEFT, ERAN_COL_FG, 0);
            static const struct { const char *l; int sz; int id; } SZS[3] = {
                {"Small", 36, DID_SZ_SM}, {"Medium", 48, DID_SZ_MD}, {"Large", 56, DID_SZ_LG}
            };
            for (int i = 0; i < 3; i++) {
                int act = (st->dock_size == SZS[i].sz);
                eran_draw_button(win, cr, (eran_rect_t){rx + i * 116, ry + 128, 108, 36},
                                 SZS[i].l, act ? ERAN_BTN_PRIMARY : ERAN_BTN_DEFAULT, SZS[i].id, act, 13.0);
            }
        } else if (st->settings_page == SET_KEYBOARD) {
            eran_draw_text(cr, (eran_rect_t){rx, ry, rw, 22}, "Keyboard layout", 14.0, 1, ERAN_ALIGN_LEFT, ERAN_COL_FG, 0);
            for (int i = 0; i < 3; i++) {
                int act = strcmp(st->keyboard, KB_LAYOUTS[i].code) == 0;
                eran_draw_button(win, cr, (eran_rect_t){rx, ry + 34 + i * 44, rw, 36},
                                 KB_LAYOUTS[i].label, act ? ERAN_BTN_PRIMARY : ERAN_BTN_DEFAULT,
                                 DID_KB_US + i, act, 13.0);
            }
            eran_draw_text(cr, (eran_rect_t){rx, ry + 174, rw, 20},
                           st->kb_err[0] ? st->kb_err : "Use Alt + Shift to switch between English and Hindi.",
                           12.0, 0, ERAN_ALIGN_LEFT, st->kb_err[0] ? ERAN_COL_WARN : ERAN_COL_MUTED, 0);
            eran_input_draw(win, cr, (eran_rect_t){rx, ry + 204, rw, 38},
                            &st->kb_test_in, DID_INPUT_PRIMARY, 14.0, ERAN_ALIGN_LEFT);
        } else if (st->settings_page == SET_SYSTEM) {
            eran_draw_text(cr, (eran_rect_t){rx, ry, rw, 22}, "System tools", 14.0, 1, ERAN_ALIGN_LEFT, ERAN_COL_FG, 0);
            static const char *const STOOLS[6] = {
                "This PC", "Eran Trash", "Task Manager", "Device Manager", "Calculator", "Terminal"
            };
            int cw = (rw - 12) / 2;
            for (int i = 0; i < 6; i++) {
                eran_draw_button(win, cr, (eran_rect_t){rx + (i % 2) * (cw + 12), ry + 34 + (i / 2) * 44, cw, 36},
                                 STOOLS[i], ERAN_BTN_DEFAULT, DID_SYS_TOOL_BASE + i, 0, 13.0);
            }
            eran_draw_button(win, cr, (eran_rect_t){rx, ry + 200, rw, 38}, "Power options", ERAN_BTN_CLEAR, DID_OPEN_POWER, 0, 13.0);
        } else {
            draw_svg_at(cr, "eran.svg", rx, ry, 58);
            eran_draw_text(cr, (eran_rect_t){rx + 74, ry + 6, rw - 74, 26}, "Eran OS 2.0", 20.0, 1, ERAN_ALIGN_LEFT, ERAN_COL_FG, 0);
            eran_draw_text(cr, (eran_rect_t){rx + 74, ry + 34, rw - 74, 20}, "Afterglow  /  Pure-C Desktop", 12.5, 0, ERAN_ALIGN_LEFT, ERAN_COL_MUTED, 0);
            struct utsname u = {0};
            uname(&u);
            struct statvfs vfs = {0};
            statvfs("/", &vfs);
            char free_s[48];
            snprintf(free_s, sizeof(free_s), "%.1f GiB", (double)((unsigned long long)vfs.f_bavail * vfs.f_frsize) / (1024.0 * 1024.0 * 1024.0));
            const char *rows[4][2] = {
                {"Kernel", u.release},
                {"Architecture", u.machine},
                {"Free storage", free_s},
                {"Session", getenv("ERAN_INSTALLED") && strcmp(getenv("ERAN_INSTALLED"), "1") == 0 ? "Installed disk" : "Eran Desktop"}
            };
            for (int i = 0; i < 4; i++) {
                int ky = ry + 96 + i * 38;
                eran_draw_text(cr, (eran_rect_t){rx, ky, 130, 28}, rows[i][0], 13.0, 0, ERAN_ALIGN_LEFT, ERAN_COL_MUTED, 0);
                eran_draw_text(cr, (eran_rect_t){rx + 140, ky, rw - 140, 28}, rows[i][1], 13.0, 1, ERAN_ALIGN_RIGHT, ERAN_COL_FG, 0);
            }
        }
    } else if (st->popup_kind == POPUP_FOCUS) {
        char mmss[16];
        snprintf(mmss, sizeof(mmss), "%02d:%02d", st->focus_left / 60, st->focus_left % 60);
        eran_draw_text(cr, (eran_rect_t){bx, by + 10, bw, 60}, mmss, 44.0, 1, ERAN_ALIGN_CENTER, ERAN_COL_FG, 0);
        eran_draw_button(win, cr, (eran_rect_t){bx, by + 110, (bw - 12) / 2, 38},
                         st->focus_running ? "Pause" : "Start", ERAN_BTN_PRIMARY, DID_FOCUS_TOGGLE, 0, 14.0);
        eran_draw_button(win, cr, (eran_rect_t){bx + (bw + 12) / 2, by + 110, (bw - 12) / 2, 38},
                         "Reset", ERAN_BTN_DEFAULT, DID_FOCUS_RESET, 0, 14.0);
    } else if (st->popup_kind == POPUP_NOTES) {
        eran_input_draw(win, cr, (eran_rect_t){bx, by, bw, bh}, &st->note_in, DID_INPUT_PRIMARY, 13.5, ERAN_ALIGN_LEFT);
    } else if (st->popup_kind == POPUP_WINDOWS) {
        if (st->xwin_count == 0) {
            eran_draw_text(cr, (eran_rect_t){bx, by, bw, 32}, "No open windows", 13.0, 0, ERAN_ALIGN_LEFT, ERAN_COL_MUTED, 0);
        }
        for (int i = 0; i < st->xwin_count && i < 7; i++) {
            eran_draw_button(win, cr, (eran_rect_t){bx, by + i * 38, bw, 32},
                             st->xwins[i].title, ERAN_BTN_DEFAULT, DID_WIN_ITEM_BASE + i, 0, 13.0);
        }
    } else if (st->popup_kind == POPUP_POWER) {
        eran_draw_button(win, cr, (eran_rect_t){bx, by + 10, bw, 42}, "Restart", ERAN_BTN_DEFAULT, DID_POWER_REBOOT, 0, 14.0);
        eran_draw_button(win, cr, (eran_rect_t){bx, by + 64, bw, 42}, "Shut down", ERAN_BTN_CLEAR, DID_POWER_OFF, 0, 14.0);
    } else if (st->popup_kind == POPUP_CALENDAR) {
        time_t now = time(NULL);
        struct tm tm_now;
        localtime_r(&now, &tm_now);
        char hdr[48];
        strftime(hdr, sizeof(hdr), "%B %Y", &tm_now);
        eran_draw_text(cr, (eran_rect_t){bx, by, bw, 28}, hdr, 15.0, 1, ERAN_ALIGN_CENTER, ERAN_COL_FG, 0);
        static const char *const DAYS[7] = {"Su", "Mo", "Tu", "We", "Th", "Fr", "Sa"};
        int cw = bw / 7;
        for (int d = 0; d < 7; d++) {
            eran_draw_text(cr, (eran_rect_t){bx + d * cw, by + 34, cw, 22}, DAYS[d], 12.0, 1, ERAN_ALIGN_CENTER, ERAN_COL_MUTED, 0);
        }
        struct tm first = tm_now;
        first.tm_mday = 1;
        mktime(&first);
        int start_wday = first.tm_wday;
        int dim = 31;
        static const int MDAYS[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
        dim = MDAYS[tm_now.tm_mon];
        for (int d = 1; d <= dim; d++) {
            int slot = start_wday + d - 1;
            int col = slot % 7, row = slot / 7;
            eran_rect_t cr_d = {bx + col * cw + 4, by + 62 + row * 34, cw - 8, 28};
            int today = (d == tm_now.tm_mday);
            if (today) eran_fill_round(cr, cr_d, 8.0, st->accent_rgb, 1.0);
            char ds[16];
            snprintf(ds, sizeof(ds), "%d", d);
            eran_draw_text(cr, cr_d, ds, 12.5, today, ERAN_ALIGN_CENTER, today ? 0xffffffU : ERAN_COL_FG, 0);
        }
    }
}

static void handle_action(desktop_state_t *st, int id) {
    if (id == DID_CLOSE_POPUP) { dismiss_popup(st); return; }
    if (id == DID_OPEN_SETTINGS) { open_popup(st, POPUP_SETTINGS, SET_APPEARANCE); return; }
    if (id == DID_OPEN_LAUNCHER) { open_popup(st, POPUP_LAUNCHER, -1); return; }
    if (id == DID_OPEN_WINDOWS) { open_popup(st, POPUP_WINDOWS, -1); return; }
    if (id == DID_OPEN_COMMANDS) { open_popup(st, POPUP_COMMANDS, -1); return; }
    if (id == DID_OPEN_POWER) { open_popup(st, POPUP_POWER, -1); return; }
    if (id == DID_OPEN_CALENDAR) { open_popup(st, POPUP_CALENDAR, -1); return; }
    if (id == DID_OPEN_FOCUS) { open_popup(st, POPUP_FOCUS, -1); return; }
    if (id == DID_OPEN_NOTES) { open_popup(st, POPUP_NOTES, -1); return; }
    if (id == DID_CYCLE_WALL) { dismiss_popup(st); cycle_wallpaper(st); return; }
    if (id == DID_FOCUS_TOGGLE) { st->focus_running = !st->focus_running; eran_win_invalidate(st->popup_win); return; }
    if (id == DID_FOCUS_RESET) { st->focus_running = 0; st->focus_left = 1500; eran_win_invalidate(st->popup_win); return; }

    if (id == DID_POWER_OFF || id == DID_POWER_REBOOT) {
        if (st->ram_mode) {
            st->exit_code = (id == DID_POWER_OFF) ? 20 : 21;
            eran_win_quit(st->wall_win);
        } else {
            char *a[] = {"systemctl", id == DID_POWER_OFF ? "poweroff" : "reboot", NULL};
            eran_spawn_detached(a);
        }
        return;
    }

    if (id >= DID_SET_TAB_BASE && id < DID_SET_TAB_BASE + 5) {
        open_popup(st, POPUP_SETTINGS, id - DID_SET_TAB_BASE);
        return;
    }
    if (id >= DID_WALL_BASE && id < DID_WALL_BASE + 3) {
        char p[512];
        if (eran_find_asset(WALL_PRESETS[id - DID_WALL_BASE].file, p, sizeof(p))) set_wallpaper(st, p);
    } else if (id >= DID_ACCENT_BASE && id < DID_ACCENT_BASE + 8) {
        apply_accent(st, ACCENTS[id - DID_ACCENT_BASE].name);
        eran_cfg_set("accent", st->accent_name);
    } else if (id == DID_CLOCK_12 || id == DID_CLOCK_24 || id == DID_CLOCK_HID) {
        snprintf(st->clock_mode, sizeof(st->clock_mode), "%s",
                 id == DID_CLOCK_12 ? "12-hour" : id == DID_CLOCK_24 ? "24-hour" : "Hidden");
        eran_cfg_set("clockmode", st->clock_mode);
        tick_status(st);
    } else if (id == DID_EDGE_LEFT || id == DID_EDGE_BOT || id == DID_EDGE_RIGHT) {
        snprintf(st->edge, sizeof(st->edge), "%s",
                 id == DID_EDGE_LEFT ? "Left" : id == DID_EDGE_BOT ? "Bottom" : "Right");
        eran_cfg_set("edge", st->edge);
        layout_dock_and_panel(st);
    } else if (id == DID_SZ_SM || id == DID_SZ_MD || id == DID_SZ_LG) {
        st->dock_size = (id == DID_SZ_SM) ? 36 : (id == DID_SZ_MD) ? 48 : 56;
        char buf[16];
        snprintf(buf, sizeof(buf), "%d", st->dock_size);
        eran_cfg_set("size", buf);
        layout_dock_and_panel(st);
    } else if (id >= DID_KB_US && id <= DID_KB_IN) {
        apply_keyboard_layout(st, KB_LAYOUTS[id - DID_KB_US].code);
    } else if (id >= DID_DOCK_BASE && id < DID_DOCK_BASE + 7) {
        int slot = id - DID_DOCK_BASE;
        if (slot == 0) open_popup(st, POPUP_LAUNCHER, -1);
        else if (slot == 1) launch_cmd_line("eran-files");
        else if (slot == 2) open_popup(st, POPUP_CALENDAR, -1);
        else if (slot == 3) launch_cmd_line("eran-terminal");
        else if (slot == 4) launch_cmd_line("eran-task-manager");
        else if (slot == 5) launch_cmd_line("eran-calculator");
        else if (slot == 6) open_popup(st, POPUP_SETTINGS, SET_APPEARANCE);
    } else if (id >= DID_SYS_TOOL_BASE && id < DID_SYS_TOOL_BASE + 6) {
        static const char *const SCMDS[6] = {
            "eran-files --this-pc", "eran-files --trash", "eran-task-manager",
            "eran-device-manager", "eran-calculator", "eran-terminal"
        };
        dismiss_popup(st);
        launch_cmd_line(SCMDS[id - DID_SYS_TOOL_BASE]);
    } else if (id >= DID_CMD_BASE && id < DID_CMD_BASE + st->filtered_count) {
        int app_idx = st->filtered_apps[id - DID_CMD_BASE];
        const char *cmd = st->apps[app_idx].exec_cmd;
        if (strcmp(cmd, "@keyboard") == 0) { open_popup(st, POPUP_SETTINGS, SET_KEYBOARD); return; }
        if (strcmp(cmd, "@appearance") == 0) { open_popup(st, POPUP_SETTINGS, SET_APPEARANCE); return; }
        if (strcmp(cmd, "@dock") == 0) { open_popup(st, POPUP_SETTINGS, SET_DOCK); return; }
        if (strcmp(cmd, "@focus") == 0) { open_popup(st, POPUP_FOCUS, -1); return; }
        if (strcmp(cmd, "@notes") == 0) { open_popup(st, POPUP_NOTES, -1); return; }
        if (!strcmp(cmd, "@contrast")) {
            eran_text_contrast_set(!eran_text_contrast_get());
            dismiss_popup(st);
            if (st->wall_win) eran_win_invalidate(st->wall_win);
            if (st->panel_win) eran_win_invalidate(st->panel_win);
            return;
        }
        if (!strcmp(cmd, "@lock")) {
            dismiss_popup(st);
            char *locker[] = {"/usr/bin/i3lock", "-c", "141728", NULL};
            eran_spawn_detached(locker);
            return;
        }
        if (strcmp(cmd, "@cycle") == 0) { dismiss_popup(st); cycle_wallpaper(st); return; }
        dismiss_popup(st);
        launch_cmd_line(cmd);
    } else if (id >= DID_WIN_ITEM_BASE && id < DID_WIN_ITEM_BASE + st->xwin_count) {
        char wid[32];
        snprintf(wid, sizeof(wid), "%s", st->xwins[id - DID_WIN_ITEM_BASE].id);
        dismiss_popup(st);
        char *a[] = {"wmctrl", "-ia", wid, NULL};
        eran_spawn_detached(a);
    }

    if (st->popup_win) eran_win_invalidate(st->popup_win);
    if (st->panel_win) eran_win_invalidate(st->panel_win);
    if (st->dock_win) eran_win_invalidate(st->dock_win);
    if (st->wall_win) eran_win_invalidate(st->wall_win);
}

static void desktop_click(eran_win_t *win, int id, int x, int y, int button, void *user) {
    (void)x;
    (void)y;
    if (button != 1) return;
    desktop_state_t *st = (desktop_state_t *)user;
    if (win == st->wall_win && id == 0 && st->popup_kind != POPUP_NONE) {
        dismiss_popup(st);
        return;
    }
    if (id > 0) handle_action(st, id);
}

static void desktop_key(eran_win_t *win, int special_key, const char *utf8, unsigned mods, void *user) {
    (void)win;
    desktop_state_t *st = (desktop_state_t *)user;
    if ((mods & ERAN_MOD_CTRL) && utf8 && (utf8[0] == 'k' || utf8[0] == 'K')) {
        open_popup(st, POPUP_COMMANDS, -1);
        return;
    }
    if (special_key == ERAN_KEY_ESCAPE && st->popup_kind != POPUP_NONE) {
        dismiss_popup(st);
        return;
    }
    if (st->popup_kind == POPUP_COMMANDS || st->popup_kind == POPUP_LAUNCHER) {
        if (special_key == ERAN_KEY_DOWN && st->filtered_count > 0) {
            st->cmd_selected = (st->cmd_selected + 1) % st->filtered_count;
        } else if (special_key == ERAN_KEY_UP && st->filtered_count > 0) {
            st->cmd_selected = (st->cmd_selected + st->filtered_count - 1) % st->filtered_count;
        } else if (special_key == ERAN_KEY_RETURN && st->filtered_count > 0) {
            handle_action(st, DID_CMD_BASE + st->cmd_selected);
            return;
        } else if (eran_input_handle_key(&st->search_in, special_key, utf8, mods)) {
            st->cmd_selected = 0;
        }
        if (st->popup_win) eran_win_invalidate(st->popup_win);
    } else if (st->popup_kind == POPUP_SETTINGS && st->settings_page == SET_KEYBOARD) {
        if (eran_input_handle_key(&st->kb_test_in, special_key, utf8, mods) && st->popup_win) {
            eran_win_invalidate(st->popup_win);
        }
    } else if (st->popup_kind == POPUP_NOTES) {
        if (eran_input_handle_key(&st->note_in, special_key, utf8, mods)) {
            eran_cfg_set("quicknote", st->note_in.buf);
            if (st->popup_win) eran_win_invalidate(st->popup_win);
        }
    }
}

static void desktop_timer(eran_win_t *win, void *user) {
    (void)win;
    desktop_state_t *st = (desktop_state_t *)user;
    tick_status(st);
    if (st->wall_win) eran_win_invalidate(st->wall_win);
    if (st->panel_win) eran_win_invalidate(st->panel_win);
    if (st->dock_win) eran_win_invalidate(st->dock_win);
    if (st->popup_win && st->popup_kind == POPUP_FOCUS) eran_win_invalidate(st->popup_win);
}

static void desktop_sig(int sig, void *user) {
    desktop_state_t *st = (desktop_state_t *)user;
    if (sig == SIGUSR1) open_popup(st, POPUP_COMMANDS, -1);
    else if (sig == SIGUSR2) open_popup(st, POPUP_LAUNCHER, -1);
}

static void desktop_init_common(desktop_state_t *st, int session, int offscreen) {
    memset(st, 0, sizeof(*st));
    st->session = session;
    st->offscreen = offscreen;
    const char *ram = getenv("ERAN_RAM");
    st->ram_mode = (ram && strcmp(ram, "1") == 0);
    st->focus_left = 1500;

    eran_input_init(&st->search_in, "Find a command or application…");
    eran_input_init(&st->kb_test_in, "Test typing here");
    eran_input_init(&st->note_in, "Quick note…");
    st->kb_test_in.focused = 1;
    st->note_in.focused = 1;

    char buf[PATH_MAX];
    eran_cfg_get("accent", buf, sizeof(buf), "Ember");
    apply_accent(st, buf);
    eran_cfg_get("edge", st->edge, sizeof(st->edge), "Bottom");
    eran_cfg_get("size", buf, sizeof(buf), "48");
    st->dock_size = atoi(buf);
    if (st->dock_size < 30 || st->dock_size > 64) st->dock_size = 48;
    eran_cfg_get("clockmode", st->clock_mode, sizeof(st->clock_mode), "24-hour");
    eran_cfg_get("keyboard", st->keyboard, sizeof(st->keyboard), "us");
    eran_cfg_get("quicknote", st->quick_note, sizeof(st->quick_note), "");
    eran_input_set(&st->note_in, st->quick_note);

    char def_wall[512];
    eran_find_asset("afterglow.png", def_wall, sizeof(def_wall));
    eran_cfg_get("wall", buf, sizeof(buf), def_wall);
    if (!set_wallpaper(st, buf)) set_wallpaper(st, def_wall);

    for (int i = 0; i < 3; i++) {
        char tp[512];
        if (eran_find_asset(WALL_PRESETS[i].file, tp, sizeof(tp))) {
            st->thumb_img[i] = eran_load_image(tp, &st->thumb_w[i], &st->thumb_h[i]);
        }
    }

    refresh_apps(st);
    tick_status(st);
}

static void desktop_free(desktop_state_t *st) {
    if (st->wall_img) cairo_surface_destroy(st->wall_img);
    for (int i = 0; i < 3; i++) {
        if (st->thumb_img[i]) cairo_surface_destroy(st->thumb_img[i]);
    }
    if (st->popup_win) eran_win_destroy(st->popup_win);
    if (st->dock_win) eran_win_destroy(st->dock_win);
    if (st->panel_win) eran_win_destroy(st->panel_win);
    if (st->wall_win) eran_win_destroy(st->wall_win);
}

#ifndef ERAN_APP_LIB
int main(int argc, char **argv) {
    int session = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--eran-session") == 0) session = 1;
    }

    desktop_state_t st;
    desktop_init_common(&st, session, 0);

    eran_callbacks_t wall_cb = {.on_draw = draw_wall_canvas, .on_click = desktop_click, .on_key = desktop_key, .on_timer = desktop_timer, .user = &st};
    st.wall_win = eran_win_create(session ? "Eran Desktop" : "Eran OS 2.0 • Desktop preview",
                                  session ? 1024 : 1440, session ? 768 : 810, 760, 540,
                                  session ? (ERAN_WIN_DESKTOP | ERAN_WIN_FRAMELESS) : ERAN_WIN_NORMAL,
                                  &wall_cb);
    if (!st.wall_win) return 1;
    eran_win_screen_size(st.wall_win, &st.scr_w, &st.scr_h);

    if (session) {
        eran_callbacks_t panel_cb = {.on_draw = draw_panel, .on_click = desktop_click, .on_key = desktop_key, .user = &st};
        eran_callbacks_t dock_cb = {.on_draw = draw_dock, .on_click = desktop_click, .on_key = desktop_key, .user = &st};
        eran_callbacks_t pop_cb = {.on_draw = draw_popup, .on_click = desktop_click, .on_key = desktop_key, .user = &st};

        st.panel_win = eran_win_create("Eran Panel", st.scr_w, 38, 100, 38, ERAN_WIN_DOCK | ERAN_WIN_STAY_TOP | ERAN_WIN_FRAMELESS, &panel_cb);
        st.dock_win = eran_win_create("Eran Dock", 420, 68, 100, 48, ERAN_WIN_DOCK | ERAN_WIN_STAY_TOP | ERAN_WIN_FRAMELESS, &dock_cb);
        st.popup_win = eran_win_create("Eran Popup", 548, 421, 100, 100, ERAN_WIN_POPUP | ERAN_WIN_STAY_TOP | ERAN_WIN_HIDDEN, &pop_cb);
        layout_dock_and_panel(&st);

        if (st.ram_mode) apply_keyboard_layout(&st, st.keyboard);

        const char *rt = getenv("XDG_RUNTIME_DIR");
        if (rt && rt[0]) {
            char pidf[PATH_MAX];
            snprintf(pidf, sizeof(pidf), "%.3800s/eran-shell.pid", rt);
            FILE *pfp = fopen(pidf, "w");
            if (pfp) { fprintf(pfp, "%ld", (long)getpid()); fclose(pfp); }
        }
        struct sigaction sa;
        memset(&sa, 0, sizeof(sa));
        sa.sa_handler = on_posix_sig;
        sigemptyset(&sa.sa_mask);
        sa.sa_flags = SA_RESTART;
        sigaction(SIGUSR1, &sa, NULL);
        sigaction(SIGUSR2, &sa, NULL);
    }

    eran_win_set_timer(st.wall_win, 1000);
    eran_win_t *wins[4] = {st.wall_win, st.panel_win, st.dock_win, st.popup_win};
    eran_wins_run(wins, session ? 4 : 1, &g_pending_sig, desktop_sig, &st);

    int rc = st.exit_code;
    desktop_free(&st);
    return rc;
}
#endif
