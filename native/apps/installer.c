#define _POSIX_C_SOURCE 200809L

#include "eran_ui.h"
#include "eran_util.h"
#include "../tools/eran_sha256.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

typedef struct {
    char dev[64];
    unsigned long long size_bytes;
    char model[128];
} disk_entry_t;

typedef struct {
    disk_entry_t disks[16];
    int disk_count;
    int selected_disk;
    eran_input_t user_in;
    eran_input_t host_in;
    int confirm_armed;

    pthread_mutex_t lock;
    int installing;
    int needs_redraw;
    char *log_buf;
    size_t log_len;
    size_t log_cap;
    int scroll_y;
    int total_h;
    char status[256];
} installer_state_t;

enum {
    ID_REFRESH = 1,
    ID_DISK_CYCLE = 2,
    ID_USER = 3,
    ID_HOST = 4,
    ID_INSTALL = 5
};

static int valid_whole_disk_name(const char *name) {
    if (!name) return 0;
    if ((name[0] == 's' || name[0] == 'v') && name[1] == 'd' && isalpha((unsigned char)name[2])) {
        for (size_t i = 2; name[i]; i++) {
            if (!islower((unsigned char)name[i])) return 0;
        }
        return 1;
    }
    if (strncmp(name, "nvme", 4) == 0) {
        size_t i = 4;
        if (!isdigit((unsigned char)name[i])) return 0;
        while (isdigit((unsigned char)name[i])) i++;
        if (name[i++] != 'n' || !isdigit((unsigned char)name[i])) return 0;
        while (isdigit((unsigned char)name[i])) i++;
        return name[i] == '\0';
    }
    if (strncmp(name, "mmcblk", 6) == 0) {
        size_t i = 6;
        if (!isdigit((unsigned char)name[i])) return 0;
        while (isdigit((unsigned char)name[i])) i++;
        return name[i] == '\0';
    }
    return 0;
}

static int valid_username(const char *u) {
    if (!u || strcmp(u, "root") == 0 || strcmp(u, "tty") == 0) return 0;
    size_t n = strlen(u);
    if (n == 0 || n > 31) return 0;
    if (!(islower((unsigned char)u[0]) || u[0] == '_')) return 0;
    for (size_t i = 1; i < n; i++) {
        if (!(islower((unsigned char)u[i]) || isdigit((unsigned char)u[i]) || u[i] == '_' || u[i] == '-')) return 0;
    }
    return 1;
}

static int valid_hostname(const char *h) {
    if (!h) return 0;
    size_t n = strlen(h);
    if (n == 0 || n > 63) return 0;
    for (size_t i = 0; i < n; i++) {
        if (!(isalnum((unsigned char)h[i]) || h[i] == '-')) return 0;
    }
    return 1;
}

static int dir_has_entries(const char *path) {
    DIR *dp = opendir(path);
    if (!dp) return 0;
    struct dirent *de;
    int found = 0;
    while ((de = readdir(dp)) != NULL) {
        if (strcmp(de->d_name, ".") != 0 && strcmp(de->d_name, "..") != 0) {
            found = 1;
            break;
        }
    }
    closedir(dp);
    return found;
}

