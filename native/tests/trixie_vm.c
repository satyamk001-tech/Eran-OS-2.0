#define _POSIX_C_SOURCE 200809L
#include "eran_vm.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

/* Diskless test of the Debian live session. Match the EDE panel rule,
 * then use the default bottom dock to open the native calculator. */
#if defined(TRIXIE_COMBINED) && defined(TRIXIE_UEFI)
#define VM_DIR "build/trixie/di/uefi/"
#elif defined(TRIXIE_COMBINED)
#define VM_DIR "build/trixie/di/live/"
#elif defined(TRIXIE_UEFI)
#define VM_DIR "build/trixie/uefi/"
#else
#define VM_DIR "build/trixie/"
#endif

int main(void) {
#ifdef TRIXIE_COMBINED
    const char *iso = "dist/Eran-OS-2.0-Afterglow-trixie-installer-amd64.iso";
#else
    const char *iso = "dist/Eran-OS-2.0-Afterglow-trixie-live-amd64.iso";
#endif
    const char *args[] = {
        "qemu-system-x86_64", "-accel", "tcg", "-cpu", "Nehalem",
        "-m", "1536", "-smp", "2", "-display", "none", "-nic", "none",
        "-vga", "std", "-boot", "d", "-cdrom", iso,
        "-usb", "-device", "usb-tablet", "-serial", "file:" VM_DIR "guest.log",
#ifdef TRIXIE_UEFI
        "-drive", "if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd",
        "-drive", "if=pflash,format=raw,file=" VM_DIR "vars.fd",
#endif
        "-qmp", "stdio", NULL
    };
    eran_vm_t vm;
    if (access(iso, R_OK) || eran_vm_spawn(&vm, args, NULL, 1)) return 1;
    int clicked = 0, ok = 0;
    for (int i = 0; i < 100; i++) {
        int w, h;
        uint8_t *rgb = NULL;
        eran_sleep_ms(4000);
        const char *png = clicked ? VM_DIR "calc.png" : VM_DIR "desktop.png";
        if (eran_vm_screendump_rgb(&vm, png, &w, &h, &rgb)) break;
        if (!clicked && w >= 760 && h >= 540 &&
            eran_rgb_count(rgb + 37 * w * 3, w, 1, 43, 48, 76) > (size_t)w / 2) {
            printf("EDE panel detected at %dx%d\n", w, h);
            fflush(stdout);
            eran_sleep_ms(2000);
            int x = (w / 2 + 58) * 1023 / (w - 1);
            int y = (h - 48) * 767 / (h - 1);
            clicked = !eran_vm_click(&vm, x, y);
        } else if (clicked && eran_rgb_count(rgb, w, h, 38, 44, 71) > 20000 &&
                   eran_rgb_count(rgb, w, h, 218, 84, 42) > 500) {
            ok = 1;
        }
        free(rgb);
        if (ok) break;
    }
    eran_vm_close(&vm);
    puts(ok ? "PASS Debian live panel and calculator" : "FAIL Debian live UI");
    return !ok;
}
