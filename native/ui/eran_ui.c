#define _POSIX_C_SOURCE 200809L

#include "eran_ui.h"
#include "eran_cfg.h"

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <cairo/cairo-xlib.h>
#include <ctype.h>
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <jpeglib.h>
#include <librsvg/rsvg.h>
#include <pango/pangocairo.h>

#define MAX_HITS 512

typedef struct {
    int id;
    eran_rect_t rect;
} hit_entry_t;

struct eran_win {
    unsigned flags;
    int width;
    int height;
    int hover_x;
    int hover_y;
    int hover_id;
    int dirty;
    int running;
    int timer_ms;
    uint64_t next_tick_ms;

    Display *dpy;
    int screen;
    Window xwin;
    Atom wm_delete;
    XIM xim;
    XIC xic;

    cairo_surface_t *back;
    eran_callbacks_t cbs;
    hit_entry_t hits[MAX_HITS];
    size_t hit_count;
};

static uint64_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000L);
}

static void realloc_back_buffer(eran_win_t *win) {
    if (win->back) cairo_surface_destroy(win->back);
    win->back = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, win->width, win->height);
}

static void apply_x11_window_properties(eran_win_t *win, const char *title, int min_w, int min_h) {
    Display *dpy = win->dpy;
    Window xwin = win->xwin;

    eran_win_set_title(win, title);

    XClassHint ch = {.res_name = "eran", .res_class = "EranOS"};
    XSetClassHint(dpy, xwin, &ch);

    if (min_w > 0 || min_h > 0) {
        XSizeHints *sh = XAllocSizeHints();
        if (sh) {
            sh->flags = PMinSize;
            sh->min_width = min_w > 0 ? min_w : win->width;
            sh->min_height = min_h > 0 ? min_h : win->height;
            XSetWMNormalHints(dpy, xwin, sh);
            XFree(sh);
        }
    }

    if (win->flags & (ERAN_WIN_FRAMELESS | ERAN_WIN_DOCK | ERAN_WIN_DESKTOP | ERAN_WIN_POPUP)) {
        struct {
            unsigned long flags;
            unsigned long functions;
            unsigned long decorations;
            long input_mode;
            unsigned long status;
        } motif = {2, 0, 0, 0, 0};
        Atom mwm = XInternAtom(dpy, "_MOTIF_WM_HINTS", False);
        XChangeProperty(dpy, xwin, mwm, mwm, 32, PropModeReplace, (unsigned char *)&motif, 5);
    }

    Atom wm_type = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE", False);
    if (win->flags & ERAN_WIN_DOCK) {
        Atom dock = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_DOCK", False);
        XChangeProperty(dpy, xwin, wm_type, XA_ATOM, 32, PropModeReplace, (unsigned char *)&dock, 1);
    } else if (win->flags & ERAN_WIN_DESKTOP) {
        Atom desk = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_DESKTOP", False);
        XChangeProperty(dpy, xwin, wm_type, XA_ATOM, 32, PropModeReplace, (unsigned char *)&desk, 1);
    }

    if (win->flags & ERAN_WIN_STAY_TOP) {
        Atom state = XInternAtom(dpy, "_NET_WM_STATE", False);
        Atom above = XInternAtom(dpy, "_NET_WM_STATE_ABOVE", False);
        XChangeProperty(dpy, xwin, state, XA_ATOM, 32, PropModeReplace, (unsigned char *)&above, 1);
    }
}

eran_win_t *eran_win_create(const char *title, int w, int h, int min_w, int min_h,
                            unsigned flags, const eran_callbacks_t *cbs) {
    eran_win_t *win = calloc(1, sizeof(*win));
    if (!win) return NULL;
    win->flags = flags;
    win->width = w > 1 ? w : 1;
    win->height = h > 1 ? h : 1;
    win->hover_x = -1;
    win->hover_y = -1;
    win->dirty = 1;
    if (cbs) win->cbs = *cbs;

    if (!(flags & ERAN_WIN_OFFSCREEN)) {
        win->dpy = XOpenDisplay(NULL);
        if (!win->dpy) {
            free(win);
            return NULL;
        }
        win->screen = DefaultScreen(win->dpy);
        Window root = RootWindow(win->dpy, win->screen);
        XSetWindowAttributes swa;
        swa.background_pixel = ERAN_COL_BG;
        swa.event_mask = ExposureMask | StructureNotifyMask | KeyPressMask |
                         ButtonPressMask | ButtonReleaseMask | PointerMotionMask | LeaveWindowMask;
        swa.override_redirect = (flags & ERAN_WIN_POPUP) ? True : False;
        unsigned long mask = CWBackPixel | CWEventMask | (swa.override_redirect ? CWOverrideRedirect : 0UL);
        win->xwin = XCreateWindow(win->dpy, root, 0, 0, (unsigned)win->width, (unsigned)win->height,
                                  0, CopyFromParent, InputOutput, CopyFromParent,
                                  mask, &swa);
        win->wm_delete = XInternAtom(win->dpy, "WM_DELETE_WINDOW", False);
        XSetWMProtocols(win->dpy, win->xwin, &win->wm_delete, 1);
        apply_x11_window_properties(win, title ? title : "Eran OS", min_w, min_h);

        win->xim = XOpenIM(win->dpy, NULL, NULL, NULL);
        if (win->xim) {
            win->xic = XCreateIC(win->xim, XNInputStyle, XIMPreeditNothing | XIMStatusNothing,
                                 XNClientWindow, win->xwin, XNFocusWindow, win->xwin, NULL);
        }
        if (!(flags & ERAN_WIN_HIDDEN)) {
            XMapWindow(win->dpy, win->xwin);
        }
        XFlush(win->dpy);
    }

    realloc_back_buffer(win);
    return win;
}