int eran_validate_target(const char *disk, const char *sys_block, const char *proc_dir,
                         char *err, size_t err_cap) {
    if (!disk || strncmp(disk, "/dev/", 5) != 0 || !valid_whole_disk_name(disk + 5)) {
        snprintf(err, err_cap, "Select a whole disk from the installer list.");
        return -1;
    }
    const char *name = disk + 5;
    char dev_dir[PATH_MAX], path[PATH_MAX + 64], buf[128];
    snprintf(dev_dir, sizeof(dev_dir), "%s/%s", sys_block, name);

    snprintf(path, sizeof(path), "%s/ro", dev_dir);
    if (eran_read_trimmed(path, buf, sizeof(buf)) <= 0 || strcmp(buf, "0") != 0) {
        snprintf(err, err_cap, "The selected disk is read only.");
        return -1;
    }

    snprintf(path, sizeof(path), "%s/size", dev_dir);
    if (eran_read_trimmed(path, buf, sizeof(buf)) <= 0 ||
        strtoull(buf, NULL, 10) < (1ULL << 21)) {
        snprintf(err, err_cap, "A disk of at least 1 GiB is required.");
        return -1;
    }

    /* Collect device major:minor ids for whole disk + partitions */
    char ids[64][32];
    char member_names[64][64];
    int nid = 0;

    snprintf(path, sizeof(path), "%s/dev", dev_dir);
    if (eran_read_trimmed(path, ids[nid], sizeof(ids[0])) > 0) {
        snprintf(member_names[nid], sizeof(member_names[0]), "%s", name);
        snprintf(path, sizeof(path), "%s/holders", dev_dir);
        if (dir_has_entries(path)) {
            snprintf(err, err_cap, "Target is in use. Choose an unused disk.");
            return -1;
        }
        nid++;
    }

    DIR *dp = opendir(dev_dir);
    if (dp) {
        struct dirent *de;
        while ((de = readdir(dp)) != NULL && nid < 64) {
            if (de->d_name[0] == '.') continue;
            char part_flag[PATH_MAX + 320];
            snprintf(part_flag, sizeof(part_flag), "%s/%s/partition", dev_dir, de->d_name);
            if (access(part_flag, F_OK) != 0) continue;
            snprintf(part_flag, sizeof(part_flag), "%s/%s/holders", dev_dir, de->d_name);
            if (dir_has_entries(part_flag)) {
                closedir(dp);
                snprintf(err, err_cap, "Target is in use. Choose an unused disk.");
                return -1;
            }
            snprintf(part_flag, sizeof(part_flag), "%s/%s/dev", dev_dir, de->d_name);
            if (eran_read_trimmed(part_flag, ids[nid], sizeof(ids[0])) > 0) {
                snprintf(member_names[nid], sizeof(member_names[0]), "%.63s", de->d_name);
                nid++;
            }
        }
        closedir(dp);
    }

    char mpath[PATH_MAX], line[4096];
    snprintf(mpath, sizeof(mpath), "%s/self/mountinfo", proc_dir);
    FILE *mfp = fopen(mpath, "r");
    if (mfp) {
        while (fgets(line, sizeof(line), mfp)) {
            char a[64], b[64], mm[64];
            if (sscanf(line, "%63s %63s %63s", a, b, mm) == 3) {
                for (int i = 0; i < nid; i++) {
                    if (strcmp(mm, ids[i]) == 0) {
                        fclose(mfp);
                        snprintf(err, err_cap, "Target is in use. Choose an unused disk.");
                        return -1;
                    }
                }
            }
        }
        fclose(mfp);
    }

    snprintf(mpath, sizeof(mpath), "%s/swaps", proc_dir);
    FILE *sfp = fopen(mpath, "r");
    if (sfp) {
        int row = 0;
        while (fgets(line, sizeof(line), sfp)) {
            if (row++ == 0) continue;
            char sw_dev[256];
            if (sscanf(line, "%255s", sw_dev) == 1) {
                for (int i = 0; i < nid; i++) {
                    char cand[96];
                    snprintf(cand, sizeof(cand), "/dev/%.63s", member_names[i]);
                    if (strcmp(sw_dev, cand) == 0) {
                        fclose(sfp);
                        snprintf(err, err_cap, "Target is in use. Choose an unused disk.");
                        return -1;
                    }
                }
            }
        }
        fclose(sfp);
    }
    return 0;
}

static void part_path(const char *disk, int num, char *out, size_t cap) {
    size_t n = strlen(disk);
    int is_num = n > 0 && isdigit((unsigned char)disk[n - 1]);
    snprintf(out, cap, is_num ? "%sp%d" : "%s%d", disk, num);
}

static void log_append(installer_state_t *st, const char *msg) {
    if (!st) {
        printf("%s\n", msg);
        fflush(stdout);
        return;
    }
    pthread_mutex_lock(&st->lock);
    size_t add = strlen(msg);
    if (st->log_len + add + 3 > st->log_cap) {
        size_t ncap = st->log_cap ? st->log_cap * 2 : 16384;
        while (ncap < st->log_len + add + 3) ncap *= 2;
        char *p = realloc(st->log_buf, ncap);
        if (p) {
            st->log_buf = p;
            st->log_cap = ncap;
        }
    }
    if (st->log_buf) {
        memcpy(st->log_buf + st->log_len, msg, add);
        st->log_len += add;
        st->log_buf[st->log_len++] = '\n';
        st->log_buf[st->log_len] = '\0';
        st->needs_redraw = 1;
    }
    pthread_mutex_unlock(&st->lock);
}

