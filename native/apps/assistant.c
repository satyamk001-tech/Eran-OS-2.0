#define _POSIX_C_SOURCE 200809L

#include "eran_native.h"
#include "eran_ui.h"
#include "eran_util.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/statvfs.h>
#include <sys/utsname.h>

typedef struct {
    eran_input_t input;
    char *transcript;
    size_t tr_len;
    size_t tr_cap;
    int scroll_y;
    int total_h;
} assistant_state_t;

enum {
    ID_CHIP_STATUS = 1,
    ID_CHIP_NET = 2,
    ID_CHIP_STORAGE = 3,
    ID_CHIP_KEYS = 4,
    ID_ASK = 5,
    ID_INPUT = 6
};

static int has_any(const char *q, const char *const *words, size_t n) {
    for (size_t i = 0; i < n; i++) {
        if (eran_strcasestr(q, words[i])) return 1;
    }
    return 0;
}

static void append_transcript(assistant_state_t *st, const char *text) {
    if (!text) return;
    size_t add = strlen(text);
    if (st->tr_len + add + 2 > st->tr_cap) {
        size_t ncap = st->tr_cap ? st->tr_cap * 2 : 8192;
        while (ncap < st->tr_len + add + 2) ncap *= 2;
        char *p = realloc(st->transcript, ncap);
        if (!p) return;
        st->transcript = p;
        st->tr_cap = ncap;
    }
    memcpy(st->transcript + st->tr_len, text, add);
    st->tr_len += add;
    st->transcript[st->tr_len] = '\0';
}

static char *system_summary_str(void) {
    eran_buf_t b;
    eran_buf_init(&b);
    struct utsname u = {0};
    uname(&u);
    eran_meminfo_t mem = {0};
    eran_read_meminfo(&mem);
    uint64_t tot = mem.mem_total_kib / 1024U;
    uint64_t avail = (mem.mem_avail_kib ? mem.mem_avail_kib : mem.mem_free_kib) / 1024U;
    uint64_t used = tot > avail ? tot - avail : 0;

    double up = 0.0;
    char load1[32] = "0";
    eran_read_uptime(&up, load1, sizeof(load1));
    struct statvfs vfs = {0};
    statvfs("/", &vfs);
    unsigned long long root_free = ((unsigned long long)vfs.f_bavail * vfs.f_frsize) >> 20;
    unsigned long long root_tot = ((unsigned long long)vfs.f_blocks * vfs.f_frsize) >> 20;

    eran_buf_printf(&b,
                    "Host: %s | Kernel: %s (%s)\n"
                    "RAM: %llu MiB used / %llu MiB total (%llu MiB available)\n"
                    "Root (/): %llu MiB free of %llu MiB\n"
                    "Uptime: %u min %u sec",
                    u.nodename, u.release, u.machine,
                    (unsigned long long)used, (unsigned long long)tot, (unsigned long long)avail,
                    root_free, root_tot,
                    (unsigned)(up / 60.0), (unsigned)((int)up % 60));
    return eran_buf_take(&b);
}

static char *network_summary_str(void) {
    eran_buf_t b;
    eran_buf_init(&b);
    char ips[8192];
    char *argv[] = {"ip", "-o", "-4", "addr", "show", NULL};
    if (eran_capture_cmd(argv, ips, sizeof(ips)) != 0 || !ips[0]) {
        snprintf(ips, sizeof(ips), "ip utility unavailable");
    }
    char *dns = NULL;
    if (eran_read_file_alloc("/etc/resolv.conf", &dns, NULL) != 0 || !dns) {
        dns = strdup("No /etc/resolv.conf");
    }
    eran_buf_printf(&b, "IPv4 interfaces:\n%s\n\nDNS config:\n%s", ips, dns);
    free(dns);
    return eran_buf_take(&b);
}

static char *storage_summary_str(void) {
    eran_buf_t b;
    eran_buf_init(&b);
    eran_buf_puts(&b, "Block devices:\n");
    DIR *dp = opendir("/sys/block");
    int count = 0;
    if (dp) {
        struct dirent *de;
        while ((de = readdir(dp)) != NULL) {
            if (de->d_name[0] == '.' || strncmp(de->d_name, "loop", 4) == 0 ||
                strncmp(de->d_name, "ram", 3) == 0) continue;
            char p[512], sz_buf[64];
            snprintf(p, sizeof(p), "/sys/block/%s/size", de->d_name);
            if (eran_read_trimmed(p, sz_buf, sizeof(sz_buf)) > 0) {
                unsigned long long sec = strtoull(sz_buf, NULL, 10);
                eran_buf_printf(&b, "/dev/%s: %.1f MiB\n", de->d_name, (double)(sec * 512ULL) / (1024.0 * 1024.0));
                count++;
            }
        }
        closedir(dp);
    }
    if (!count) eran_buf_puts(&b, "None detected");
    return eran_buf_take(&b);
}