void eran_win_destroy(eran_win_t *win) {
    if (!win) return;
    if (win->back) cairo_surface_destroy(win->back);
    if (win->xic) XDestroyIC(win->xic);
    if (win->xim) XCloseIM(win->xim);
    if (win->dpy) {
        XDestroyWindow(win->dpy, win->xwin);
        XCloseDisplay(win->dpy);
    }
    free(win);
}

void eran_win_set_title(eran_win_t *win, const char *title) {
    if (!win || !win->dpy || !title) return;
    XStoreName(win->dpy, win->xwin, title);
    Atom net_name = XInternAtom(win->dpy, "_NET_WM_NAME", False);
    Atom utf8 = XInternAtom(win->dpy, "UTF8_STRING", False);
    XChangeProperty(win->dpy, win->xwin, net_name, utf8, 8, PropModeReplace,
                    (const unsigned char *)title, (int)strlen(title));
}

void eran_win_set_icon_svg(eran_win_t *win, const char *svg_path) {
    if (!win || !win->dpy || !svg_path) return;
    cairo_surface_t *s = eran_load_svg(svg_path, 48, 48);
    if (!s) return;
    cairo_surface_flush(s);
    const unsigned char *px = cairo_image_surface_get_data(s);
    int stride = cairo_image_surface_get_stride(s);
    unsigned long *prop = malloc((2U + 48U * 48U) * sizeof(unsigned long));
    if (prop) {
        prop[0] = 48;
        prop[1] = 48;
        for (int y = 0; y < 48; y++) {
            const uint32_t *row = (const uint32_t *)(px + y * stride);
            for (int x = 0; x < 48; x++) prop[2 + y * 48 + x] = row[x];
        }
        Atom net_icon = XInternAtom(win->dpy, "_NET_WM_ICON", False);
        XChangeProperty(win->dpy, win->xwin, net_icon, XA_CARDINAL, 32, PropModeReplace,
                        (unsigned char *)prop, 2 + 48 * 48);
        free(prop);
    }
    cairo_surface_destroy(s);
}

void eran_win_set_timer(eran_win_t *win, int interval_ms) {
    if (!win) return;
    win->timer_ms = interval_ms;
    win->next_tick_ms = interval_ms > 0 ? now_ms() + (uint64_t)interval_ms : 0;
}

void eran_win_invalidate(eran_win_t *win) {
    if (win) win->dirty = 1;
}

void eran_win_quit(eran_win_t *win) {
    if (win) win->running = 0;
}

void eran_win_size(const eran_win_t *win, int *w, int *h) {
    if (!win) return;
    if (w) *w = win->width;
    if (h) *h = win->height;
}

void eran_win_render_now(eran_win_t *win) {
    if (!win || !win->back) return;
    win->hit_count = 0;
    win->hover_id = 0;

    cairo_t *cr = cairo_create(win->back);
    eran_set_rgb(cr, ERAN_COL_BG, 1.0);
    cairo_paint(cr);
    if (win->cbs.on_draw) {
        win->cbs.on_draw(win, cr, win->width, win->height, win->cbs.user);
    }
    cairo_destroy(cr);

    if (win->dpy) {
        Visual *vis = DefaultVisual(win->dpy, win->screen);
        cairo_surface_t *xs = cairo_xlib_surface_create(win->dpy, win->xwin, vis, win->width, win->height);
        cairo_t *xcr = cairo_create(xs);
        cairo_set_source_surface(xcr, win->back, 0, 0);
        cairo_paint(xcr);
        cairo_destroy(xcr);
        cairo_surface_destroy(xs);
        XFlush(win->dpy);
    }
    win->dirty = 0;
}

static int find_hit_id(const eran_win_t *win, int x, int y) {
    for (size_t i = win->hit_count; i > 0; i--) {
        if (eran_hit(win->hits[i - 1].rect, x, y)) return win->hits[i - 1].id;
    }
    return 0;
}

void eran_win_dispatch_click(eran_win_t *win, int x, int y, int button) {
    if (!win) return;
    win->hover_x = x;
    win->hover_y = y;
    int id = find_hit_id(win, x, y);
    if (win->cbs.on_click) win->cbs.on_click(win, id, x, y, button, win->cbs.user);
    win->dirty = 1;
}

void eran_win_dispatch_key(eran_win_t *win, int special_key, const char *utf8, unsigned mods) {
    if (!win) return;
    if (win->cbs.on_key) win->cbs.on_key(win, special_key, utf8, mods, win->cbs.user);
    win->dirty = 1;
}

void eran_win_dispatch_scroll(eran_win_t *win, int delta_y, int x, int y) {
    if (!win) return;
    if (win->cbs.on_scroll) win->cbs.on_scroll(win, delta_y, x, y, win->cbs.user);
    win->dirty = 1;
}

int eran_win_save_png(eran_win_t *win, const char *path) {
    if (!win || !win->back || !path) return -1;
    return cairo_surface_write_to_png(win->back, path) == CAIRO_STATUS_SUCCESS ? 0 : -1;
}

uint32_t eran_win_pixel(eran_win_t *win, int x, int y) {
    if (!win || !win->back || x < 0 || y < 0 || x >= win->width || y >= win->height) return 0;
    cairo_surface_flush(win->back);
    const unsigned char *data = cairo_image_surface_get_data(win->back);
    int stride = cairo_image_surface_get_stride(win->back);
    return *(const uint32_t *)(data + y * stride + x * 4);
}

int eran_win_last_hovered(const eran_win_t *win) {
    return win ? find_hit_id(win, win->hover_x, win->hover_y) : 0;
}