static int run_step_log(char *const argv[], const char *input_str, installer_state_t *st) {
    char cmd_line[512] = "+ ";
    for (int i = 0; argv[i]; i++) {
        strncat(cmd_line, argv[i], sizeof(cmd_line) - strlen(cmd_line) - 2);
        if (argv[i + 1]) strncat(cmd_line, " ", sizeof(cmd_line) - strlen(cmd_line) - 2);
    }
    log_append(st, cmd_line);

    int in_p[2] = {-1, -1}, out_p[2] = {-1, -1};
    if (pipe(out_p) != 0) return -1;
    if (input_str && pipe(in_p) != 0) {
        close(out_p[0]);
        close(out_p[1]);
        return -1;
    }

    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        if (input_str) {
            close(in_p[1]);
            dup2(in_p[0], STDIN_FILENO);
            close(in_p[0]);
        }
        close(out_p[0]);
        dup2(out_p[1], STDOUT_FILENO);
        dup2(out_p[1], STDERR_FILENO);
        close(out_p[1]);
        execvp(argv[0], argv);
        _exit(127);
    }

    close(out_p[1]);
    if (input_str) {
        close(in_p[0]);
        size_t wlen = strlen(input_str);
        ssize_t written = write(in_p[1], input_str, wlen);
        (void)written;
        close(in_p[1]);
    }

    char out[16384];
    size_t pos = 0;
    while (pos + 1 < sizeof(out)) {
        ssize_t r = read(out_p[0], out + pos, sizeof(out) - 1 - pos);
        if (r < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (r == 0) break;
        pos += (size_t)r;
    }
    close(out_p[0]);
    while (pos > 0 && (out[pos - 1] == '\n' || out[pos - 1] == '\r')) pos--;
    out[pos] = '\0';
    if (out[0]) log_append(st, out);

    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    return (WIFEXITED(status) && WEXITSTATUS(status) == 0) ? 0 : -1;
}

static int copy_file_mode(const char *src, const char *dst, mode_t mode) {
    FILE *in = fopen(src, "rb");
    if (!in) return -1;
    FILE *out = fopen(dst, "wb");
    if (!out) {
        fclose(in);
        return -1;
    }
    char buf[32768];
    size_t n;
    int err = 0;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) {
            err = 1;
            break;
        }
    }
    if (ferror(in)) err = 1;
    fclose(in);
    if (fclose(out) != 0) err = 1;
    if (!err && mode) chmod(dst, mode);
    return err ? -1 : 0;
}

static int write_text_file(const char *path, const char *txt) {
    FILE *fp = fopen(path, "w");
    if (!fp) return -1;
    fputs(txt, fp);
    return fclose(fp) == 0 ? 0 : -1;
}

