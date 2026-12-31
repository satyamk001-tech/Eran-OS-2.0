#define _POSIX_C_SOURCE 200809L

#include "eran_vm.h"
#include "../tools/eran_sha256.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const char *ISO_PATH = "dist/Eran-OS-2.0-Afterglow-amd64.iso";
static const char *OVMF_CODE = "/usr/share/OVMF/OVMF_CODE_4M.fd";
static const char *OVMF_VARS = "/usr/share/OVMF/OVMF_VARS_4M.fd";

static int copy_file_bin(const char *src, const char *dst) {
    FILE *in = fopen(src, "rb");
    if (!in) return -1;
    FILE *out = fopen(dst, "wb");
    if (!out) { fclose(in); return -1; }
    char buf[32768];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) fwrite(buf, 1, n, out);
    fclose(in);
    return fclose(out) == 0 ? 0 : -1;
}

static int populated_manager_rgb(const uint8_t *rgb, int w, int h) {
    if (eran_rgb_count(rgb, w, h, 74, 42, 57) < 500) return 0;
    if (eran_rgb_count(rgb, w, h, 32, 37, 60) < 8000) return 0;
    if (eran_rgb_count(rgb, w, h, 218, 84, 42) < 500) return 0;
    if (!eran_rgb_find_row_run(rgb, w, h, 22, 26, 44, 200, 8)) return 0;
    return eran_rgb_count(rgb, w, h, 245, 246, 255) > 50;
}

static int run_install_test(const char *tmp_dir, const char *disk, const char *vars, const char *nic, int offline) {
    char *mkimg[] = {"qemu-img", "create", "-f", "qcow2", (char *)disk, "1G", NULL};
    if (eran_spawn_wait(mkimg) != 0) return -1;
    if (copy_file_bin(OVMF_VARS, vars) != 0) return -1;

    char drv_disk[600], drv_code[600], drv_vars[600], ser_pfx[512], ser_arg[540];
    snprintf(drv_disk, sizeof(drv_disk), "file=%s,if=virtio,format=qcow2", disk);
    snprintf(drv_code, sizeof(drv_code), "if=pflash,format=raw,readonly=on,file=%s", OVMF_CODE);
    snprintf(drv_vars, sizeof(drv_vars), "if=pflash,format=raw,file=%s", vars);
    snprintf(ser_pfx, sizeof(ser_pfx), "%s/console", tmp_dir);
    snprintf(ser_arg, sizeof(ser_arg), "pipe:%s", ser_pfx);

    const char *argv[] = {
        "qemu-system-x86_64", "-accel", "tcg", "-cpu", "Nehalem", "-m", "1536", "-smp", "2",
        "-vga", "std", "-display", "none", "-no-reboot", "-nic", nic,
        "-boot", "d", "-cdrom", ISO_PATH,
        "-drive", drv_disk, "-drive", drv_code, "-drive", drv_vars,
        "-serial", ser_arg, "-qmp", "stdio", NULL
    };

    eran_vm_t vm;
    if (eran_vm_spawn(&vm, argv, ser_pfx, 1) != 0) return -1;

    int ok = 0;
    const char *log = "build/install-vm.log";
    unlink(log);
    if (eran_vm_read_serial_until(&vm, log, "GNU GRUB", 45) == 0) {
        eran_sleep_ms(500);
        eran_vm_key(&vm, "down");
        eran_vm_key(&vm, "down");
        eran_vm_key(&vm, "ret");
        if (eran_vm_read_serial_until(&vm, log, "Eran recovery console", 60) == 0) {
            eran_sleep_ms(2500);
            if (!offline) {
                /* Split the marker so terminal echo cannot satisfy the check. */
                const char *probe =
                    "ip -o -4 addr show dev eth0 | grep 'inet ' && "
                    "grep '^nameserver ' /etc/resolv.conf && "
                    "nslookup archive.ubuntu.com && echo NET_''RESOLVED\n";
                if (eran_vm_send_serial(&vm, probe) != 0 ||
                    eran_vm_read_serial_until(&vm, log, "NET_RESOLVED", 30) != 0) goto out;
                puts("PASS: guest IPv4, resolver configuration and DNS lookup");
            } else {
                printf("SKIP: networking (--offline)\n");
                fflush(stdout);
            }
            eran_vm_send_serial(&vm, "eran-installer --auto --disk /dev/vda --user satyam --hostname eran-vm\n");
            if (eran_vm_read_serial_until(&vm, log, "ERAN_INSTALL_COMPLETE", 120) == 0) {
                eran_sleep_ms(500);
                eran_vm_send_serial(&vm, "\npoweroff -f\n");
                eran_sleep_ms(3000);
                ok = 1;
            }
        }
    }
out:
    eran_vm_close(&vm);
    if (ok) printf("PASS: Live ISO virtual disk installation succeeded\n");
    return ok ? 0 : -1;
}