int eran_win_hovered(const eran_win_t *win, eran_rect_t r) {
    return win ? eran_hit(r, win->hover_x, win->hover_y) : 0;
}

static int translate_special_key(KeySym ks) {
    switch (ks) {
    case XK_BackSpace: return ERAN_KEY_BACKSPACE;
    case XK_Delete:    return ERAN_KEY_DELETE;
    case XK_Return:
    case XK_KP_Enter:  return ERAN_KEY_RETURN;
    case XK_Escape:    return ERAN_KEY_ESCAPE;
    case XK_Tab:
    case XK_ISO_Left_Tab: return ERAN_KEY_TAB;
    case XK_Left:      return ERAN_KEY_LEFT;
    case XK_Right:     return ERAN_KEY_RIGHT;
    case XK_Up:        return ERAN_KEY_UP;
    case XK_Down:      return ERAN_KEY_DOWN;
    case XK_Home:      return ERAN_KEY_HOME;
    case XK_End:       return ERAN_KEY_END;
    case XK_Page_Up:   return ERAN_KEY_PAGE_UP;
    case XK_Page_Down: return ERAN_KEY_PAGE_DOWN;
    default:           return ERAN_KEY_NONE;
    }
}

static void handle_x_key(eran_win_t *win, XKeyEvent *kev) {
    char buf[64] = {0};
    KeySym ks = NoSymbol;
    int len = 0;
    if (win->xic) {
        Status st = 0;
        len = Xutf8LookupString(win->xic, kev, buf, (int)sizeof(buf) - 1, &ks, &st);
    } else {
        len = XLookupString(kev, buf, (int)sizeof(buf) - 1, &ks, NULL);
    }
    if (len < 0) len = 0;
    buf[len] = '\0';

    unsigned mods = 0;
    if (kev->state & ShiftMask) mods |= ERAN_MOD_SHIFT;
    if (kev->state & ControlMask) mods |= ERAN_MOD_CTRL;
    if (kev->state & Mod1Mask) mods |= ERAN_MOD_ALT;
    if (kev->state & Mod4Mask) mods |= ERAN_MOD_SUPER;

    int special = translate_special_key(ks);
    if ((mods & (ERAN_MOD_CTRL | ERAN_MOD_ALT | ERAN_MOD_SUPER)) || special != ERAN_KEY_NONE) {
        if (special != ERAN_KEY_NONE) buf[0] = '\0';
        else if (len == 1 && (unsigned char)buf[0] < 0x20) {
            KeySym base_ks = XLookupKeysym(kev, 0);
            if (base_ks >= 0x20 && base_ks < 0x7f) {
                buf[0] = (char)base_ks;
                buf[1] = '\0';
            } else {
                buf[0] = '\0';
            }
        }
    } else if (len > 0 && (unsigned char)buf[0] < 0x20) {
        buf[0] = '\0';
    }

    eran_win_dispatch_key(win, special, buf, mods);
}

static void process_x_events(eran_win_t *win) {
    while (win->running && XPending(win->dpy) > 0) {
        XEvent ev;
        XNextEvent(win->dpy, &ev);
        if (XFilterEvent(&ev, None)) continue;
        switch (ev.type) {
        case ClientMessage:
            if ((Atom)ev.xclient.data.l[0] == win->wm_delete) win->running = 0;
            break;
        case Expose:
            if (ev.xexpose.count == 0) win->dirty = 1;
            break;
        case ConfigureNotify:
            if (ev.xconfigure.width != win->width || ev.xconfigure.height != win->height) {
                win->width = ev.xconfigure.width > 1 ? ev.xconfigure.width : 1;
                win->height = ev.xconfigure.height > 1 ? ev.xconfigure.height : 1;
                realloc_back_buffer(win);
                win->dirty = 1;
            }
            break;
        case MotionNotify: {
            win->hover_x = ev.xmotion.x;
            win->hover_y = ev.xmotion.y;
            int id = find_hit_id(win, win->hover_x, win->hover_y);
            if (id != win->hover_id) {
                win->hover_id = id;
                win->dirty = 1;
            }
            break;
        }
        case LeaveNotify:
            win->hover_x = -1;
            win->hover_y = -1;
            win->dirty = 1;
            break;
        case ButtonPress:
            if (ev.xbutton.button == Button4) {
                eran_win_dispatch_scroll(win, -48, ev.xbutton.x, ev.xbutton.y);
            } else if (ev.xbutton.button == Button5) {
                eran_win_dispatch_scroll(win, 48, ev.xbutton.x, ev.xbutton.y);
            } else {
                eran_win_dispatch_click(win, ev.xbutton.x, ev.xbutton.y, (int)ev.xbutton.button);
            }
            break;
        case KeyPress:
            handle_x_key(win, &ev.xkey);
            break;
        default:
            break;
        }
    }
}

void eran_win_move_resize(eran_win_t *win, int x, int y, int w, int h) {
    if (!win) return;
    w = w > 1 ? w : 1;
    h = h > 1 ? h : 1;
    if (w != win->width || h != win->height) {
        win->width = w;
        win->height = h;
        realloc_back_buffer(win);
        win->dirty = 1;
    }
    if (win->dpy) {
        XMoveResizeWindow(win->dpy, win->xwin, x, y, (unsigned)w, (unsigned)h);
        XFlush(win->dpy);
    }
}

void eran_win_set_strut(eran_win_t *win, unsigned long left, unsigned long right,
                        unsigned long top, unsigned long bottom) {
    if (!win || !win->dpy) return;
    unsigned long vals[4] = {left, right, top, bottom};
    Atom strut = XInternAtom(win->dpy, "_NET_WM_STRUT", False);
    XChangeProperty(win->dpy, win->xwin, strut, XA_CARDINAL, 32, PropModeReplace,
                    (unsigned char *)vals, 4);
    XFlush(win->dpy);
}