static int install_to_disk(const char *disk, const char *username, const char *hostname,
                           installer_state_t *st, char *err_out, size_t err_cap) {
    if (geteuid() != 0) {
        snprintf(err_out, err_cap, "Installer must run as root to partition and format disks.");
        return -1;
    }
    if (access(disk, F_OK) != 0) {
        snprintf(err_out, err_cap, "Target disk not found: %s", disk);
        return -1;
    }
    if (eran_validate_target(disk, "/sys/block", "/proc", err_out, err_cap) != 0) return -1;
    if (!valid_username(username)) {
        snprintf(err_out, err_cap, "Invalid username: %.64s", username);
        return -1;
    }
    if (!valid_hostname(hostname)) {
        snprintf(err_out, err_cap, "Invalid hostname: %.64s", hostname);
        return -1;
    }

    static const char *const REQ_ASSETS[] = {
        "/usr/share/eran/boot/bootx64.efi",
        "/usr/share/eran/boot/vmlinuz",
        "/usr/share/eran/boot/initrd.zst",
        "/usr/share/eran/boot/init-installed"
    };
    for (size_t i = 0; i < 4; i++) {
        if (access(REQ_ASSETS[i], R_OK) != 0) {
            snprintf(err_out, err_cap, "Missing installer boot asset: %s", REQ_ASSETS[i]);
            return -1;
        }
    }

    char p_efi[96], p_root[96];
    part_path(disk, 2, p_efi, sizeof(p_efi));
    part_path(disk, 3, p_root, sizeof(p_root));
    const char *target = "/mnt/eran_target";

    log_append(st, "Partitioning target disk (GPT: 1 MiB BIOS boot + 64 MiB EFI + ext4 root)...");
    char *sfdisk_a[] = {"/usr/sbin/sfdisk", "--wipe", "always", "--wipe-partitions", "always", (char *)disk, NULL};
    if (run_step_log(sfdisk_a, "label: gpt\nsize=1M, type=21686148-6449-6E6F-744E-656564454649\nsize=64M, type=U\ntype=L\n", st) != 0) {
        snprintf(err_out, err_cap, "sfdisk failed");
        return -1;
    }
    char *pp_a[] = {"partprobe", (char *)disk, NULL};
    eran_spawn_wait(pp_a);
    for (int i = 0; i < 20; i++) {
        if (access(p_efi, F_OK) == 0 && access(p_root, F_OK) == 0) break;
        struct timespec ts = {.tv_sec = 0, .tv_nsec = 250000000L};
        nanosleep(&ts, NULL);
    }
    if (access(p_efi, F_OK) != 0 || access(p_root, F_OK) != 0) {
        snprintf(err_out, err_cap, "Partition nodes did not appear");
        return -1;
    }

    char *mkfat_a[] = {"mkdosfs", "-F", "32", "-n", "ERAN_EFI", p_efi, NULL};
    char *mkext_a[] = {"/usr/sbin/mke2fs", "-t", "ext4", "-F", "-L", "ERAN_ROOT", p_root, NULL};
    if (run_step_log(mkfat_a, NULL, st) != 0 || run_step_log(mkext_a, NULL, st) != 0) {
        snprintf(err_out, err_cap, "Formatting failed");
        return -1;
    }

    eran_mkdir_p(target, 0755);
    char *mnt_root[] = {"mount", "-t", "ext4", p_root, (char *)target, NULL};
    if (run_step_log(mnt_root, NULL, st) != 0) {
        snprintf(err_out, err_cap, "Mount root failed");
        return -1;
    }

    int fail = 0;
    char *modp[] = {"modprobe", "nls_iso8859-1", NULL};
    eran_spawn_wait(modp);
    eran_mkdir_p("/mnt/eran_target/boot/efi", 0755);
    char *mnt_efi[] = {"mount", "-t", "vfat", p_efi, "/mnt/eran_target/boot/efi", NULL};
    if (run_step_log(mnt_efi, NULL, st) != 0) {
        snprintf(err_out, err_cap, "Mount EFI failed");
        fail = 1;
    }

    if (!fail) {
        log_append(st, "Copying Eran OS 2.0 system files to root partition...");
        static const char *const DIRS[] = {"proc", "sys", "dev", "run", "tmp", "mnt", "boot", "var/log", "var/run"};
        for (size_t i = 0; i < 9; i++) {
            char d[256];
            snprintf(d, sizeof(d), "%s/%s", target, DIRS[i]);
            eran_mkdir_p(d, 0755);
        }
        chmod("/mnt/eran_target/tmp", 01777);

        static const char *const TOPS[] = {"/bin", "/sbin", "/usr", "/lib", "/lib64", "/etc", "/root", "/home"};
        for (size_t i = 0; i < 8; i++) {
            if (access(TOPS[i], F_OK) == 0) {
                char *cp_a[] = {"cp", "-a", (char *)TOPS[i], "/mnt/eran_target/", NULL};
                if (run_step_log(cp_a, NULL, st) != 0) {
                    snprintf(err_out, err_cap, "System copy failed");
                    fail = 1;
                    break;
                }
            }
        }
    }

    if (!fail) {
        unlink("/mnt/eran_target/usr/bin/eran-install-run");
        unlink("/mnt/eran_target/usr/share/applications/Install Eran OS.desktop");

        char txt[512];
        snprintf(txt, sizeof(txt), "%s\n", hostname);
        write_text_file("/mnt/eran_target/etc/hostname", txt);
        snprintf(txt, sizeof(txt), "127.0.0.1 localhost %s\n::1 localhost %s\n", hostname, hostname);
        write_text_file("/mnt/eran_target/etc/hosts", txt);
        write_text_file("/mnt/eran_target/etc/os-release",
                        "PRETTY_NAME=\"Eran OS 2.0 (Afterglow)\"\nNAME=\"Eran OS\"\nVERSION=\"2.0\"\n");
        write_text_file("/mnt/eran_target/etc/fstab",
                        "LABEL=ERAN_ROOT  /          ext4  defaults,rw  0  1\n"
                        "LABEL=ERAN_EFI   /boot/efi  vfat  defaults     0  2\n");

        if (strcmp(username, "eran") != 0) {
            char *pw = NULL, *gr = NULL;
            if (eran_read_file_alloc("/mnt/eran_target/etc/passwd", &pw, NULL) == 0 && pw) {
                FILE *pfp = fopen("/mnt/eran_target/etc/passwd", "w");
                if (pfp) {
                    char *p = pw;
                    while (*p) {
                        char *nl = strchr(p, '\n');
                        if (nl) *nl = '\0';
                        if (*p && strncmp(p, "eran:", 5) != 0) fprintf(pfp, "%s\n", p);
                        p = nl ? nl + 1 : "";
                    }
                    fprintf(pfp, "%s:x:1000:1000:%s:/home/%s:/bin/sh\n", username, username, username);
                    fclose(pfp);
                }
                free(pw);
            }
            if (eran_read_file_alloc("/mnt/eran_target/etc/group", &gr, NULL) == 0 && gr) {
                FILE *gfp = fopen("/mnt/eran_target/etc/group", "w");
                if (gfp) {
                    char *p = gr;
                    while (*p) {
                        char *nl = strchr(p, '\n');
                        if (nl) *nl = '\0';
                        if (*p && strncmp(p, "eran:", 5) != 0) fprintf(gfp, "%s\n", p);
                        p = nl ? nl + 1 : "";
                    }
                    fprintf(gfp, "%s:x:1000:\n", username);
                    fclose(gfp);
                }
                free(gr);
            }
            char hdest[128];
            snprintf(hdest, sizeof(hdest), "/mnt/eran_target/home/%s", username);
            if (access("/mnt/eran_target/home/eran", F_OK) == 0) rename("/mnt/eran_target/home/eran", hdest);
            char *ch_a[] = {"chown", "-R", "1000:1000", hdest, NULL};
            eran_spawn_wait(ch_a);
        }

        unlink("/mnt/eran_target/sbin/init");
        copy_file_mode("/usr/share/eran/boot/init-installed", "/mnt/eran_target/sbin/init", 0755);

        log_append(st, "Installing Eran Boot Manager (UEFI GRUB) onto EFI System Partition...");
        eran_mkdir_p("/mnt/eran_target/boot/efi/EFI/BOOT", 0755);
        eran_mkdir_p("/mnt/eran_target/boot/efi/boot", 0755);
        copy_file_mode("/usr/share/eran/boot/bootx64.efi", "/mnt/eran_target/boot/efi/EFI/BOOT/BOOTX64.EFI", 0755);
        copy_file_mode("/usr/share/eran/boot/vmlinuz", "/mnt/eran_target/boot/efi/boot/eran", 0644);
        copy_file_mode("/usr/share/eran/boot/initrd.zst", "/mnt/eran_target/boot/efi/boot/initrd.zst", 0644);
        write_text_file("/mnt/eran_target/boot/efi/boot/eran-disk.cfg",
                        "set timeout=3\n"
                        "set default=0\n"
                        "set color_normal=light-gray/black\n"
                        "set color_highlight=black/light-cyan\n"
                        "menuentry \"Eran OS 2.0  /  Afterglow (Installed)\" {\n"
                        "    set gfxpayload=1024x768x32,auto\n"
                        "    linux /boot/eran noapic quiet console=ttyS0,115200 console=tty0 root=LABEL=ERAN_ROOT desktop\n"
                        "    initrd /boot/initrd.zst\n"
                        "}\n"
                        "menuentry \"Eran OS 2.0  /  Recovery Console\" {\n"
                        "    linux /boot/eran noapic quiet console=ttyS0,115200 console=tty0 root=LABEL=ERAN_ROOT\n"
                        "    initrd /boot/initrd.zst\n"
                        "}\n"
                        "menuentry \"Restart\" {\n reboot\n}\n"
                        "menuentry \"Shut down\" {\n halt\n}\n");

        if (access("/usr/sbin/grub-bios-setup", X_OK) == 0 &&
            access("/usr/share/eran/boot/i386-pc/core.img", R_OK) == 0) {
            log_append(st, "Installing Eran Boot Manager (Legacy BIOS MBR/GPT)...");
            eran_mkdir_p("/mnt/eran_target/boot/grub", 0755);
            copy_file_mode("/usr/share/eran/boot/i386-pc/boot.img", "/mnt/eran_target/boot/grub/boot.img", 0644);
            copy_file_mode("/usr/share/eran/boot/i386-pc/core.img", "/mnt/eran_target/boot/grub/core.img", 0644);
            char devmap[128];
            snprintf(devmap, sizeof(devmap), "(hd0)\t%s\n", disk);
            write_text_file("/mnt/eran_target/boot/grub/device.map", devmap);
            char *gb_a[] = {
                "/usr/sbin/grub-bios-setup", "-d", "/mnt/eran_target/boot/grub",
                "-m", "/mnt/eran_target/boot/grub/device.map", "-b", "boot.img", "-c", "core.img",
                (char *)disk, NULL
            };
            if (run_step_log(gb_a, NULL, st) != 0) {
                snprintf(err_out, err_cap, "grub-bios-setup failed");
                fail = 1;
            }
        }
        if (!fail) {
            char *sync_a[] = {"sync", NULL};
            run_step_log(sync_a, NULL, st);
        }
    }

    char *u_efi[] = {"umount", "/mnt/eran_target/boot/efi", NULL};
    char *u_root[] = {"umount", "/mnt/eran_target", NULL};
    eran_spawn_wait(u_efi);
    eran_spawn_wait(u_root);
    if (!fail) log_append(st, "ERAN_INSTALL_COMPLETE");
    return fail ? -1 : 0;
}

