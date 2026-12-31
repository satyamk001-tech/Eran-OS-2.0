#define _POSIX_C_SOURCE 200809L

#include "eran_ui.h"
#include "../tools/eran_sha256.h"

#include <stdio.h>

int main(int argc, char **argv) {
    const char *out = argc > 1 ? argv[1] : "out/gallery.png";
    eran_mkdir_p("out", 0755);

    cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1340, 984);
    cairo_t *cr = cairo_create(surf);
    eran_set_rgb(cr, 0x0e1123U, 1.0);
    cairo_paint(cr);

    char p[512];
    if (eran_find_asset("mark.svg", p, sizeof(p))) {
        cairo_surface_t *m = eran_load_svg(p, 49, 49);
        if (m) { cairo_set_source_surface(cr, m, 64, 42); cairo_paint(cr); cairo_surface_destroy(m); }
    }
    eran_draw_text(cr, (eran_rect_t){126, 42, 160, 49}, "Eran OS", 32.0, 1, ERAN_ALIGN_LEFT, 0xffffffU, 0);
    eran_draw_text(cr, (eran_rect_t){60, 108, 500, 85}, "Street Pop", 73.0, 1, ERAN_ALIGN_LEFT, 0xffffffU, 0);
    eran_draw_text(cr, (eran_rect_t){940, 58, 330, 27}, "SYSTEM ICONS     /     2.0", 16.0, 1, ERAN_ALIGN_RIGHT, 0xafb6cfU, 0);

    static const char *const ITEMS[20][2] = {
        {"grid.svg", "Apps"}, {"files.svg", "Files"}, {"web.svg", "Browser"}, {"photos.svg", "Photos"},
        {"calendar.svg", "Calendar"}, {"terminal.svg", "Terminal"}, {"editor.svg", "Editor"}, {"music.svg", "Music"},
        {"settings.svg", "Settings"}, {"eran.svg", "Eran"}, {"focus.svg", "Focus"}, {"notes.svg", "Notes"},
        {"store.svg", "Software"}, {"calc.svg", "Calculator"}, {"archive.svg", "Archive"}, {"pdf.svg", "PDF"},
        {"monitor.svg", "Monitor"}, {"radio.svg", "Wireless"}, {"audio.svg", "Sound"}, {"generic.svg", "Other"}
    };
    for (int i = 0; i < 20; i++) {
        int x = 66 + 122 * (i % 10), y = 235 + 171 * (i / 10);
        if (eran_find_asset(ITEMS[i][0], p, sizeof(p))) {
            cairo_surface_t *ic = eran_load_svg(p, 86, 86);
            if (ic) { cairo_set_source_surface(cr, ic, x + 12, y); cairo_paint(cr); cairo_surface_destroy(ic); }
        }
        if (i == 4) {
            eran_draw_text(cr, (eran_rect_t){x + 12, y + 12, 86, 86}, "30", 33.0, 1, ERAN_ALIGN_CENTER, 0x090915U, 0);
        }
        eran_draw_text(cr, (eran_rect_t){x, y + 96, 110, 30}, ITEMS[i][1], 16.0, 0, ERAN_ALIGN_CENTER, 0xe5e9ffU, 0);
    }

    eran_draw_text(cr, (eran_rect_t){66, 581, 550, 55}, "Desktop controls", 26.0, 1, ERAN_ALIGN_LEFT, 0xffffffU, 0);
    static const char *const UI_ICONS[14][2] = {
        {"ui-apps.svg", "Apps"}, {"ui-wifi.svg", "Network"}, {"ui-sound.svg", "Volume"},
        {"ui-control.svg", "Controls"}, {"ui-power.svg", "Power"}, {"ui-desktop.svg", "Desktop"},
        {"ui-dock.svg", "Dock"}, {"ui-info.svg", "About"}, {"ui-close.svg", "Close"},
        {"ui-lock.svg", "Lock"}, {"ui-search.svg", "Search"}, {"ui-target.svg", "Focus"},
        {"ui-pen.svg", "Notes"}, {"ui-swap.svg", "Switch"}
    };
    for (int i = 0; i < 14; i++) {
        int x = 60 + 174 * (i % 7), y = 669 + (i / 7) * 131;
        if (eran_find_asset(UI_ICONS[i][0], p, sizeof(p))) {
            cairo_surface_t *ic = eran_load_svg(p, 34, 34);
            if (ic) { cairo_set_source_surface(cr, ic, x + 54, y); cairo_paint(cr); cairo_surface_destroy(ic); }
        }
        eran_draw_text(cr, (eran_rect_t){x, y + 48, 142, 30}, UI_ICONS[i][1], 16.0, 0, ERAN_ALIGN_CENTER, 0xe5e9ffU, 0);
    }

    int rc = cairo_surface_write_to_png(surf, out) == CAIRO_STATUS_SUCCESS ? 0 : 1;
    cairo_destroy(cr);
    cairo_surface_destroy(surf);
    return rc;
}
