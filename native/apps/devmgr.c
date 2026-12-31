#define _POSIX_C_SOURCE 200809L

#include "eran_native.h"
#include "eran_ui.h"
#include "eran_util.h"
#include "../tools/eran_sha256.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *title;
    char *body;
} dev_section_t;

typedef struct {
    dev_section_t sections[7];
    int selected;
    int scroll_y;
    int total_h;
    char status[256];
} devmgr_state_t;

enum {
    DEV_ID_REFRESH = 1,
    ID_EXPORT = 2,
    ID_SEC_BASE = 10
};

static void append_cmd_section(eran_buf_t *b, const char *hdr, char *const argv[]) {
    char *buf = malloc(65536);
    if (!buf) return;
    if (eran_capture_cmd(argv, buf, 65536) == 0 && buf[0]) {
        eran_buf_printf(b, "\n\n%s\n%s", hdr, buf);
    }
    free(buf);
}

static void devmgr_free_sections(devmgr_state_t *st) {
    for (int i = 0; i < 7; i++) {
        free(st->sections[i].body);
        st->sections[i].body = NULL;
    }
}

static void devmgr_reload(devmgr_state_t *st) {
    devmgr_free_sections(st);

    static const char *const TITLES[7] = {
        "System & CPU", "PCI Devices", "USB Devices", "Storage & Drives",
        "Network Adapters", "Display & Input", "Kernel Modules"
    };
    for (int i = 0; i < 7; i++) st->sections[i].title = TITLES[i];

    char *raw = NULL;
    if (eran_dev_system_cpu(&raw) == 0 && raw) {
        st->sections[0].body = strdup(raw);
        eran_free(raw);
    }

    char *pci_cmd = malloc(65536);
    if (pci_cmd) {
        char *a1[] = {"lspci", "-nnk", NULL};
        char *a2[] = {"lspci", NULL};
        if ((eran_capture_cmd(a1, pci_cmd, 65536) == 0 && pci_cmd[0]) ||
            (eran_capture_cmd(a2, pci_cmd, 65536) == 0 && pci_cmd[0])) {
            st->sections[1].body = strdup(pci_cmd);
        }
        free(pci_cmd);
    }
    if (!st->sections[1].body && eran_dev_pci_sysfs(&raw) == 0 && raw) {
        st->sections[1].body = strdup(raw);
        eran_free(raw);
    }

    if (eran_dev_usb(&raw) == 0 && raw) {
        st->sections[2].body = strdup(raw);
        eran_free(raw);
    }
    if (eran_dev_storage(&raw) == 0 && raw) {
        st->sections[3].body = strdup(raw);
        eran_free(raw);
    }

    eran_buf_t net_b;
    eran_buf_init(&net_b);
    if (eran_dev_net_sys(&raw) == 0 && raw) {
        eran_buf_puts(&net_b, raw[0] ? raw : "No network interfaces.");
        eran_free(raw);
    } else {
        eran_buf_puts(&net_b, "No network interfaces.");
    }
    char *ip_a[] = {"ip", "-o", "addr", "show", NULL};
    append_cmd_section(&net_b, "Addresses (ip -o addr show):", ip_a);
    char *dns = NULL;
    if (eran_read_file_alloc("/etc/resolv.conf", &dns, NULL) == 0 && dns && dns[0]) {
        eran_buf_printf(&net_b, "\n\nDNS (/etc/resolv.conf):\n%s", dns);
    }
    free(dns);
    st->sections[4].body = eran_buf_take(&net_b);

    eran_buf_t disp_b;
    eran_buf_init(&disp_b);
    if (eran_dev_drm_input(&raw) == 0 && raw) {
        eran_buf_puts(&disp_b, raw);
        eran_free(raw);
    }
    char *xr_a[] = {"xrandr", "--query", NULL};
    append_cmd_section(&disp_b, "Xorg Display (xrandr):", xr_a);
    st->sections[5].body = eran_buf_take(&disp_b);

    if (eran_dev_modules(&raw) == 0 && raw) {
        st->sections[6].body = strdup(raw);
        eran_free(raw);
    }

    for (int i = 0; i < 7; i++) {
        if (!st->sections[i].body || !st->sections[i].body[0]) {
            free(st->sections[i].body);
            st->sections[i].body = strdup("No entries detected.");
        }
    }
    st->scroll_y = 0;
}

static void devmgr_export(devmgr_state_t *st) {
    const char *home = getenv("HOME");
    if (!home || !home[0]) home = "/home/eran";
    char dir[PATH_MAX], path[PATH_MAX + 64];
    snprintf(dir, sizeof(dir), "%s/Documents", home);
    eran_mkdir_p(dir, 0755);
    snprintf(path, sizeof(path), "%s/eran-hardware-report.txt", dir);
    FILE *fp = fopen(path, "w");
    if (!fp) {
        snprintf(st->status, sizeof(st->status), "Export failed");
        return;
    }
    for (int i = 0; i < 7; i++) {
        fprintf(fp, "=== %s ===\n%s\n\n", st->sections[i].title,
                st->sections[i].body ? st->sections[i].body : "");
    }
    fclose(fp);
    snprintf(st->status, sizeof(st->status), "Saved report to %.200s", path);
}