void eran_win_show(eran_win_t *win, int visible) {
    if (!win || !win->dpy) return;
    if (visible) {
        XMapRaised(win->dpy, win->xwin);
        XSync(win->dpy, False);
        if (win->flags & ERAN_WIN_POPUP) {
            XSetInputFocus(win->dpy, win->xwin, RevertToParent, CurrentTime);
        }
        win->dirty = 1;
    } else {
        XUnmapWindow(win->dpy, win->xwin);
    }
    XFlush(win->dpy);
}

void eran_win_screen_size(const eran_win_t *win, int *w, int *h) {
    if (win && win->dpy) {
        Screen *sc = ScreenOfDisplay(win->dpy, win->screen);
        if (w) *w = WidthOfScreen(sc);
        if (h) *h = HeightOfScreen(sc);
    } else {
        if (w) *w = win ? win->width : 1024;
        if (h) *h = win ? win->height : 768;
    }
}

int eran_wins_run(eran_win_t **wins, int count, volatile sig_atomic_t *sig_flag,
                  eran_sig_fn on_sig, void *sig_user) {
    if (!wins || count <= 0 || !wins[0] || !wins[0]->dpy) return 1;
    for (int i = 0; i < count; i++) {
        if (wins[i]) wins[i]->running = 1;
    }
    while (wins[0]->running) {
        if (sig_flag && *sig_flag) {
            int s = (int)*sig_flag;
            *sig_flag = 0;
            if (on_sig) on_sig(s, sig_user);
        }
        for (int i = 0; i < count; i++) {
            eran_win_t *w = wins[i];
            if (!w || !w->dpy) continue;
            process_x_events(w);
            if (w->timer_ms > 0 && w->next_tick_ms > 0) {
                uint64_t t = now_ms();
                if (t >= w->next_tick_ms) {
                    w->next_tick_ms = t + (uint64_t)w->timer_ms;
                    if (w->cbs.on_timer) w->cbs.on_timer(w, w->cbs.user);
                }
            }
            if (w->dirty) eran_win_render_now(w);
        }
        if (!wins[0]->running) break;

        struct pollfd pfds[16];
        int nfds = 0;
        int pending = 0;
        int min_timeout = -1;
        uint64_t t = now_ms();
        for (int i = 0; i < count && nfds < 16; i++) {
            eran_win_t *w = wins[i];
            if (!w || !w->dpy) continue;
            if (XPending(w->dpy) > 0) {
                pending = 1;
                break;
            }
            pfds[nfds++] = (struct pollfd){.fd = ConnectionNumber(w->dpy), .events = POLLIN};
            if (w->timer_ms > 0 && w->next_tick_ms > 0) {
                int to = t >= w->next_tick_ms ? 0 : (int)(w->next_tick_ms - t);
                if (min_timeout < 0 || to < min_timeout) min_timeout = to;
            }
        }
        if (!pending && nfds > 0) poll(pfds, (nfds_t)nfds, min_timeout);
    }
    return 0;
}

void eran_win_run(eran_win_t *win) {
    eran_wins_run(&win, 1, NULL, NULL, NULL);
}

int eran_hit(eran_rect_t r, int x, int y) {
    return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

void eran_add_hit(eran_win_t *win, int id, eran_rect_t r) {
    if (!win || id <= 0 || win->hit_count >= MAX_HITS) return;
    win->hits[win->hit_count++] = (hit_entry_t){.id = id, .rect = r};
}

void eran_set_rgb(cairo_t *cr, uint32_t rgb, double alpha) {
    double r = ((rgb >> 16) & 0xffU) / 255.0;
    double g = ((rgb >> 8) & 0xffU) / 255.0;
    double b = (rgb & 0xffU) / 255.0;
    cairo_set_source_rgba(cr, r, g, b, alpha);
}

void eran_round_rect(cairo_t *cr, double x, double y, double w, double h, double radius) {
    double rad = radius;
    if (rad * 2.0 > w) rad = w / 2.0;
    if (rad * 2.0 > h) rad = h / 2.0;
    if (rad <= 0.0) {
        cairo_rectangle(cr, x, y, w, h);
        return;
    }
    const double deg = 3.14159265358979323846 / 180.0;
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - rad, y + rad, rad, -90.0 * deg, 0.0);
    cairo_arc(cr, x + w - rad, y + h - rad, rad, 0.0, 90.0 * deg);
    cairo_arc(cr, x + rad, y + h - rad, rad, 90.0 * deg, 180.0 * deg);
    cairo_arc(cr, x + rad, y + rad, rad, 180.0 * deg, 270.0 * deg);
    cairo_close_path(cr);
}

void eran_fill_round(cairo_t *cr, eran_rect_t r, double radius, uint32_t rgb, double alpha) {
    eran_round_rect(cr, r.x, r.y, r.w, r.h, radius);
    eran_set_rgb(cr, rgb, alpha);
    cairo_fill(cr);
}

void eran_stroke_round(cairo_t *cr, eran_rect_t r, double radius, uint32_t rgb, double alpha, double lw) {
    eran_round_rect(cr, r.x + lw * 0.5, r.y + lw * 0.5, r.w - lw, r.h - lw, radius);
    eran_set_rgb(cr, rgb, alpha);
    cairo_set_line_width(cr, lw);
    cairo_stroke(cr);
}