static char *answer_query(const char *query, int allow_launch) {
    static const char *const LAUNCH_WORDS[] = {"open ", "launch ", "start "};
    static const char *const SYS_WORDS[] = {"status", "health", "cpu", "ram", "memory", "uptime", "system"};
    static const char *const NET_WORDS[] = {"net", "ip", "dns", "wifi", "internet"};
    static const char *const STOR_WORDS[] = {"disk", "drive", "storage", "partition"};
    static const char *const KEY_WORDS[] = {"shortcut", "key", "help"};

    if (!query || !query[0]) {
        return strdup("Ask about system health, memory, storage, network, shortcuts, or say \"open files / task manager / device manager / calculator / terminal\".");
    }

    if (has_any(query, LAUNCH_WORDS, 3)) {
        static const struct { const char *kw; const char *lbl; const char *a0; const char *a1; } CMDS[] = {
            {"this pc", "This PC", "eran-files", "--this-pc"},
            {"trash", "Eran Trash", "eran-files", "--trash"},
            {"files", "Eran Files", "eran-files", NULL},
            {"task", "Eran Task Manager", "eran-task-manager", NULL},
            {"process", "Eran Task Manager", "eran-task-manager", NULL},
            {"device", "Eran Device Manager", "eran-device-manager", NULL},
            {"hardware", "Eran Device Manager", "eran-device-manager", NULL},
            {"calc", "Eran Calculator", "eran-calculator", NULL},
            {"terminal", "Terminal", "eran-terminal", NULL},
            {"install", "Install Eran OS", "eran-install-run", NULL},
        };
        for (size_t i = 0; i < sizeof(CMDS) / sizeof(CMDS[0]); i++) {
            if (eran_strcasestr(query, CMDS[i].kw)) {
                if (allow_launch) {
                    char *argv[] = {(char *)CMDS[i].a0, (char *)CMDS[i].a1, NULL};
                    eran_spawn_detached(argv);
                    char out[160];
                    snprintf(out, sizeof(out), "Launched %s.", CMDS[i].lbl);
                    return strdup(out);
                }
                char out[160];
                snprintf(out, sizeof(out), "Ready to launch %s (%s).", CMDS[i].lbl, CMDS[i].a0);
                return strdup(out);
            }
        }
    }

    if (has_any(query, SYS_WORDS, 7)) return system_summary_str();
    if (has_any(query, NET_WORDS, 5)) return network_summary_str();
    if (has_any(query, STOR_WORDS, 4)) return storage_summary_str();
    if (has_any(query, KEY_WORDS, 3)) {
        return strdup(
            "Eran OS 2.0 Shortcuts:\n"
            "• Ctrl+K (on desktop) : Command Palette\n"
            "• Ctrl+Shift+F : Focus Timer\n"
            "• Ctrl+Shift+N : Quick Notes\n"
            "• Super+E : Open Eran Files\n"
            "• Ctrl+Alt+T : Open Terminal\n"
            "• Alt+Tab : Switch Windows\n"
            "• Alt+F4 : Close Window\n"
            "• Super+D : Show Desktop"
        );
    }
    return strdup("Local Eran Assistant can inspect live system metrics and launch tools.\n"
                  "Try: \"system status\", \"network\", \"storage\", \"shortcuts\", or \"open task manager\".");
}

static void assistant_ask(assistant_state_t *st, const char *q, int allow_launch) {
    if (!q) return;
    while (*q == ' ' || *q == '\t') q++;
    if (!*q) return;
    char *reply = answer_query(q, allow_launch);
    size_t need = strlen(q) + (reply ? strlen(reply) : 0) + 32;
    char *entry = malloc(need);
    if (entry) {
        snprintf(entry, need, "You: %s\nEran: %s\n\n", q, reply ? reply : "");
        append_transcript(st, entry);
        free(entry);
    }
    free(reply);
    st->scroll_y = st->total_h;
}

