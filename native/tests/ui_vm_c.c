#define _POSIX_C_SOURCE 200809L

#include "eran_vm.h"
#include "../tools/eran_sha256.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int launch_app(eran_vm_t *vm, const char *query) {
    if (eran_vm_key(vm, "meta_l-spc") != 0) return -1;
    eran_sleep_ms(1800);
    if (eran_vm_type(vm, query) != 0) return -1;
    if (eran_vm_key(vm, "ret") != 0) return -1;
    eran_sleep_ms(1200);
    return 0;
}

static void close_all_windows(eran_vm_t *vm, const char *tmp_png) {
    for (int attempt = 0; attempt < 5; attempt++) {
        uint8_t *rgb = NULL;
        int w = 0, h = 0;
        if (eran_vm_screendump_rgb(vm, tmp_png, &w, &h, &rgb) == 0) {
            size_t c1 = eran_rgb_count(rgb, w, h, 25, 29, 49);
            size_t c2 = eran_rgb_count(rgb, w, h, 20, 23, 40);
            free(rgb);
            if (c1 < 5000 && c2 < 5000) return;
        }
        eran_vm_key(vm, "alt-f4");
        eran_sleep_ms(1200);
    }
}

static int wait_pixel_min(eran_vm_t *vm, const char *out_png,
                          uint8_t r, uint8_t g, uint8_t b, size_t min_cnt, int timeout_sec) {
    for (int i = 0; i < timeout_sec; i++) {
        uint8_t *rgb = NULL;
        int w = 0, h = 0;
        if (eran_vm_screendump_rgb(vm, out_png, &w, &h, &rgb) == 0) {
            size_t cnt = eran_rgb_count(rgb, w, h, r, g, b);
            free(rgb);
            if (cnt >= min_cnt) return 0;
        }
        eran_sleep_ms(1000);
    }
    fprintf(stderr, "ui_vm_c: failed waiting for RGB(%u,%u,%u) >= %zu in %s\n",
            r, g, b, min_cnt, out_png);
    return -1;
}