static int extra_contrast = -1;
int eran_text_contrast_get(void) {
    if (extra_contrast < 0) {
        char val[8];
        eran_cfg_get("contrast", val, sizeof(val), "0");
        extra_contrast = !strcmp(val, "1");
    }
    return extra_contrast;
}

void eran_text_contrast_set(int enabled) {
    extra_contrast = !!enabled;
    eran_cfg_set("contrast", enabled ? "1" : "0");
}

int eran_draw_text_ex(cairo_t *cr, eran_rect_t r, const char *text, double px_size,
                      int bold, int mono, int align, uint32_t rgb, int wrap) {
    if (!text || !text[0] || r.w <= 0) return 0;
    if (eran_text_contrast_get() && (rgb == ERAN_COL_MUTED || rgb == ERAN_COL_FG)) {
        rgb = 0xffffffU;
        bold = 1;
    }
    PangoLayout *layout = pango_cairo_create_layout(cr);
    PangoFontDescription *desc = pango_font_description_new();
    pango_font_description_set_family(desc, mono ? "DejaVu Sans Mono, monospace"
                                                 : "Inter, DejaVu Sans, Noto Sans Devanagari");
    pango_font_description_set_absolute_size(desc, px_size * PANGO_SCALE);
    pango_font_description_set_weight(desc, bold ? PANGO_WEIGHT_BOLD : PANGO_WEIGHT_NORMAL);
    pango_layout_set_font_description(layout, desc);
    pango_font_description_free(desc);

    pango_layout_set_text(layout, text, -1);
    pango_layout_set_width(layout, r.w * PANGO_SCALE);
    pango_layout_set_wrap(layout, wrap ? PANGO_WRAP_WORD_CHAR : PANGO_WRAP_WORD);
    pango_layout_set_ellipsize(layout, wrap ? PANGO_ELLIPSIZE_NONE : PANGO_ELLIPSIZE_END);
    pango_layout_set_alignment(layout, align == ERAN_ALIGN_RIGHT ? PANGO_ALIGN_RIGHT
                                     : align == ERAN_ALIGN_CENTER ? PANGO_ALIGN_CENTER
                                                                  : PANGO_ALIGN_LEFT);

    int lw = 0, lh = 0;
    pango_layout_get_pixel_size(layout, &lw, &lh);
    int dy = wrap ? 0 : (r.h > lh ? (r.h - lh) / 2 : 0);

    cairo_save(cr);
    cairo_rectangle(cr, r.x, r.y, r.w, r.h > 0 ? r.h : lh + 4);
    cairo_clip(cr);
    eran_set_rgb(cr, rgb, 1.0);
    cairo_move_to(cr, r.x, r.y + dy);
    pango_cairo_show_layout(cr, layout);
    cairo_restore(cr);

    g_object_unref(layout);
    return lh;
}

int eran_draw_text(cairo_t *cr, eran_rect_t r, const char *text, double px_size,
                   int bold, int align, uint32_t rgb, int wrap) {
    return eran_draw_text_ex(cr, r, text, px_size, bold, 0, align, rgb, wrap);
}

void eran_draw_button(eran_win_t *win, cairo_t *cr, eran_rect_t r, const char *label,
                      int role, int id, int active, double px_size) {
    int hovered = (id > 0 && eran_hit(r, win->hover_x, win->hover_y));
    if (hovered) win->hover_id = id;
    eran_add_hit(win, id, r);

    uint32_t bg = ERAN_COL_BTN;
    uint32_t fg = ERAN_COL_FG;
    if (role == ERAN_BTN_OP) {
        bg = hovered ? ERAN_COL_BTN_HOVER : ERAN_COL_OP;
        fg = ERAN_COL_BLUE;
    } else if (role == ERAN_BTN_PRIMARY || active) {
        bg = hovered ? ERAN_COL_ACCENT_HV : ERAN_COL_ACCENT;
        fg = 0xffffffU;
    } else if (role == ERAN_BTN_CLEAR) {
        bg = hovered ? 0x5c3446U : ERAN_COL_CLEAR_BG;
        fg = ERAN_COL_CLEAR_FG;
    } else if (role == ERAN_BTN_TAB) {
        bg = hovered ? ERAN_COL_BTN_HOVER : ERAN_COL_PANEL;
        fg = ERAN_COL_MUTED;
    } else if (role == ERAN_BTN_GHOST) {
        bg = hovered ? ERAN_COL_OP : ERAN_COL_CARD;
        fg = ERAN_COL_FG;
    } else {
        bg = hovered ? ERAN_COL_BTN_HOVER : ERAN_COL_BTN;
    }

    double radius = (role == ERAN_BTN_TAB) ? 16.0 : 10.0;
    eran_fill_round(cr, r, radius, bg, 1.0);
    if (role == ERAN_BTN_TAB && !active) {
        eran_stroke_round(cr, r, radius, ERAN_COL_BORDER, 1.0, 1.0);
    }
    int hpad = r.w <= 40 ? 2 : 8;
    eran_rect_t text_rect = {r.x + hpad, r.y, r.w - 2 * hpad, r.h};
    eran_draw_text(cr, text_rect, label, px_size > 0 ? px_size : 15.0, 1, ERAN_ALIGN_CENTER, fg, 0);
}

void eran_draw_progress(cairo_t *cr, eran_rect_t r, double pct, uint32_t fill_rgb) {
    if (pct < 0.0) pct = 0.0;
    if (pct > 100.0) pct = 100.0;
    eran_fill_round(cr, r, r.h / 2.0, 0x282d4aU, 1.0);
    int fw = (int)((r.w * pct) / 100.0);
    if (fw > 2) {
        eran_rect_t fill = {r.x, r.y, fw, r.h};
        eran_fill_round(cr, fill, r.h / 2.0, fill_rgb ? fill_rgb : ERAN_COL_ACCENT, 1.0);
    }
}