static void devmgr_draw(eran_win_t *win, cairo_t *cr, int w, int h, void *user) {
    devmgr_state_t *st = (devmgr_state_t *)user;
    int pad = 14;
    eran_draw_text(cr, (eran_rect_t){pad, pad, w - 260, 24},
                   "Eran Device Manager & Diagnostics", 18.0, 1, ERAN_ALIGN_LEFT, ERAN_COL_FG, 0);
    eran_draw_text(cr, (eran_rect_t){pad, pad + 26, w - 260, 18},
                   st->status[0] ? st->status : "Live hardware inventory from Linux /sys, /proc, and utilities",
                   12.0, 0, ERAN_ALIGN_LEFT, st->status[0] ? ERAN_COL_GREEN : ERAN_COL_MUTED, 0);

    eran_draw_button(win, cr, (eran_rect_t){w - pad - 230, pad + 4, 96, 36},
                     "Refresh", ERAN_BTN_DEFAULT, DEV_ID_REFRESH, 0, 13.0);
    eran_draw_button(win, cr, (eran_rect_t){w - pad - 126, pad + 4, 126, 36},
                     "Export Report", ERAN_BTN_PRIMARY, ID_EXPORT, 0, 13.0);

    int body_y = pad + 56;
    int body_h = h - body_y - pad;
    int nav_w = 205;

    eran_rect_t nav_box = {pad, body_y, nav_w, body_h};
    eran_fill_round(cr, nav_box, 10.0, 0x1b2036U, 1.0);
    eran_stroke_round(cr, nav_box, 10.0, ERAN_COL_BORDER, 1.0, 1.0);

    for (int i = 0; i < 7; i++) {
        eran_rect_t ir = {pad + 8, body_y + 8 + i * 42, nav_w - 16, 36};
        int active = (i == st->selected);
        eran_draw_button(win, cr, ir, st->sections[i].title,
                         active ? ERAN_BTN_PRIMARY : ERAN_BTN_GHOST, ID_SEC_BASE + i, active, 13.0);
    }

    eran_rect_t view_r = {pad + nav_w + 12, body_y, w - pad * 2 - nav_w - 12, body_h};
    const char *body = (st->selected >= 0 && st->selected < 7) ? st->sections[st->selected].body : "";
    st->scroll_y = eran_draw_text_view(win, cr, view_r, body, 12.5, 1, st->scroll_y, &st->total_h);
}

static void devmgr_click(eran_win_t *win, int id, int x, int y, int button, void *user) {
    (void)x;
    (void)y;
    if (button != 1) return;
    devmgr_state_t *st = (devmgr_state_t *)user;
    if (id == DEV_ID_REFRESH) {
        devmgr_reload(st);
        st->status[0] = '\0';
        eran_win_invalidate(win);
    } else if (id == ID_EXPORT) {
        devmgr_export(st);
        eran_win_invalidate(win);
    } else if (id >= ID_SEC_BASE && id < ID_SEC_BASE + 7) {
        st->selected = id - ID_SEC_BASE;
        st->scroll_y = 0;
        eran_win_invalidate(win);
    }
}

static void devmgr_scroll(eran_win_t *win, int delta_y, int x, int y, void *user) {
    (void)x;
    (void)y;
    devmgr_state_t *st = (devmgr_state_t *)user;
    st->scroll_y += delta_y;
    if (st->scroll_y < 0) st->scroll_y = 0;
    eran_win_invalidate(win);
}

static void devmgr_key(eran_win_t *win, int special_key, const char *utf8, unsigned mods, void *user) {
    (void)utf8;
    (void)mods;
    devmgr_state_t *st = (devmgr_state_t *)user;
    if (special_key == ERAN_KEY_DOWN && st->selected < 6) {
        st->selected++;
        st->scroll_y = 0;
        eran_win_invalidate(win);
    } else if (special_key == ERAN_KEY_UP && st->selected > 0) {
        st->selected--;
        st->scroll_y = 0;
        eran_win_invalidate(win);
    }
}

static eran_win_t *devmgr_create_window(devmgr_state_t *st, unsigned flags) {
    memset(st, 0, sizeof(*st));
    devmgr_reload(st);
    eran_callbacks_t cbs = {
        .on_draw = devmgr_draw,
        .on_click = devmgr_click,
        .on_key = devmgr_key,
        .on_scroll = devmgr_scroll,
        .user = st
    };
    eran_win_t *win = eran_win_create("Eran Device Manager", 860, 560, 620, 420, flags, &cbs);
    if (win && !(flags & ERAN_WIN_OFFSCREEN)) {
        char icon[512];
        if (eran_find_asset("radio.svg", icon, sizeof(icon))) eran_win_set_icon_svg(win, icon);
    }
    return win;
}

#ifndef ERAN_APP_LIB
int main(void) {
    devmgr_state_t st;
    eran_win_t *win = devmgr_create_window(&st, ERAN_WIN_NORMAL);
    if (!win) return 1;
    eran_win_run(win);
    devmgr_free_sections(&st);
    eran_win_destroy(win);
    return 0;
}
#endif
