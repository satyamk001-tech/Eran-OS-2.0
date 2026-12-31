#define _POSIX_C_SOURCE 200809L

#include "eran_native.h"
#include "eran_ui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    eran_input_t input;
    char history[256];
} calc_state_t;

typedef struct {
    const char *label;
    int role;
} calc_btn_t;

static const calc_btn_t CALC_GRID[6][4] = {
    {{"C", ERAN_BTN_CLEAR}, {"⌫", ERAN_BTN_OP}, {"(", ERAN_BTN_OP}, {")", ERAN_BTN_OP}},
    {{"sqrt(", ERAN_BTN_OP}, {"sin(", ERAN_BTN_OP}, {"cos(", ERAN_BTN_OP}, {"÷", ERAN_BTN_OP}},
    {{"7", ERAN_BTN_DEFAULT}, {"8", ERAN_BTN_DEFAULT}, {"9", ERAN_BTN_DEFAULT}, {"×", ERAN_BTN_OP}},
    {{"4", ERAN_BTN_DEFAULT}, {"5", ERAN_BTN_DEFAULT}, {"6", ERAN_BTN_DEFAULT}, {"-", ERAN_BTN_OP}},
    {{"1", ERAN_BTN_DEFAULT}, {"2", ERAN_BTN_DEFAULT}, {"3", ERAN_BTN_DEFAULT}, {"+", ERAN_BTN_OP}},
    {{"0", ERAN_BTN_DEFAULT}, {".", ERAN_BTN_DEFAULT}, {"^", ERAN_BTN_OP}, {"=", ERAN_BTN_PRIMARY}},
};

static void calc_evaluate(calc_state_t *st) {
    const char *p = st->input.buf;
    while (*p == ' ' || *p == '\t') p++;
    if (!*p) return;

    double val = 0.0;
    char err[256] = {0};
    if (eran_calc_eval(st->input.buf, &val, err, sizeof(err)) == 0) {
        if (fabs(val) < 1e-12) val = 0.0;
        char res[64];
        double rounded = round(val);
        if (fabs(val - rounded) < 1e-12 && fabs(rounded) < 1e15) {
            snprintf(res, sizeof(res), "%lld", (long long)rounded);
        } else {
            snprintf(res, sizeof(res), "%.12g", val);
        }
        snprintf(st->history, sizeof(st->history), "%.240s =", st->input.buf);
        eran_input_set(&st->input, res);
    } else {
        snprintf(st->history, sizeof(st->history), "%s", err[0] ? err : "Invalid expression");
    }
}

static void calc_press(calc_state_t *st, const char *tok) {
    if (strcmp(tok, "C") == 0) {
        eran_input_clear(&st->input);
        st->history[0] = '\0';
    } else if (strcmp(tok, "⌫") == 0) {
        eran_input_backspace(&st->input);
    } else if (strcmp(tok, "=") == 0) {
        calc_evaluate(st);
    } else {
        eran_input_insert(&st->input, tok);
    }
}

static void calc_draw(eran_win_t *win, cairo_t *cr, int w, int h, void *user) {
    calc_state_t *st = (calc_state_t *)user;
    int pad = 14;
    eran_rect_t hist_r = {pad, pad, w - 2 * pad, 24};
    eran_draw_text(cr, hist_r, st->history, 13.0, 0, ERAN_ALIGN_RIGHT, ERAN_COL_MUTED, 0);

    eran_rect_t disp_r = {pad, pad + 30, w - 2 * pad, 56};
    eran_input_draw(win, cr, disp_r, &st->input, 100, 26.0, ERAN_ALIGN_RIGHT);

    int gy = disp_r.y + disp_r.h + 12;
    int gap = 8;
    int cell_w = (w - 2 * pad - 3 * gap) / 4;
    int cell_h = (h - gy - pad - 5 * gap) / 6;
    if (cell_h < 34) cell_h = 34;

    for (int r = 0; r < 6; r++) {
        for (int c = 0; c < 4; c++) {
            int id = 1 + r * 4 + c;
            eran_rect_t br = {
                pad + c * (cell_w + gap),
                gy + r * (cell_h + gap),
                cell_w,
                cell_h
            };
            const calc_btn_t *b = &CALC_GRID[r][c];
            eran_draw_button(win, cr, br, b->label, b->role, id, 0, 16.0);
        }
    }
}

static void calc_click(eran_win_t *win, int id, int x, int y, int button, void *user) {
    (void)x;
    (void)y;
    calc_state_t *st = (calc_state_t *)user;
    if (button != 1) return;
    if (id >= 1 && id <= 24) {
        int idx = id - 1;
        calc_press(st, CALC_GRID[idx / 4][idx % 4].label);
        eran_win_invalidate(win);
    }
}

static void calc_key(eran_win_t *win, int special_key, const char *utf8, unsigned mods, void *user) {
    calc_state_t *st = (calc_state_t *)user;
    if (special_key == ERAN_KEY_RETURN || (utf8 && strcmp(utf8, "=") == 0)) {
        calc_evaluate(st);
        eran_win_invalidate(win);
        return;
    }
    if (special_key == ERAN_KEY_ESCAPE) {
        calc_press(st, "C");
        eran_win_invalidate(win);
        return;
    }
    if (eran_input_handle_key(&st->input, special_key, utf8, mods)) {
        eran_win_invalidate(win);
    }
}

static eran_win_t *calc_create_window(calc_state_t *st, unsigned flags) {
    memset(st, 0, sizeof(*st));
    eran_input_init(&st->input, "0");
    st->input.focused = 1;
    eran_callbacks_t cbs = {
        .on_draw = calc_draw,
        .on_click = calc_click,
        .on_key = calc_key,
        .user = st
    };
    eran_win_t *win = eran_win_create("Eran Calculator", 360, 480, 320, 420, flags, &cbs);
    if (win && !(flags & ERAN_WIN_OFFSCREEN)) {
        char icon[512];
        if (eran_find_asset("calc.svg", icon, sizeof(icon))) eran_win_set_icon_svg(win, icon);
    }
    return win;
}

#ifndef ERAN_APP_LIB
int main(void) {
    calc_state_t st;
    eran_win_t *win = calc_create_window(&st, ERAN_WIN_NORMAL);
    if (!win) return 1;
    eran_win_run(win);
    eran_win_destroy(win);
    return 0;
}
#endif