void eran_draw_scrollbar(cairo_t *cr, eran_rect_t track, int content_h, int scroll_y) {
    if (content_h <= track.h || track.h <= 10) return;
    eran_fill_round(cr, track, track.w / 2.0, ERAN_COL_PANEL, 0.7);
    int thumb_h = (track.h * track.h) / content_h;
    if (thumb_h < 28) thumb_h = 28;
    int max_scroll = content_h - track.h;
    int max_y = track.h - thumb_h;
    int ty = track.y + (max_scroll > 0 ? (scroll_y * max_y) / max_scroll : 0);
    eran_rect_t thumb = {track.x, ty, track.w, thumb_h};
    eran_fill_round(cr, thumb, track.w / 2.0, ERAN_COL_BLUE, 0.55);
}

int eran_draw_text_view(eran_win_t *win, cairo_t *cr, eran_rect_t r, const char *text,
                        double px_size, int mono, int scroll_y, int *total_h_out) {
    (void)win;
    eran_fill_round(cr, r, 10.0, 0x191d31U, 1.0);
    eran_stroke_round(cr, r, 10.0, ERAN_COL_BORDER, 1.0, 1.0);

    int pad = 12;
    int text_w = r.w - pad * 2 - 12;
    if (text_w <= 20) return 0;

    PangoLayout *layout = pango_cairo_create_layout(cr);
    PangoFontDescription *desc = pango_font_description_new();
    pango_font_description_set_family(desc, mono ? "DejaVu Sans Mono, monospace"
                                                 : "Inter, DejaVu Sans, Noto Sans Devanagari");
    pango_font_description_set_absolute_size(desc, px_size * PANGO_SCALE);
    pango_layout_set_font_description(layout, desc);
    pango_font_description_free(desc);
    pango_layout_set_text(layout, text ? text : "", -1);
    pango_layout_set_width(layout, text_w * PANGO_SCALE);
    pango_layout_set_wrap(layout, PANGO_WRAP_WORD_CHAR);

    int lw = 0, lh = 0;
    pango_layout_get_pixel_size(layout, &lw, &lh);
    int content_h = lh + pad * 2;
    if (total_h_out) *total_h_out = content_h;

    int max_scroll = content_h > r.h ? content_h - r.h : 0;
    if (scroll_y < 0) scroll_y = 0;
    if (scroll_y > max_scroll) scroll_y = max_scroll;

    cairo_save(cr);
    cairo_rectangle(cr, r.x + 2, r.y + 2, r.w - 4, r.h - 4);
    cairo_clip(cr);
    eran_set_rgb(cr, 0xeef1ffU, 1.0);
    cairo_move_to(cr, r.x + pad, r.y + pad - scroll_y);
    pango_cairo_show_layout(cr, layout);
    cairo_restore(cr);

    g_object_unref(layout);
    eran_rect_t track = {r.x + r.w - 9, r.y + 8, 5, r.h - 16};
    eran_draw_scrollbar(cr, track, content_h, scroll_y);
    return scroll_y;
}

void eran_draw_table(eran_win_t *win, cairo_t *cr, eran_rect_t r, int ncols,
                     const char *const *headers, const int *widths, int nrows,
                     eran_cell_fn cell_fn, void *user, int selected_row,
                     int scroll_y, int row_id_base, int *total_h_out) {
    eran_fill_round(cr, r, 10.0, 0x191d31U, 1.0);
    eran_stroke_round(cr, r, 10.0, ERAN_COL_BORDER, 1.0, 1.0);
    if (ncols <= 0 || r.w <= 40 || r.h <= 40) return;

    int hdr_h = 32;
    int row_h = 28;
    int body_h = r.h - hdr_h;
    int content_h = nrows * row_h;
    if (total_h_out) *total_h_out = content_h;

    int max_scroll = content_h > body_h ? content_h - body_h : 0;
    if (scroll_y < 0) scroll_y = 0;
    if (scroll_y > max_scroll) scroll_y = max_scroll;

    int flex_used = 0, flex_cols = 0;
    for (int c = 0; c < ncols; c++) {
        if (widths[c] > 0) flex_used += widths[c];
        else flex_cols++;
    }
    int avail_w = r.w - 14;
    int flex_w = flex_cols > 0 ? (avail_w - flex_used) / flex_cols : 0;
    if (flex_w < 60) flex_w = 60;

    /* Header */
    eran_rect_t hdr_r = {r.x + 1, r.y + 1, r.w - 2, hdr_h};
    eran_fill_round(cr, hdr_r, 8.0, 0x212640U, 1.0);
    int cx = r.x + 8;
    for (int c = 0; c < ncols; c++) {
        int cw = widths[c] > 0 ? widths[c] : flex_w;
        eran_draw_text(cr, (eran_rect_t){cx, r.y, cw - 8, hdr_h}, headers[c], 12.5, 1,
                       ERAN_ALIGN_LEFT, 0xcfd5efU, 0);
        cx += cw;
    }

    /* Visible rows */
    cairo_save(cr);
    cairo_rectangle(cr, r.x + 2, r.y + hdr_h, r.w - 12, body_h - 2);
    cairo_clip(cr);

    int first_row = scroll_y / row_h;
    int last_row = (scroll_y + body_h) / row_h + 1;
    if (last_row > nrows) last_row = nrows;

    char cell[256];
    for (int row = first_row; row < last_row; row++) {
        int ry = r.y + hdr_h + row * row_h - scroll_y;
        eran_rect_t rr = {r.x + 3, ry + 1, r.w - 14, row_h - 2};
        if (row_id_base > 0) eran_add_hit(win, row_id_base + row, rr);

        if (row == selected_row) {
            eran_fill_round(cr, rr, 6.0, ERAN_COL_ACCENT, 1.0);
        } else if (eran_hit(rr, win->hover_x, win->hover_y)) {
            eran_fill_round(cr, rr, 6.0, 0x252b47U, 1.0);
        } else if (row % 2 == 1) {
            eran_fill_round(cr, rr, 0.0, 0x161a2cU, 1.0);
        }

        cx = r.x + 8;
        for (int c = 0; c < ncols; c++) {
            int cw = widths[c] > 0 ? widths[c] : flex_w;
            cell[0] = '\0';
            const char *txt = cell_fn(row, c, cell, sizeof(cell), user);
            eran_draw_text(cr, (eran_rect_t){cx, ry, cw - 8, row_h}, txt ? txt : "", 12.5,
                           row == selected_row, ERAN_ALIGN_LEFT,
                           row == selected_row ? 0xffffffU : ERAN_COL_FG, 0);
            cx += cw;
        }
    }
    cairo_restore(cr);

    eran_rect_t track = {r.x + r.w - 9, r.y + hdr_h + 4, 5, body_h - 8};
    eran_draw_scrollbar(cr, track, content_h, scroll_y);
}