static int run_installed_boot_test(const char *disk, const char *vars, const char *nic) {
    if (copy_file_bin(OVMF_VARS, vars) != 0) return -1;
    const char *log = "build/installed-vm.log";
    const char *shot = "build/test-installed-disk.png";
    unlink(log);
    unlink(shot);

    char drv_disk[600], drv_code[600], drv_vars[600], ser_arg[256];
    snprintf(drv_disk, sizeof(drv_disk), "file=%s,if=virtio,format=qcow2", disk);
    snprintf(drv_code, sizeof(drv_code), "if=pflash,format=raw,readonly=on,file=%s", OVMF_CODE);
    snprintf(drv_vars, sizeof(drv_vars), "if=pflash,format=raw,file=%s", vars);
    snprintf(ser_arg, sizeof(ser_arg), "file:%s", log);

    const char *argv[] = {
        "qemu-system-x86_64", "-accel", "tcg", "-cpu", "Nehalem", "-m", "1536", "-smp", "2",
        "-vga", "std", "-display", "none", "-no-reboot", "-nic", nic,
        "-drive", drv_disk, "-drive", drv_code, "-drive", drv_vars,
        "-serial", ser_arg, "-qmp", "stdio", NULL
    };
    eran_vm_t vm;
    if (eran_vm_spawn(&vm, argv, NULL, 1) != 0) return -1;

    int ok = 0;
    const char *needles[] = {"ERAN_INSTALLED", "ERAN_EDE"};
    if (eran_vm_wait_log(log, needles, 2, 260) != 0) goto out;

    eran_sleep_ms(2000);
    eran_vm_key(&vm, "ctrl-alt-t");
    eran_sleep_ms(6000);
    eran_vm_type(&vm, "echo ok>Desktop/persist.txt&&sync\n");
    eran_sleep_ms(1800);
    eran_vm_key(&vm, "alt-f4");
    eran_sleep_ms(1200);

    eran_vm_key(&vm, "meta_l-spc");
    eran_sleep_ms(2200);
    eran_vm_type(&vm, "task\n");

    for (int i = 0; i < 45; i++) {
        uint8_t *rgb = NULL;
        int w = 0, h = 0;
        if (eran_vm_screendump_rgb(&vm, shot, &w, &h, &rgb) == 0) {
            int pop = populated_manager_rgb(rgb, w, h);
            free(rgb);
            if (pop) {
                printf("PASS: Task Manager metrics and process grid rendered\n");
                ok = 1;
                break;
            }
        }
        eran_sleep_ms(1200);
    }
out:
    eran_vm_close(&vm);
    if (ok) printf("PASS: Installed virtual disk UEFI boot reached ERAN_INSTALLED & ERAN_EDE\n");
    return ok ? 0 : -1;
}

static int run_installed_bios_boot_test(const char *disk) {
    const char *log = "build/installed-bios-vm.log";
    unlink(log);
    char drv_disk[600], ser_arg[256];
    snprintf(drv_disk, sizeof(drv_disk), "file=%s,if=virtio,format=qcow2", disk);
    snprintf(ser_arg, sizeof(ser_arg), "file:%s", log);

    const char *argv[] = {
        "qemu-system-x86_64", "-accel", "tcg", "-cpu", "Nehalem", "-m", "1536", "-smp", "2",
        "-vga", "std", "-display", "none", "-no-reboot", "-nic", "none",
        "-drive", drv_disk, "-serial", ser_arg, "-qmp", "stdio", NULL
    };
    eran_vm_t vm;
    if (eran_vm_spawn(&vm, argv, NULL, 1) != 0) return -1;
    const char *needles[] = {"ERAN_INSTALLED", "ERAN_EDE", "ERAN_HOME_FILES persist.txt"};
    int rc = eran_vm_wait_log(log, needles, 3, 260);
    eran_vm_close(&vm);
    if (rc == 0) printf("PASS: Installed virtual disk Legacy BIOS boot + ext4 cross-reboot persistence verified\n");
    return rc;
}

static int run_bios_boot_test(void) {
    const char *log = "build/bios-vm.log";
    unlink(log);
    char ser_arg[256];
    snprintf(ser_arg, sizeof(ser_arg), "file:%s", log);

    const char *argv[] = {
        "qemu-system-x86_64", "-accel", "tcg", "-cpu", "Nehalem", "-m", "1536", "-smp", "2",
        "-vga", "std", "-display", "none", "-no-reboot",
        "-boot", "d", "-cdrom", ISO_PATH,
        "-serial", ser_arg, "-qmp", "stdio", NULL
    };
    eran_vm_t vm;
    if (eran_vm_spawn(&vm, argv, NULL, 1) != 0) return -1;
    const char *needles[] = {"ERAN_INIT", "ERAN_EDE"};
    int rc = eran_vm_wait_log(log, needles, 2, 260);
    eran_vm_close(&vm);
    if (rc == 0) printf("PASS: Live ISO BIOS boot reached ERAN_INIT & ERAN_EDE\n");
    return rc;
}

int main(int argc, char **argv) {
    int offline = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--offline") == 0) offline = 1;
    }
    const char *nic = offline ? "none" : "user,model=virtio-net-pci";
    eran_mkdir_p("build", 0755);

    char tmp_tmpl[256];
    const char *workspace = getenv("ERAN_VM_TMPDIR");
    if (!workspace || !*workspace) workspace = "build";
    if (strchr(workspace, ',') || snprintf(tmp_tmpl, sizeof(tmp_tmpl), "%s/vm_XXXXXX", workspace) >= (int)sizeof(tmp_tmpl)) return 1;
    char *tmp_dir = mkdtemp(tmp_tmpl);
    if (!tmp_dir) return 1;

    char disk[512], vars[512];
    snprintf(disk, sizeof(disk), "%s/disk.qcow2", tmp_dir);
    snprintf(vars, sizeof(vars), "%s/vars.fd", tmp_dir);

    int fail = 0;
    if (run_install_test(tmp_dir, disk, vars, nic, offline) != 0) fail = 1;
    if (!fail && run_installed_boot_test(disk, vars, nic) != 0) fail = 1;
    if (!fail && run_installed_bios_boot_test(disk) != 0) fail = 1;
    if (!fail && run_bios_boot_test() != 0) fail = 1;

    unlink(disk);
    unlink(vars);
    char c1[600], c2[600];
    snprintf(c1, sizeof(c1), "%s/console.in", tmp_dir);
    snprintf(c2, sizeof(c2), "%s/console.out", tmp_dir);
    unlink(c1);
    unlink(c2);
    rmdir(tmp_dir);
    return fail ? 1 : 0;
}
