#ifndef ERAN_UI_H
#define ERAN_UI_H
void eran_text_contrast_set(int enabled);
int eran_text_contrast_get(void);

#include <cairo/cairo.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>

#define ERAN_WIN_NORMAL     0
#define ERAN_WIN_OFFSCREEN  (1U << 0)
#define ERAN_WIN_FRAMELESS  (1U << 1)
#define ERAN_WIN_DOCK       (1U << 2)
#define ERAN_WIN_DESKTOP    (1U << 3)
#define ERAN_WIN_STAY_TOP   (1U << 4)
#define ERAN_WIN_POPUP      (1U << 5)
#define ERAN_WIN_HIDDEN     (1U << 6)

/* Street Pop / Afterglow palette */
#define ERAN_COL_BG         0x141728U
#define ERAN_COL_PANEL      0x1d2238U
#define ERAN_COL_CARD       0x20253cU
#define ERAN_COL_BTN        0x262c47U
#define ERAN_COL_BTN_HOVER  0x343c60U
#define ERAN_COL_OP         0x32395bU
#define ERAN_COL_ACCENT     0xda542aU
#define ERAN_COL_ACCENT_HV  0xeb6338U
#define ERAN_COL_CLEAR_BG   0x4a2a39U
#define ERAN_COL_CLEAR_FG   0xff9eb0U
#define ERAN_COL_BORDER     0x353d60U
#define ERAN_COL_FG         0xf5f6ffU
#define ERAN_COL_MUTED      0x9ea6c9U
#define ERAN_COL_BLUE       0x9fc5ffU
#define ERAN_COL_GREEN      0x4cd98cU
#define ERAN_COL_WARN       0xffb86bU

enum {
    ERAN_ALIGN_LEFT = 0,
    ERAN_ALIGN_CENTER = 1,
    ERAN_ALIGN_RIGHT = 2
};

enum {
    ERAN_BTN_DEFAULT = 0,
    ERAN_BTN_OP = 1,
    ERAN_BTN_PRIMARY = 2,
    ERAN_BTN_CLEAR = 3,
    ERAN_BTN_TAB = 4,
    ERAN_BTN_GHOST = 5
};

enum {
    ERAN_MOD_SHIFT = 1U << 0,
    ERAN_MOD_CTRL  = 1U << 1,
    ERAN_MOD_ALT   = 1U << 2,
    ERAN_MOD_SUPER = 1U << 3
};

enum {
    ERAN_KEY_NONE = 0,
    ERAN_KEY_BACKSPACE,
    ERAN_KEY_DELETE,
    ERAN_KEY_RETURN,
    ERAN_KEY_ESCAPE,
    ERAN_KEY_TAB,
    ERAN_KEY_LEFT,
    ERAN_KEY_RIGHT,
    ERAN_KEY_UP,
    ERAN_KEY_DOWN,
    ERAN_KEY_HOME,
    ERAN_KEY_END,
    ERAN_KEY_PAGE_UP,
    ERAN_KEY_PAGE_DOWN
};

typedef struct {
    int x;
    int y;
    int w;
    int h;
} eran_rect_t;

typedef struct eran_win eran_win_t;

typedef void (*eran_draw_fn)(eran_win_t *win, cairo_t *cr, int w, int h, void *user);
typedef void (*eran_click_fn)(eran_win_t *win, int id, int x, int y, int button, void *user);
typedef void (*eran_key_fn)(eran_win_t *win, int special_key, const char *utf8, unsigned mods, void *user);
typedef void (*eran_scroll_fn)(eran_win_t *win, int delta_y, int x, int y, void *user);
typedef void (*eran_timer_fn)(eran_win_t *win, void *user);

typedef struct {
    eran_draw_fn on_draw;
    eran_click_fn on_click;
    eran_key_fn on_key;
    eran_scroll_fn on_scroll;
    eran_timer_fn on_timer;
    void *user;
} eran_callbacks_t;

typedef struct {
    char buf[4096];
    size_t len;
    size_t cursor;
    int focused;
    const char *placeholder;
} eran_input_t;

eran_win_t *eran_win_create(const char *title, int w, int h, int min_w, int min_h,
                            unsigned flags, const eran_callbacks_t *cbs);
