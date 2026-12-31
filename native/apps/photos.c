#define _POSIX_C_SOURCE 200809L

#include "eran_cfg.h"
#include "eran_ui.h"

#include <dirent.h>
#include <libgen.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

typedef struct {
    cairo_surface_t *img;
    int orig_w;
    int orig_h;
    double scale;
    int angle;
    int scroll_x;
    int scroll_y;
    char current[PATH_MAX];
    char status[512];
} photos_state_t;

enum {
    ID_PREV = 1,
    ID_NEXT = 2,
    ID_ZOOM_IN = 3,
    ID_ZOOM_OUT = 4,
    ID_RESET = 5,
    ID_ROTATE = 6,
    ID_WALLPAPER = 7
};

static int is_image_ext(const char *name) {
    const char *ext = strrchr(name, '.');
    if (!ext) return 0;
    static const char *const EXTS[] = {".png", ".jpg", ".jpeg", ".svg"};
    for (size_t i = 0; i < 4; i++) {
        if (strcasecmp(ext, EXTS[i]) == 0) return 1;
    }
    return 0;
}

static int cmp_str_ci(const void *a, const void *b) {
    return strcasecmp(*(const char *const *)a, *(const char *const *)b);
}

static void photos_update_status(photos_state_t *st, const char *note) {
    if (note) {
        snprintf(st->status, sizeof(st->status), "%s", note);
        return;
    }
    if (!st->img || !st->current[0]) {
        snprintf(st->status, sizeof(st->status), "Open an image file to view.");
        return;
    }
    struct stat sb;
    double kib = (stat(st->current, &sb) == 0) ? (sb.st_size / 1024.0) : 0.0;
    const char *base = strrchr(st->current, '/');
    base = base ? base + 1 : st->current;
    snprintf(st->status, sizeof(st->status), "%.256s  ·  %dx%d  ·  %d%%  ·  %.1f KiB",
             base, st->orig_w, st->orig_h, (int)llround(st->scale * 100.0), kib);
}

static int photos_load(photos_state_t *st, const char *path) {
    if (!path || !path[0]) return 0;
    int iw = 0, ih = 0;
    cairo_surface_t *s = eran_load_image(path, &iw, &ih);
    if (!s) {
        photos_update_status(st, "Unable to decode image");
        return 0;
    }
    if (st->img) cairo_surface_destroy(st->img);
    st->img = s;
    st->orig_w = iw;
    st->orig_h = ih;
    st->scale = 1.0;
    st->angle = 0;
    st->scroll_x = 0;
    st->scroll_y = 0;
    if (!realpath(path, st->current)) snprintf(st->current, sizeof(st->current), "%s", path);
    photos_update_status(st, NULL);
    return 1;
}

static void photos_step(photos_state_t *st, int delta) {
    if (!st->current[0]) return;
    char dir_buf[PATH_MAX];
    snprintf(dir_buf, sizeof(dir_buf), "%s", st->current);
    char *slash = strrchr(dir_buf, '/');
    if (!slash) return;
    *slash = '\0';
    const char *dir = dir_buf[0] ? dir_buf : "/";

    DIR *dp = opendir(dir);
    if (!dp) return;
    char **peers = NULL;
    size_t n = 0, cap = 0;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL) {
        if (de->d_name[0] == '.' || !is_image_ext(de->d_name)) continue;
        char full[PATH_MAX + 300];
        snprintf(full, sizeof(full), "%s/%s", dir, de->d_name);
        struct stat sb;
        if (stat(full, &sb) != 0 || !S_ISREG(sb.st_mode)) continue;
        if (n == cap) {
            cap = cap ? cap * 2 : 16;
            peers = realloc(peers, cap * sizeof(char *));
        }
        peers[n++] = strdup(full);
    }
    closedir(dp);
    if (n > 0) {
        qsort(peers, n, sizeof(char *), cmp_str_ci);
        int cur = 0;
        for (size_t i = 0; i < n; i++) {
            if (strcmp(peers[i], st->current) == 0) {
                cur = (int)i;
                break;
            }
        }
        int next = (cur + delta + (int)n) % (int)n;
        photos_load(st, peers[next]);
        for (size_t i = 0; i < n; i++) free(peers[i]);
    }
    free(peers);
}