int eran_spawn_detached(char *const argv[]) {
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        setsid();
        execvp(argv[0], argv);
        _exit(127);
    }
    return 0;
}

int eran_capture_cmd(char *const argv[], char *out, size_t cap) {
    if (!out || cap == 0) return -1;
    out[0] = '\0';
    int pfd[2];
    if (pipe(pfd) != 0) return -1;
    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]);
        close(pfd[1]);
        return -1;
    }
    if (pid == 0) {
        close(pfd[0]);
        dup2(pfd[1], STDOUT_FILENO);
        close(pfd[1]);
        execvp(argv[0], argv);
        _exit(127);
    }
    close(pfd[1]);
    size_t pos = 0;
    while (pos + 1 < cap) {
        ssize_t r = read(pfd[0], out + pos, cap - 1 - pos);
        if (r < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (r == 0) break;
        pos += (size_t)r;
    }
    close(pfd[0]);
    while (pos > 0 && (out[pos - 1] == '\n' || out[pos - 1] == '\r' || out[pos - 1] == ' ')) {
        pos--;
    }
    out[pos] = '\0';
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    return (WIFEXITED(st) && WEXITSTATUS(st) == 0) ? 0 : -1;
}

void eran_input_init(eran_input_t *in, const char *placeholder) {
    memset(in, 0, sizeof(*in));
    in->placeholder = placeholder;
}

void eran_input_set(eran_input_t *in, const char *text) {
    if (!in) return;
    if (!text) text = "";
    size_t n = strlen(text);
    if (n >= sizeof(in->buf)) n = sizeof(in->buf) - 1;
    memcpy(in->buf, text, n);
    in->buf[n] = '\0';
    in->len = n;
    in->cursor = n;
}

void eran_input_clear(eran_input_t *in) {
    eran_input_set(in, "");
}

void eran_input_insert(eran_input_t *in, const char *utf8) {
    if (!in || !utf8 || !utf8[0]) return;
    size_t add = strlen(utf8);
    if (in->len + add >= sizeof(in->buf)) return;
    memmove(in->buf + in->cursor + add, in->buf + in->cursor, in->len - in->cursor + 1);
    memcpy(in->buf + in->cursor, utf8, add);
    in->len += add;
    in->cursor += add;
}

void eran_input_backspace(eran_input_t *in) {
    if (!in || in->cursor == 0) return;
    size_t prev = in->cursor - 1;
    while (prev > 0 && ((unsigned char)in->buf[prev] & 0xC0) == 0x80) prev--;
    size_t delta = in->cursor - prev;
    memmove(in->buf + prev, in->buf + in->cursor, in->len - in->cursor + 1);
    in->len -= delta;
    in->cursor = prev;
}

int eran_input_handle_key(eran_input_t *in, int special_key, const char *utf8, unsigned mods) {
    if (!in || !in->focused) return 0;
    if ((mods & ERAN_MOD_CTRL) && utf8 && (utf8[0] == 'u' || utf8[0] == 'U')) {
        eran_input_clear(in);
        return 1;
    }
    if (special_key == ERAN_KEY_BACKSPACE) {
        eran_input_backspace(in);
        return 1;
    }
    if (special_key == ERAN_KEY_DELETE && in->cursor < in->len) {
        size_t next = in->cursor + 1;
        while (next < in->len && ((unsigned char)in->buf[next] & 0xC0) == 0x80) next++;
        memmove(in->buf + in->cursor, in->buf + next, in->len - next + 1);
        in->len -= (next - in->cursor);
        return 1;
    }
    if (special_key == ERAN_KEY_LEFT && in->cursor > 0) {
        in->cursor--;
        while (in->cursor > 0 && ((unsigned char)in->buf[in->cursor] & 0xC0) == 0x80) in->cursor--;
        return 1;
    }
    if (special_key == ERAN_KEY_RIGHT && in->cursor < in->len) {
        in->cursor++;
        while (in->cursor < in->len && ((unsigned char)in->buf[in->cursor] & 0xC0) == 0x80) in->cursor++;
        return 1;
    }
    if (special_key == ERAN_KEY_HOME) {
        in->cursor = 0;
        return 1;
    }
    if (special_key == ERAN_KEY_END) {
        in->cursor = in->len;
        return 1;
    }
    if (!(mods & (ERAN_MOD_CTRL | ERAN_MOD_ALT | ERAN_MOD_SUPER)) && utf8 && utf8[0]) {
        eran_input_insert(in, utf8);
        return 1;
    }
    return 0;
}