static void assistant_draw(eran_win_t *win, cairo_t *cr, int w, int h, void *user) {
    assistant_state_t *st = (assistant_state_t *)user;
    int pad = 16;
    eran_draw_text(cr, (eran_rect_t){pad, pad, w - pad * 2, 24},
                   "Eran Assistant (Offline System Helper)", 18.0, 1, ERAN_ALIGN_LEFT, ERAN_COL_FG, 0);
    eran_draw_text(cr, (eran_rect_t){pad, pad + 26, w - pad * 2, 18},
                   "Reads real Linux /proc, /sys, and network state; launches Eran OS tools.",
                   12.0, 0, ERAN_ALIGN_LEFT, ERAN_COL_MUTED, 0);

    int cy = pad + 54;
    static const struct { const char *lbl; int id; int w; } CHIPS[4] = {
        {"System Status", ID_CHIP_STATUS, 130},
        {"Network & DNS", ID_CHIP_NET, 135},
        {"Storage", ID_CHIP_STORAGE, 95},
        {"Shortcuts", ID_CHIP_KEYS, 105},
    };
    int cx = pad;
    for (int i = 0; i < 4; i++) {
        eran_draw_button(win, cr, (eran_rect_t){cx, cy, CHIPS[i].w, 34},
                         CHIPS[i].lbl, ERAN_BTN_DEFAULT, CHIPS[i].id, 0, 13.0);
        cx += CHIPS[i].w + 10;
    }

    int iy = h - pad - 38;
    eran_rect_t tr = {pad, cy + 46, w - pad * 2, iy - (cy + 46) - 10};
    st->scroll_y = eran_draw_text_view(win, cr, tr, st->transcript ? st->transcript : "",
                                       13.0, 0, st->scroll_y, &st->total_h);

    eran_input_draw(win, cr, (eran_rect_t){pad, iy, w - pad * 2 - 82, 38},
                    &st->input, ID_INPUT, 13.5, ERAN_ALIGN_LEFT);
    eran_draw_button(win, cr, (eran_rect_t){w - pad - 72, iy, 72, 38},
                     "Ask", ERAN_BTN_PRIMARY, ID_ASK, 0, 13.5);
}

static void assistant_click(eran_win_t *win, int id, int x, int y, int button, void *user) {
    (void)x;
    (void)y;
    if (button != 1) return;
    assistant_state_t *st = (assistant_state_t *)user;
    st->input.focused = 1;
    if (id == ID_CHIP_STATUS) assistant_ask(st, "system status", 1);
    else if (id == ID_CHIP_NET) assistant_ask(st, "network", 1);
    else if (id == ID_CHIP_STORAGE) assistant_ask(st, "storage", 1);
    else if (id == ID_CHIP_KEYS) assistant_ask(st, "shortcuts", 1);
    else if (id == ID_ASK) {
        char q[4096];
        snprintf(q, sizeof(q), "%s", st->input.buf);
        eran_input_clear(&st->input);
        assistant_ask(st, q, 1);
    }
    eran_win_invalidate(win);
}

static void assistant_key(eran_win_t *win, int special_key, const char *utf8, unsigned mods, void *user) {
    assistant_state_t *st = (assistant_state_t *)user;
    if (special_key == ERAN_KEY_RETURN) {
        char q[4096];
        snprintf(q, sizeof(q), "%s", st->input.buf);
        eran_input_clear(&st->input);
        assistant_ask(st, q, 1);
        eran_win_invalidate(win);
        return;
    }
    if (eran_input_handle_key(&st->input, special_key, utf8, mods)) {
        eran_win_invalidate(win);
    }
}

static void assistant_scroll(eran_win_t *win, int delta_y, int x, int y, void *user) {
    (void)x;
    (void)y;
    assistant_state_t *st = (assistant_state_t *)user;
    st->scroll_y += delta_y;
    if (st->scroll_y < 0) st->scroll_y = 0;
    eran_win_invalidate(win);
}

static eran_win_t *assistant_create_window(assistant_state_t *st, unsigned flags) {
    memset(st, 0, sizeof(*st));
    eran_input_init(&st->input, "Ask about system health, network, storage, or \"open calculator\"…");
    st->input.focused = 1;
    append_transcript(st, "Eran Assistant ready.\n");
    char *init_sum = system_summary_str();
    if (init_sum) {
        append_transcript(st, init_sum);
        append_transcript(st, "\n\n");
        free(init_sum);
    }
    eran_callbacks_t cbs = {
        .on_draw = assistant_draw,
        .on_click = assistant_click,
        .on_key = assistant_key,
        .on_scroll = assistant_scroll,
        .user = st
    };
    eran_win_t *win = eran_win_create("Eran Assistant", 620, 480, 500, 380, flags, &cbs);
    if (win && !(flags & ERAN_WIN_OFFSCREEN)) {
        char icon[512];
        if (eran_find_asset("eran.svg", icon, sizeof(icon))) eran_win_set_icon_svg(win, icon);
    }
    return win;
}

#ifndef ERAN_APP_LIB
int main(void) {
    assistant_state_t st;
    eran_win_t *win = assistant_create_window(&st, ERAN_WIN_NORMAL);
    if (!win) return 1;
    eran_win_run(win);
    free(st.transcript);
    eran_win_destroy(win);
    return 0;
}
#endif