static void reload_disks(installer_state_t *st) {
    st->disk_count = 0;
    DIR *dp = opendir("/sys/block");
    if (!dp) return;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL && st->disk_count < 16) {
        if (de->d_name[0] == '.') continue;
        if (strncmp(de->d_name, "loop", 4) == 0 || strncmp(de->d_name, "ram", 3) == 0 ||
            strncmp(de->d_name, "sr", 2) == 0 || strncmp(de->d_name, "fd", 2) == 0 ||
            strncmp(de->d_name, "dm-", 3) == 0 || strncmp(de->d_name, "md", 2) == 0) continue;

        char p[512], buf[128];
        snprintf(p, sizeof(p), "/sys/block/%s/size", de->d_name);
        if (eran_read_trimmed(p, buf, sizeof(buf)) <= 0) continue;
        unsigned long long sec = strtoull(buf, NULL, 10);
        if (sec == 0) continue;

        disk_entry_t *d = &st->disks[st->disk_count];
        snprintf(d->dev, sizeof(d->dev), "/dev/%.58s", de->d_name);
        d->size_bytes = sec * 512ULL;
        snprintf(d->model, sizeof(d->model), "Virtual/Disk Drive");
        snprintf(p, sizeof(p), "/sys/block/%s/device/model", de->d_name);
        if (eran_read_trimmed(p, buf, sizeof(buf)) > 0) snprintf(d->model, sizeof(d->model), "%s", buf);
        st->disk_count++;
    }
    closedir(dp);
    if (st->selected_disk >= st->disk_count) st->selected_disk = 0;
}