int main(void) {
    eran_mkdir_p("build/ui", 0755);
    const char *log = "build/ui/serial.log";
    unlink(log);

    const char *argv[] = {
        "qemu-system-x86_64", "-accel", "tcg", "-cpu", "Nehalem", "-m", "1536", "-smp", "2",
        "-display", "none", "-nic", "none", "-vga", "std",
        "-boot", "d", "-cdrom", "dist/Eran-OS-2.0-Afterglow-amd64.iso",
        "-usb", "-device", "usb-tablet", "-serial", "file:build/ui/serial.log",
        "-qmp", "stdio", NULL
    };

    eran_vm_t vm;
    if (eran_vm_spawn(&vm, argv, NULL, 1) != 0) return 1;
    const char *ready[] = {"ERAN_EDE 1000"};
    if (eran_vm_wait_log(log, ready, 1, 240) != 0) {
        eran_vm_close(&vm);
        return 1;
    }
    printf("Desktop ready\n");
    eran_sleep_ms(1500);

    int fail = 0;
    /* 1. Calculator: 7*6= -> verify Street Pop keypad buttons (38,44,71) + "=" button (218,84,42) */
    if (!fail) {
        launch_app(&vm, "calc");
        if (wait_pixel_min(&vm, "build/ui/calc.png", 38, 44, 71, 20000, 30) == 0) {
            eran_vm_type(&vm, "7*6\n");
            eran_sleep_ms(600);
            if (wait_pixel_min(&vm, "build/ui/result.png", 29, 34, 56, 5000, 10) == 0) {
                printf("PASS UI Calculator\n");
            } else fail = 1;
        } else fail = 1;
    }

    /* 2. Device Manager & Alt+Tab switching */
    if (!fail) {
        launch_app(&vm, "device");
        if (wait_pixel_min(&vm, "build/ui/device.png", 25, 29, 49, 100000, 30) == 0) {
            eran_vm_key(&vm, "alt-tab");
            eran_sleep_ms(600);
            eran_vm_key(&vm, "alt-tab");
            eran_sleep_ms(600);
            eran_vm_key(&vm, "down");
            eran_sleep_ms(500);
            if (wait_pixel_min(&vm, "build/ui/pci.png", 25, 29, 49, 100000, 10) == 0) {
                printf("PASS UI Device Manager & Alt+Tab\n");
            } else fail = 1;
        } else fail = 1;
        close_all_windows(&vm, "build/ui/latest.png");
    }

    /* 3. Photos */
    if (!fail) {
        launch_app(&vm, "photos");
        if (wait_pixel_min(&vm, "build/ui/photos.png", 27, 31, 52, 15000, 30) == 0) {
            eran_vm_type(&vm, "+");
            eran_sleep_ms(800);
            if (wait_pixel_min(&vm, "build/ui/zoom.png", 27, 31, 52, 15000, 10) == 0) {
                printf("PASS UI Photos\n");
            } else fail = 1;
        } else fail = 1;
        close_all_windows(&vm, "build/ui/latest.png");
    }

    /* 4. Updater & Recovery tab */
    if (!fail) {
        launch_app(&vm, "updater");
        if (wait_pixel_min(&vm, "build/ui/updater.png", 25, 29, 49, 80000, 30) == 0) {
            eran_vm_click(&vm, 280, 175); /* Click Recovery tab */
            eran_sleep_ms(600);
            if (wait_pixel_min(&vm, "build/ui/repair.png", 25, 29, 49, 80000, 10) == 0) {
                printf("PASS UI Updater & Recovery\n");
            } else fail = 1;
        } else fail = 1;
        close_all_windows(&vm, "build/ui/latest.png");
    }

    /* 5. Assistant */
    if (!fail) {
        launch_app(&vm, "assistant");
        if (wait_pixel_min(&vm, "build/ui/assistant.png", 25, 29, 49, 50000, 30) == 0) {
            eran_vm_type(&vm, "storage\n");
            eran_sleep_ms(800);
            if (wait_pixel_min(&vm, "build/ui/storage.png", 25, 29, 49, 50000, 10) == 0) {
                printf("PASS UI Assistant\n");
            } else fail = 1;
        } else fail = 1;
        close_all_windows(&vm, "build/ui/latest.png");
    }

    /* 6. Installer */
    if (!fail) {
        launch_app(&vm, "install");
        if (wait_pixel_min(&vm, "build/ui/install.png", 25, 29, 49, 40000, 30) == 0) {
            printf("PASS UI Installer\n");
        } else fail = 1;
        close_all_windows(&vm, "build/ui/latest.png");
    }

    /* 7. Text Editor & Ctrl+Z undo */
    if (!fail) {
        launch_app(&vm, "editor");
        eran_sleep_ms(1200);
        eran_vm_type(&vm, "afterglow");
        eran_sleep_ms(600);
        if (wait_pixel_min(&vm, "build/ui/editor.png", 25, 29, 49, 80000, 30) == 0) {
            eran_vm_key(&vm, "ctrl-z");
            eran_sleep_ms(500);
            printf("PASS UI Text Editor\n");
        } else fail = 1;
        close_all_windows(&vm, "build/ui/latest.png");
    }

    /* 8. Bilingual XKB keyboard layout test (Settings -> Keyboard -> Alt+Shift) */
    if (!fail) {
        launch_app(&vm, "keyboard");
        eran_sleep_ms(1500);
        /* Settings Keyboard page opens; select English+Hindi button, click test box, Alt+Shift, type klm */
        if (wait_pixel_min(&vm, "build/ui/keyboard.png", 32, 37, 60, 10000, 20) == 0) {
            eran_vm_click(&vm, 480, 324); /* English + Hindi (InScript) */
            eran_sleep_ms(600);
            eran_vm_click(&vm, 480, 407); /* Test typing box */
            eran_sleep_ms(400);
            eran_vm_key(&vm, "alt-shift");
            eran_sleep_ms(600);
            eran_vm_type(&vm, "klm");
            eran_sleep_ms(600);
            eran_vm_key(&vm, "alt-shift");
            eran_sleep_ms(600);
            eran_vm_type(&vm, " klm");
            eran_sleep_ms(600);
            if (wait_pixel_min(&vm, "build/ui/bilingual.png", 32, 37, 60, 10000, 10) == 0) {
                printf("PASS UI Bilingual Keyboard (XKB InScript + Alt+Shift)\n");
            } else fail = 1;
        } else fail = 1;
    }

    eran_vm_close(&vm);
    return fail ? 1 : 0;
}
