#define _POSIX_C_SOURCE 200809L
#include "eran_vm.h"
#include <stdio.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Diskless graphical installer probe. A boot screenshot is diagnostic only.
 * Never attach a host drive or automate partition confirmation here. */
int main(void) {
    const char *args[] = {
        "qemu-system-x86_64", "-accel", "tcg", "-cpu", "Nehalem",
        "-m", "1536", "-smp", "2", "-display", "none", "-nic", "none",
        "-vga", "std", "-boot", "d", "-cdrom",
        "dist/Eran-OS-2.0-Afterglow-trixie-installer-amd64.iso",
        "-usb", "-device", "usb-tablet", "-serial", "file:build/trixie/di/guest.log",
        "-qmp", "stdio", NULL
    };
    eran_vm_t vm;
    if (eran_vm_spawn(&vm, args, NULL, 1)) return 1;
    int result = 1;
    for (int step = 1; step <= 600; step++) {
        eran_sleep_ms(2000);
        if (step <= 6 && eran_vm_key(&vm, "i")) break;
        int w, h;
        uint8_t *rgb = NULL;
        if (eran_vm_screendump_rgb(&vm, "build/trixie/di/screen.png", &w, &h, &rgb)) break;
        free(rgb);
        if (step % 10 == 0) {
            printf("Captured %dx%d installer frame %d\n", w, h, step);
            fflush(stdout);
        }
        char line[32];
        struct pollfd input = {.fd = STDIN_FILENO, .events = POLLIN};
        if (poll(&input, 1, 0) != 1 || !(input.revents & POLLIN)) continue;
        if (fgets(line, sizeof(line), stdin)) {
            line[strcspn(line, "\r\n")] = 0;
            if (!strcmp(line, "quit")) { result = 0; break; }
            if (!strcmp(line, "ret") || !strcmp(line, "tab") || !strcmp(line, "down") ||
                !strcmp(line, "up") || !strcmp(line, "esc"))
                if (eran_vm_key(&vm, line)) break;
        }
    }
    eran_vm_close(&vm);
    return result;
}