static void *install_worker(void *arg) {
    installer_state_t *st = (installer_state_t *)arg;
    char err[256] = {0};
    const char *disk = st->disks[st->selected_disk].dev;
    const char *user = st->user_in.buf[0] ? st->user_in.buf : "eran";
    const char *host = st->host_in.buf[0] ? st->host_in.buf : "eran";
    int rc = install_to_disk(disk, user, host, st, err, sizeof(err));
    pthread_mutex_lock(&st->lock);
    st->installing = 0;
    st->needs_redraw = 1;
    snprintf(st->status, sizeof(st->status), "%s",
             rc == 0 ? "Installation completed successfully." : (err[0] ? err : "Installation failed."));
    pthread_mutex_unlock(&st->lock);
    return NULL;
}

static void installer_draw(eran_win_t *win, cairo_t *cr, int w, int h, void *user) {
    installer_state_t *st = (installer_state_t *)user;
    int pad = 18;
    eran_draw_text(cr, (eran_rect_t){pad, pad, w - pad * 2, 26},
                   "Install Eran OS 2.0 · Afterglow", 20.0, 1, ERAN_ALIGN_LEFT, ERAN_COL_FG, 0);
    eran_draw_text(cr, (eran_rect_t){pad, pad + 28, w - pad * 2, 18},
                   "Partition target disk (BIOS + UEFI GPT + ext4), copy OS image, and install Eran Boot.",
                   12.0, 0, ERAN_ALIGN_LEFT, ERAN_COL_MUTED, 0);

    eran_rect_t card = {pad, pad + 58, w - pad * 2, 108};
    eran_fill_round(cr, card, 12.0, 0x1c2036U, 1.0);
    eran_stroke_round(cr, card, 12.0, ERAN_COL_BORDER, 1.0, 1.0);

    eran_draw_text(cr, (eran_rect_t){card.x + 14, card.y + 14, 92, 34},
                   "Target Disk:", 13.0, 1, ERAN_ALIGN_LEFT, ERAN_COL_FG, 0);
    char dlbl[256];
    if (st->disk_count > 0) {
        const disk_entry_t *d = &st->disks[st->selected_disk];
        snprintf(dlbl, sizeof(dlbl), "%s — %.2f GiB (%s)", d->dev,
                 (double)d->size_bytes / (1024.0 * 1024.0 * 1024.0), d->model);
    } else {
        snprintf(dlbl, sizeof(dlbl), "No target hard disks detected");
    }
    eran_draw_button(win, cr, (eran_rect_t){card.x + 110, card.y + 14, card.w - 220, 34},
                     dlbl, ERAN_BTN_DEFAULT, ID_DISK_CYCLE, 0, 12.5);
    eran_draw_button(win, cr, (eran_rect_t){card.x + card.w - 102, card.y + 14, 88, 34},
                     "Refresh", ERAN_BTN_DEFAULT, ID_REFRESH, 0, 13.0);

    int row2 = card.y + 60;
    eran_draw_text(cr, (eran_rect_t){card.x + 14, row2, 82, 34}, "Username:", 13.0, 0, ERAN_ALIGN_LEFT, ERAN_COL_FG, 0);
    eran_input_draw(win, cr, (eran_rect_t){card.x + 98, row2, (card.w - 220) / 2, 34}, &st->user_in, ID_USER, 13.0, ERAN_ALIGN_LEFT);
    int hx = card.x + 110 + (card.w - 220) / 2;
    eran_draw_text(cr, (eran_rect_t){hx, row2, 82, 34}, "Hostname:", 13.0, 0, ERAN_ALIGN_LEFT, ERAN_COL_FG, 0);
    eran_input_draw(win, cr, (eran_rect_t){hx + 86, row2, card.x + card.w - 14 - (hx + 86), 34}, &st->host_in, ID_HOST, 13.0, ERAN_ALIGN_LEFT);

    pthread_mutex_lock(&st->lock);
    const char *logs = st->log_buf ? st->log_buf : "";
    char status[256];
    snprintf(status, sizeof(status), "%s", st->status);
    int busy = st->installing;
    eran_rect_t log_r = {pad, card.y + card.h + 12, w - pad * 2, h - (card.y + card.h + 12) - pad - 48};
    st->scroll_y = eran_draw_text_view(win, cr, log_r, logs, 12.0, 1, st->scroll_y, &st->total_h);
    pthread_mutex_unlock(&st->lock);

    int by = h - pad - 38;
    eran_draw_text(cr, (eran_rect_t){pad, by, w - pad * 2 - 205, 38},
                   status, 12.5, 0, ERAN_ALIGN_LEFT, ERAN_COL_WARN, 0);
    const char *btn_lbl = busy ? "Installing…" : (st->confirm_armed ? "Confirm Erase & Install" : "Install Eran OS 2.0");
    eran_draw_button(win, cr, (eran_rect_t){w - pad - 195, by, 195, 38},
                     btn_lbl, st->confirm_armed ? ERAN_BTN_CLEAR : ERAN_BTN_PRIMARY, ID_INSTALL, 0, 13.0);
}