void eran_input_draw(eran_win_t *win, cairo_t *cr, eran_rect_t r, const eran_input_t *in,
                     int id, double px_size, int align) {
    eran_add_hit(win, id, r);
    eran_fill_round(cr, r, 12.0, ERAN_COL_PANEL, 1.0);
    eran_stroke_round(cr, r, 12.0, in->focused ? ERAN_COL_ACCENT : ERAN_COL_BORDER, 1.0,
                      in->focused ? 1.5 : 1.0);

    eran_rect_t inner = {r.x + 12, r.y + 4, r.w - 24, r.h - 8};
    const char *shown = in->len > 0 ? in->buf : (in->placeholder ? in->placeholder : "");
    uint32_t col = in->len > 0 ? 0xffffffU : ERAN_COL_MUTED;
    eran_draw_text(cr, inner, shown, px_size > 0 ? px_size : 16.0, in->len > 0, align, col, 0);
}

const char *eran_find_asset(const char *rel_name, char *out, size_t cap) {
    static const char *const ROOTS[] = {
        "/usr/share/eran/assets",
        "desktop/assets",
        "../desktop/assets",
        "../../desktop/assets"
    };
    for (size_t i = 0; i < sizeof(ROOTS) / sizeof(ROOTS[0]); i++) {
        snprintf(out, cap, "%s/%s", ROOTS[i], rel_name);
        if (access(out, R_OK) == 0) return out;
    }
    return NULL;
}

cairo_surface_t *eran_load_svg(const char *path, int w, int h) {
    if (!path || w <= 0 || h <= 0) return NULL;
    GError *err = NULL;
    RsvgHandle *handle = rsvg_handle_new_from_file(path, &err);
    if (!handle) {
        if (err) g_error_free(err);
        return NULL;
    }
    cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    cairo_t *cr = cairo_create(surf);
    RsvgRectangle vp = {.x = 0.0, .y = 0.0, .width = (double)w, .height = (double)h};
    if (!rsvg_handle_render_document(handle, cr, &vp, &err)) {
        if (err) g_error_free(err);
        cairo_destroy(cr);
        cairo_surface_destroy(surf);
        g_object_unref(handle);
        return NULL;
    }
    cairo_destroy(cr);
    g_object_unref(handle);
    return surf;
}

static cairo_surface_t *load_jpeg(const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    struct jpeg_decompress_struct cinfo;
    struct jpeg_error_mgr jerr;
    cinfo.err = jpeg_std_error(&jerr);
    jpeg_create_decompress(&cinfo);
    jpeg_stdio_src(&cinfo, fp);
    if (jpeg_read_header(&cinfo, TRUE) != JPEG_HEADER_OK) {
        jpeg_destroy_decompress(&cinfo);
        fclose(fp);
        return NULL;
    }
    cinfo.out_color_space = JCS_RGB;
    jpeg_start_decompress(&cinfo);

    int w = (int)cinfo.output_width;
    int h = (int)cinfo.output_height;
    cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    unsigned char *dst = cairo_image_surface_get_data(surf);
    int stride = cairo_image_surface_get_stride(surf);
    unsigned char *row = malloc((size_t)w * 3U);
    if (row) {
        while (cinfo.output_scanline < cinfo.output_height) {
            int y = (int)cinfo.output_scanline;
            jpeg_read_scanlines(&cinfo, &row, 1);
            uint32_t *out = (uint32_t *)(dst + y * stride);
            for (int x = 0; x < w; x++) {
                uint32_t r = row[x * 3];
                uint32_t g = row[x * 3 + 1];
                uint32_t b = row[x * 3 + 2];
                out[x] = (0xffU << 24) | (r << 16) | (g << 8) | b;
            }
        }
        free(row);
    }
    cairo_surface_mark_dirty(surf);
    jpeg_finish_decompress(&cinfo);
    jpeg_destroy_decompress(&cinfo);
    fclose(fp);
    return surf;
}

cairo_surface_t *eran_load_image(const char *path, int *orig_w, int *orig_h) {
    if (!path) return NULL;
    const char *ext = strrchr(path, '.');
    cairo_surface_t *s = NULL;
    if (ext && strcasecmp(ext, ".svg") == 0) {
        GError *err = NULL;
        RsvgHandle *h = rsvg_handle_new_from_file(path, &err);
        if (h) {
            gdouble sw = 512.0, sh = 512.0;
            if (!rsvg_handle_get_intrinsic_size_in_pixels(h, &sw, &sh) || sw < 1.0 || sh < 1.0) {
                sw = 512.0;
                sh = 512.0;
            }
            int iw = (int)sw, ih = (int)sh;
            s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, iw, ih);
            cairo_t *cr = cairo_create(s);
            RsvgRectangle vp = {0.0, 0.0, (double)iw, (double)ih};
            rsvg_handle_render_document(h, cr, &vp, NULL);
            cairo_destroy(cr);
            g_object_unref(h);
        } else if (err) {
            g_error_free(err);
        }
    } else if (ext && (strcasecmp(ext, ".jpg") == 0 || strcasecmp(ext, ".jpeg") == 0)) {
        s = load_jpeg(path);
    } else {
        s = cairo_image_surface_create_from_png(path);
        if (cairo_surface_status(s) != CAIRO_STATUS_SUCCESS) {
            cairo_surface_destroy(s);
            s = NULL;
        }
    }
    if (s && orig_w) *orig_w = cairo_image_surface_get_width(s);
    if (s && orig_h) *orig_h = cairo_image_surface_get_height(s);
    return s;
}