void eran_win_destroy(eran_win_t *win);
void eran_win_set_icon_svg(eran_win_t *win, const char *svg_path);
void eran_win_set_title(eran_win_t *win, const char *title);
void eran_win_set_timer(eran_win_t *win, int interval_ms);
void eran_win_invalidate(eran_win_t *win);
void eran_win_quit(eran_win_t *win);
void eran_win_run(eran_win_t *win);
void eran_win_move_resize(eran_win_t *win, int x, int y, int w, int h);
void eran_win_set_strut(eran_win_t *win, unsigned long left, unsigned long right,
                        unsigned long top, unsigned long bottom);
void eran_win_show(eran_win_t *win, int visible);
void eran_win_screen_size(const eran_win_t *win, int *w, int *h);
void eran_win_size(const eran_win_t *win, int *w, int *h);

typedef void (*eran_sig_fn)(int sig, void *user);
int eran_wins_run(eran_win_t **wins, int count, volatile sig_atomic_t *sig_flag,
                  eran_sig_fn on_sig, void *sig_user);

/* Offscreen / test helpers */
void eran_win_render_now(eran_win_t *win);
void eran_win_dispatch_click(eran_win_t *win, int x, int y, int button);
void eran_win_dispatch_key(eran_win_t *win, int special_key, const char *utf8, unsigned mods);
void eran_win_dispatch_scroll(eran_win_t *win, int delta_y, int x, int y);
int eran_win_save_png(eran_win_t *win, const char *path);
uint32_t eran_win_pixel(eran_win_t *win, int x, int y);
int eran_win_last_hovered(const eran_win_t *win);
int eran_win_hovered(const eran_win_t *win, eran_rect_t r);

/* Drawing & hit-testing helpers */
int eran_hit(eran_rect_t r, int x, int y);
void eran_add_hit(eran_win_t *win, int id, eran_rect_t r);
void eran_set_rgb(cairo_t *cr, uint32_t rgb, double alpha);
void eran_round_rect(cairo_t *cr, double x, double y, double w, double h, double radius);
void eran_fill_round(cairo_t *cr, eran_rect_t r, double radius, uint32_t rgb, double alpha);
void eran_stroke_round(cairo_t *cr, eran_rect_t r, double radius, uint32_t rgb, double alpha, double lw);
int eran_draw_text(cairo_t *cr, eran_rect_t r, const char *text, double px_size,
                   int bold, int align, uint32_t rgb, int wrap);
int eran_draw_text_ex(cairo_t *cr, eran_rect_t r, const char *text, double px_size,
                      int bold, int mono, int align, uint32_t rgb, int wrap);
void eran_draw_button(eran_win_t *win, cairo_t *cr, eran_rect_t r, const char *label,
                      int role, int id, int active, double px_size);
void eran_draw_progress(cairo_t *cr, eran_rect_t r, double pct, uint32_t fill_rgb);
void eran_draw_scrollbar(cairo_t *cr, eran_rect_t track, int content_h, int scroll_y);
int eran_draw_text_view(eran_win_t *win, cairo_t *cr, eran_rect_t r, const char *text,
                        double px_size, int mono, int scroll_y, int *total_h_out);

typedef const char *(*eran_cell_fn)(int row, int col, char *buf, size_t cap, void *user);
void eran_draw_table(eran_win_t *win, cairo_t *cr, eran_rect_t r, int ncols,
                     const char *const *headers, const int *widths, int nrows,
                     eran_cell_fn cell_fn, void *user, int selected_row,
                     int scroll_y, int row_id_base, int *total_h_out);
int eran_spawn_detached(char *const argv[]);
int eran_capture_cmd(char *const argv[], char *out, size_t cap);

/* UTF-8 text input */
void eran_input_init(eran_input_t *in, const char *placeholder);
void eran_input_set(eran_input_t *in, const char *text);
void eran_input_clear(eran_input_t *in);
void eran_input_insert(eran_input_t *in, const char *utf8);
void eran_input_backspace(eran_input_t *in);
int eran_input_handle_key(eran_input_t *in, int special_key, const char *utf8, unsigned mods);
void eran_input_draw(eran_win_t *win, cairo_t *cr, eran_rect_t r, const eran_input_t *in,
                     int id, double px_size, int align);

/* Asset resolution and SVG/PNG/JPEG loading */
const char *eran_find_asset(const char *rel_name, char *out, size_t cap);
cairo_surface_t *eran_load_svg(const char *path, int w, int h);
cairo_surface_t *eran_load_image(const char *path, int *orig_w, int *orig_h);

#endif /* ERAN_UI_H */