static void installer_click(eran_win_t *win, int id, int x, int y, int button, void *user) {
    (void)x;
    (void)y;
    if (button != 1) return;
    installer_state_t *st = (installer_state_t *)user;
    if (id == ID_USER) { st->user_in.focused = 1; st->host_in.focused = 0; }
    else if (id == ID_HOST) { st->user_in.focused = 0; st->host_in.focused = 1; }
    else if (id == ID_REFRESH) { reload_disks(st); st->confirm_armed = 0; }
    else if (id == ID_DISK_CYCLE && st->disk_count > 1) {
        st->selected_disk = (st->selected_disk + 1) % st->disk_count;
        st->confirm_armed = 0;
    } else if (id == ID_INSTALL) {
        pthread_mutex_lock(&st->lock);
        int busy = st->installing;
        pthread_mutex_unlock(&st->lock);
        if (busy) return;
        if (st->disk_count == 0) {
            snprintf(st->status, sizeof(st->status), "No installable target disk detected.");
        } else if (!st->confirm_armed) {
            st->confirm_armed = 1;
            snprintf(st->status, sizeof(st->status), "Click Confirm Erase & Install to erase %s.",
                     st->disks[st->selected_disk].dev);
        } else {
            st->confirm_armed = 0;
            pthread_mutex_lock(&st->lock);
            st->installing = 1;
            st->log_len = 0;
            if (st->log_buf) st->log_buf[0] = '\0';
            snprintf(st->status, sizeof(st->status), "Installing to %s…", st->disks[st->selected_disk].dev);
            pthread_t th;
            pthread_attr_t attr;
            pthread_attr_init(&attr);
            pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
            pthread_create(&th, &attr, install_worker, st);
            pthread_attr_destroy(&attr);
            pthread_mutex_unlock(&st->lock);
        }
    }
    eran_win_invalidate(win);
}