static void photos_draw(eran_win_t *win, cairo_t *cr, int w, int h, void *user) {
    photos_state_t *st = (photos_state_t *)user;
    eran_rect_t tb = {0, 0, w, 46};
    eran_fill_round(cr, tb, 0.0, 0x1b1f34U, 1.0);

    static const struct { const char *lbl; int id; int role; int width; } BTNS[] = {
        {"Prev", ID_PREV, ERAN_BTN_DEFAULT, 68},
        {"Next", ID_NEXT, ERAN_BTN_DEFAULT, 68},
        {"Zoom +", ID_ZOOM_IN, ERAN_BTN_DEFAULT, 82},
        {"Zoom -", ID_ZOOM_OUT, ERAN_BTN_DEFAULT, 82},
        {"Reset", ID_RESET, ERAN_BTN_DEFAULT, 72},
        {"Rotate", ID_ROTATE, ERAN_BTN_DEFAULT, 78},
        {"Set Wallpaper", ID_WALLPAPER, ERAN_BTN_PRIMARY, 128},
    };
    int bx = 10;
    for (size_t i = 0; i < sizeof(BTNS) / sizeof(BTNS[0]); i++) {
        eran_draw_button(win, cr, (eran_rect_t){bx, 7, BTNS[i].width, 32},
                         BTNS[i].lbl, BTNS[i].role, BTNS[i].id, 0, 13.0);
        bx += BTNS[i].width + 8;
    }

    int canvas_y = 46;
    int status_h = 28;
    int canvas_h = h - canvas_y - status_h;
    eran_fill_round(cr, (eran_rect_t){0, canvas_y, w, canvas_h}, 0.0, 0x101220U, 1.0);

    if (st->img && st->orig_w > 0 && st->orig_h > 0) {
        cairo_save(cr);
        cairo_rectangle(cr, 0, canvas_y, w, canvas_h);
        cairo_clip(cr);

        double fit = fmin((double)(w - 24) / st->orig_w, (double)(canvas_h - 24) / st->orig_h);
        if (fit <= 0.0) fit = 1.0;
        double draw_scale = fit * st->scale;

        cairo_translate(cr, w * 0.5 - st->scroll_x, canvas_y + canvas_h * 0.5 - st->scroll_y);
        cairo_rotate(cr, st->angle * (3.14159265358979323846 / 180.0));
        cairo_scale(cr, draw_scale, draw_scale);
        cairo_set_source_surface(cr, st->img, -st->orig_w * 0.5, -st->orig_h * 0.5);
        cairo_paint(cr);
        cairo_restore(cr);
    }

    eran_fill_round(cr, (eran_rect_t){0, h - status_h, w, status_h}, 0.0, 0x191d31U, 1.0);
    eran_draw_text(cr, (eran_rect_t){12, h - status_h, w - 24, status_h},
                   st->status, 12.5, 0, ERAN_ALIGN_LEFT, 0xb8c0deU, 0);
}

static void photos_click(eran_win_t *win, int id, int x, int y, int button, void *user) {
    (void)x;
    (void)y;
    if (button != 1) return;
    photos_state_t *st = (photos_state_t *)user;
    if (id == ID_PREV) photos_step(st, -1);
    else if (id == ID_NEXT) photos_step(st, 1);
    else if (id == ID_ZOOM_IN) {
        st->scale = fmin(6.0, st->scale * 1.25);
        photos_update_status(st, NULL);
    } else if (id == ID_ZOOM_OUT) {
        st->scale = fmax(0.1, st->scale * 0.8);
        photos_update_status(st, NULL);
    } else if (id == ID_RESET) {
        st->scale = 1.0;
        st->angle = 0;
        photos_update_status(st, NULL);
    } else if (id == ID_ROTATE) {
        st->angle = (st->angle + 90) % 360;
    } else if (id == ID_WALLPAPER && st->current[0]) {
        eran_cfg_set("wall", st->current);
        photos_update_status(st, "Saved current image as desktop wallpaper preference.");
    }
    eran_win_invalidate(win);
}

static void photos_key(eran_win_t *win, int special_key, const char *utf8, unsigned mods, void *user) {
    (void)mods;
    photos_state_t *st = (photos_state_t *)user;
    if (special_key == ERAN_KEY_LEFT) photos_step(st, -1);
    else if (special_key == ERAN_KEY_RIGHT) photos_step(st, 1);
    else if (utf8 && (utf8[0] == '+' || utf8[0] == '=')) {
        st->scale = fmin(6.0, st->scale * 1.25);
        photos_update_status(st, NULL);
    } else if (utf8 && utf8[0] == '-') {
        st->scale = fmax(0.1, st->scale * 0.8);
        photos_update_status(st, NULL);
    } else if (utf8 && (utf8[0] == 'r' || utf8[0] == 'R')) {
        st->angle = (st->angle + 90) % 360;
    }
    eran_win_invalidate(win);
}

static eran_win_t *photos_create_window(photos_state_t *st, const char *initial_path, unsigned flags) {
    memset(st, 0, sizeof(*st));
    st->scale = 1.0;
    if (!initial_path || !photos_load(st, initial_path)) {
        char sample[512];
        if (eran_find_asset("afterglow.png", sample, sizeof(sample))) photos_load(st, sample);
        else photos_update_status(st, NULL);
    }
    eran_callbacks_t cbs = {
        .on_draw = photos_draw,
        .on_click = photos_click,
        .on_key = photos_key,
        .user = st
    };
    eran_win_t *win = eran_win_create("Eran Photos", 840, 560, 600, 400, flags, &cbs);
    if (win && !(flags & ERAN_WIN_OFFSCREEN)) {
        char icon[512];
        if (eran_find_asset("photos.svg", icon, sizeof(icon))) eran_win_set_icon_svg(win, icon);
    }
    return win;
}

#ifndef ERAN_APP_LIB
int main(int argc, char **argv) {
    photos_state_t st;
    eran_win_t *win = photos_create_window(&st, argc > 1 ? argv[1] : NULL, ERAN_WIN_NORMAL);
    if (!win) return 1;
    eran_win_run(win);
    if (st.img) cairo_surface_destroy(st.img);
    eran_win_destroy(win);
    return 0;
}
#endif