static void installer_key(eran_win_t *win, int special_key, const char *utf8, unsigned mods, void *user) {
    installer_state_t *st = (installer_state_t *)user;
    if (eran_input_handle_key(&st->user_in, special_key, utf8, mods) ||
        eran_input_handle_key(&st->host_in, special_key, utf8, mods)) {
        eran_win_invalidate(win);
    }
}

static void installer_timer(eran_win_t *win, void *user) {
    installer_state_t *st = (installer_state_t *)user;
    pthread_mutex_lock(&st->lock);
    int d = st->needs_redraw;
    st->needs_redraw = 0;
    pthread_mutex_unlock(&st->lock);
    if (d) eran_win_invalidate(win);
}

static eran_win_t *installer_create_window(installer_state_t *st, unsigned flags) {
    memset(st, 0, sizeof(*st));
    pthread_mutex_init(&st->lock, NULL);
    eran_input_init(&st->user_in, "eran");
    eran_input_set(&st->user_in, "eran");
    st->user_in.focused = 1;
    eran_input_init(&st->host_in, "eran");
    eran_input_set(&st->host_in, "eran");
    reload_disks(st);

    eran_callbacks_t cbs = {
        .on_draw = installer_draw,
        .on_click = installer_click,
        .on_key = installer_key,
        .on_timer = installer_timer,
        .user = st
    };
    eran_win_t *win = eran_win_create("Install Eran OS 2.0", 680, 520, 580, 420, flags, &cbs);
    if (win && !(flags & ERAN_WIN_OFFSCREEN)) {
        char icon[512];
        if (eran_find_asset("eran.svg", icon, sizeof(icon))) eran_win_set_icon_svg(win, icon);
        eran_win_set_timer(win, 250);
    }
    return win;
}

#ifndef ERAN_APP_LIB
int main(int argc, char **argv) {
    int is_auto = 0;
    const char *disk = NULL;
    const char *user = "eran";
    const char *host = "eran";
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--auto") == 0) is_auto = 1;
        else if (strcmp(argv[i], "--disk") == 0 && i + 1 < argc) disk = argv[++i];
        else if (strcmp(argv[i], "--user") == 0 && i + 1 < argc) user = argv[++i];
        else if (strcmp(argv[i], "--hostname") == 0 && i + 1 < argc) host = argv[++i];
    }

    if (is_auto) {
        if (!disk) { fprintf(stderr, "--disk is required with --auto\n"); return 1; }
        char drv[256] = {0};
        if (strcmp(disk, "/dev/vda") != 0 ||
            eran_read_link_name("/sys/block/vda/device/driver", drv, sizeof(drv)) != 0 ||
            strcmp(drv, "virtio_blk") != 0) {
            fprintf(stderr, "Automated installation is restricted to a blank virtio test disk.\n");
            return 1;
        }
        DIR *dp = opendir("/sys/block/vda");
        int has_part = 0;
        if (dp) {
            struct dirent *de;
            while ((de = readdir(dp)) != NULL) {
                char pf[300];
                snprintf(pf, sizeof(pf), "/sys/block/vda/%s/partition", de->d_name);
                if (access(pf, F_OK) == 0) { has_part = 1; break; }
            }
            closedir(dp);
        }
        char *blkid_a[] = {"/usr/sbin/blkid", "-p", (char *)disk, NULL};
        if (has_part || eran_spawn_wait(blkid_a) != 2) {
            fprintf(stderr, "Refusing automated installation on partitioned or recognized media.\n");
            return 1;
        }
        char err[256] = {0};
        if (install_to_disk(disk, user, host, NULL, err, sizeof(err)) != 0) {
            fprintf(stderr, "%s\n", err[0] ? err : "Install failed");
            return 1;
        }
        return 0;
    }

    installer_state_t st;
    eran_win_t *win = installer_create_window(&st, ERAN_WIN_NORMAL);
    if (!win) return 1;
    eran_win_run(win);
    free(st.log_buf);
    pthread_mutex_destroy(&st.lock);
    eran_win_destroy(win);
    return 0;
}
#endif
