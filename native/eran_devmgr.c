#define _GNU_SOURCE
#include "eran_native.h"
#include "eran_util.h"

#include <ctype.h>
#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/utsname.h>
#include <unistd.h>

static int no_dots(const struct dirent *d) {
    return strcmp(d->d_name, ".") != 0 && strcmp(d->d_name, "..") != 0;
}

static void free_namelist(struct dirent **list, int count) {
    if (!list) return;
    for (int i = 0; i < count; i++) free(list[i]);
    free(list);
}

int eran_dev_system_cpu(char **out) {
    if (!out) return -1;
    *out = NULL;
    eran_buf_t b;
    eran_buf_init(&b);

    struct utsname u;
    if (uname(&u) == 0) {
        eran_buf_printf(&b, "Hostname     : %s\n", u.nodename);
        eran_buf_printf(&b, "Kernel       : %s (%s)\n", u.release, u.version);
        eran_buf_printf(&b, "Architecture : %s\n", u.machine);
    }

    static const char *const dmi_fields[] = {
        "sys_vendor", "product_name", "bios_vendor", "bios_version", "board_name"
    };
    for (size_t i = 0; i < sizeof(dmi_fields) / sizeof(dmi_fields[0]); i++) {
        char path[256], val[256];
        snprintf(path, sizeof(path), "/sys/class/dmi/id/%s", dmi_fields[i]);
        if (eran_read_trimmed(path, val, sizeof(val)) > 0) {
            eran_buf_printf(&b, "%-13s: %s\n", dmi_fields[i], val);
        }
    }

    FILE *fp = fopen("/proc/cpuinfo", "r");
    if (fp) {
        char line[512], first_model[256] = "";
        int cores = 0;
        while (fgets(line, sizeof(line), fp)) {
            if (strncmp(line, "model name", 10) == 0) {
                char *colon = strchr(line, ':');
                if (colon) {
                    colon++;
                    while (*colon && isspace((unsigned char)*colon)) colon++;
                    size_t len = strlen(colon);
                    while (len > 0 && isspace((unsigned char)colon[len - 1])) colon[--len] = '\0';
                    if (!first_model[0]) snprintf(first_model, sizeof(first_model), "%s", colon);
                    cores++;
                }
            }
        }
        fclose(fp);
        if (cores > 0) {
            eran_buf_printf(&b, "CPU Model    : %s\n", first_model);
            eran_buf_printf(&b, "CPU Cores    : %d\n", cores);
        }
    }

    fp = fopen("/proc/meminfo", "r");
    if (fp) {
        char line[256], mem_total[128] = "", mem_avail[128] = "?";
        while (fgets(line, sizeof(line), fp)) {
            char *colon = strchr(line, ':');
            if (!colon) continue;
            *colon = '\0';
            char *val = colon + 1;
            while (*val && isspace((unsigned char)*val)) val++;
            size_t len = strlen(val);
            while (len > 0 && isspace((unsigned char)val[len - 1])) val[--len] = '\0';
            if (strcmp(line, "MemTotal") == 0) snprintf(mem_total, sizeof(mem_total), "%s", val);
            else if (strcmp(line, "MemAvailable") == 0) snprintf(mem_avail, sizeof(mem_avail), "%s", val);
        }
        fclose(fp);
        if (mem_total[0]) {
            eran_buf_printf(&b, "Memory Total : %s (Available: %s)\n", mem_total, mem_avail);
        }
    }

    if (b.len > 0 && b.data[b.len - 1] == '\n') {
        b.data[--b.len] = '\0';
    }
    *out = eran_buf_take(&b);
    return *out ? 0 : -1;
}

int eran_dev_pci_sysfs(char **out) {
    if (!out) return -1;
    *out = NULL;
    eran_buf_t b;
    eran_buf_init(&b);

    struct dirent **list = NULL;
    int n = scandir("/sys/bus/pci/devices", &list, no_dots, alphasort);
    if (n > 0) {
        for (int i = 0; i < n; i++) {
            char p[1024], ven[64] = "", did[64] = "", cls[64] = "", drv[128] = "none";
            snprintf(p, sizeof(p), "/sys/bus/pci/devices/%s/vendor", list[i]->d_name);
            eran_read_trimmed(p, ven, sizeof(ven));
            snprintf(p, sizeof(p), "/sys/bus/pci/devices/%s/device", list[i]->d_name);
            eran_read_trimmed(p, did, sizeof(did));
            snprintf(p, sizeof(p), "/sys/bus/pci/devices/%s/class", list[i]->d_name);
            eran_read_trimmed(p, cls, sizeof(cls));
            snprintf(p, sizeof(p), "/sys/bus/pci/devices/%s/driver", list[i]->d_name);
            eran_read_link_name(p, drv, sizeof(drv));
            eran_buf_printf(&b, "%s  vendor=%s device=%s class=%s driver=%s\n",
                            list[i]->d_name, ven, did, cls, drv);
        }
        free_namelist(list, n);
    }
    if (b.len == 0) eran_buf_puts(&b, "No PCI devices visible.");
    else if (b.data[b.len - 1] == '\n') b.data[--b.len] = '\0';
    *out = eran_buf_take(&b);
    return *out ? 0 : -1;
}

int eran_dev_usb(char **out) {
    if (!out) return -1;
    *out = NULL;
    eran_buf_t b;
    eran_buf_init(&b);

    struct dirent **list = NULL;
    int n = scandir("/sys/bus/usb/devices", &list, no_dots, alphasort);
    if (n > 0) {
        for (int i = 0; i < n; i++) {
            char p[1024], vid[32], pid[32], mfg[128] = "", prod[128] = "", spd[32] = "";
            snprintf(p, sizeof(p), "/sys/bus/usb/devices/%s/idVendor", list[i]->d_name);
            if (eran_read_trimmed(p, vid, sizeof(vid)) < 0) continue;
            snprintf(p, sizeof(p), "/sys/bus/usb/devices/%s/idProduct", list[i]->d_name);
            eran_read_trimmed(p, pid, sizeof(pid));
            snprintf(p, sizeof(p), "/sys/bus/usb/devices/%s/manufacturer", list[i]->d_name);
            eran_read_trimmed(p, mfg, sizeof(mfg));
            snprintf(p, sizeof(p), "/sys/bus/usb/devices/%s/product", list[i]->d_name);
            eran_read_trimmed(p, prod, sizeof(prod));
            snprintf(p, sizeof(p), "/sys/bus/usb/devices/%s/speed", list[i]->d_name);
            eran_read_trimmed(p, spd, sizeof(spd));
            eran_buf_printf(&b, "%-10s %s:%s  %s %s (%s Mbps)\n",
                            list[i]->d_name, vid, pid, mfg, prod, spd);
        }
        free_namelist(list, n);
    }
    if (b.len == 0) eran_buf_puts(&b, "No USB devices detected.");
    else if (b.data[b.len - 1] == '\n') b.data[--b.len] = '\0';
    *out = eran_buf_take(&b);
    return *out ? 0 : -1;
}

int eran_dev_storage(char **out) {
    if (!out) return -1;
    *out = NULL;
    eran_buf_t b;
    eran_buf_init(&b);

    eran_buf_puts(&b, "Block Devices:\n");
    struct dirent **list = NULL;
    int n = scandir("/sys/block", &list, no_dots, alphasort);
    int added = 0;
    if (n > 0) {
        for (int i = 0; i < n; i++) {
            char p[1024], sec_s[64] = "0", model[128] = "", rem_s[8] = "0", ro_s[8] = "0";
            snprintf(p, sizeof(p), "/sys/block/%s/size", list[i]->d_name);
            eran_read_trimmed(p, sec_s, sizeof(sec_s));
            unsigned long long sectors = strtoull(sec_s, NULL, 10);
            double mib = (double)(sectors * 512ULL) / (1024.0 * 1024.0);

            snprintf(p, sizeof(p), "/sys/block/%s/device/model", list[i]->d_name);
            if (eran_read_trimmed(p, model, sizeof(model)) <= 0) {
                snprintf(p, sizeof(p), "/sys/block/%s/device/name", list[i]->d_name);
                if (eran_read_trimmed(p, model, sizeof(model)) <= 0) {
                    snprintf(model, sizeof(model), "Virtual/Block");
                }
            }
            snprintf(p, sizeof(p), "/sys/block/%s/removable", list[i]->d_name);
            eran_read_trimmed(p, rem_s, sizeof(rem_s));
            snprintf(p, sizeof(p), "/sys/block/%s/ro", list[i]->d_name);
            eran_read_trimmed(p, ro_s, sizeof(ro_s));

            eran_buf_printf(&b, "/dev/%-10s %8.1f MiB  [%s, %s]  %s\n",
                            list[i]->d_name, mib,
                            strcmp(rem_s, "1") == 0 ? "removable" : "fixed",
                            strcmp(ro_s, "1") == 0 ? "RO" : "RW",
                            model);
            added++;
        }
        free_namelist(list, n);
    }
    if (added == 0) eran_buf_puts(&b, "None\n");

    eran_buf_puts(&b, "\nKernel Partitions (/proc/partitions):\n");
    char *parts = NULL;
    if (eran_read_file_alloc("/proc/partitions", &parts, NULL) == 0 && parts && parts[0]) {
        size_t len = strlen(parts);
        while (len > 0 && isspace((unsigned char)parts[len - 1])) parts[--len] = '\0';
        eran_buf_puts(&b, parts);
    } else {
        eran_buf_puts(&b, "None");
    }
    free(parts);

    *out = eran_buf_take(&b);
    return *out ? 0 : -1;
}

int eran_dev_net_sys(char **out) {
    if (!out) return -1;
    *out = NULL;
    eran_buf_t b;
    eran_buf_init(&b);

    struct dirent **list = NULL;
    int n = scandir("/sys/class/net", &list, no_dots, alphasort);
    if (n > 0) {
        for (int i = 0; i < n; i++) {
            char p[1024], mac[64] = "", state[32] = "", mtu[32] = "", drv[128] = "virtual/built-in";
            snprintf(p, sizeof(p), "/sys/class/net/%s/address", list[i]->d_name);
            eran_read_trimmed(p, mac, sizeof(mac));
            snprintf(p, sizeof(p), "/sys/class/net/%s/operstate", list[i]->d_name);
            eran_read_trimmed(p, state, sizeof(state));
            snprintf(p, sizeof(p), "/sys/class/net/%s/mtu", list[i]->d_name);
            eran_read_trimmed(p, mtu, sizeof(mtu));
            snprintf(p, sizeof(p), "/sys/class/net/%s/device/driver", list[i]->d_name);
            eran_read_link_name(p, drv, sizeof(drv));
            eran_buf_printf(&b, "%-12s state=%-8s mac=%s mtu=%s driver=%s\n",
                            list[i]->d_name, state, mac, mtu, drv);
        }
        free_namelist(list, n);
    }
    if (b.len == 0) eran_buf_puts(&b, "No network interfaces.");
    else if (b.data[b.len - 1] == '\n') b.data[--b.len] = '\0';

    *out = eran_buf_take(&b);
    return *out ? 0 : -1;
}

static int filter_drm(const struct dirent *d) {
    return strncmp(d->d_name, "card", 4) == 0 && strchr(d->d_name, '-') != NULL;
}

static int filter_event(const struct dirent *d) {
    return strncmp(d->d_name, "event", 5) == 0;
}

int eran_dev_drm_input(char **out) {
    if (!out) return -1;
    *out = NULL;
    eran_buf_t b;
    eran_buf_init(&b);

    eran_buf_puts(&b, "DRM Connectors:\n");
    struct dirent **list = NULL;
    int n = scandir("/sys/class/drm", &list, filter_drm, alphasort);
    if (n > 0) {
        for (int i = 0; i < n; i++) {
            char p[1024], status[64] = "unknown", modes[512] = "";
            snprintf(p, sizeof(p), "/sys/class/drm/%s/status", list[i]->d_name);
            if (eran_read_trimmed(p, status, sizeof(status)) < 0) snprintf(status, sizeof(status), "unknown");
            snprintf(p, sizeof(p), "/sys/class/drm/%s/modes", list[i]->d_name);
            FILE *fp = fopen(p, "r");
            if (fp) {
                char line[64];
                int mcount = 0;
                while (mcount < 6 && fgets(line, sizeof(line), fp)) {
                    size_t l = strlen(line);
                    while (l > 0 && isspace((unsigned char)line[l - 1])) line[--l] = '\0';
                    if (l == 0) continue;
                    if (mcount > 0 && strlen(modes) + 2 < sizeof(modes)) strncat(modes, ", ", sizeof(modes) - strlen(modes) - 1);
                    if (strlen(modes) + l < sizeof(modes)) strncat(modes, line, sizeof(modes) - strlen(modes) - 1);
                    mcount++;
                }
                fclose(fp);
            }
            eran_buf_printf(&b, "%s: status=%s modes=[%s]\n", list[i]->d_name, status, modes);
        }
        free_namelist(list, n);
    } else {
        eran_buf_puts(&b, "None\n");
    }

    eran_buf_puts(&b, "\nInput Devices:\n");
    list = NULL;
    n = scandir("/sys/class/input", &list, filter_event, alphasort);
    int inp_added = 0;
    if (n > 0) {
        for (int i = 0; i < n; i++) {
            char p[1024], name[256] = "";
            snprintf(p, sizeof(p), "/sys/class/input/%s/device/name", list[i]->d_name);
            if (eran_read_trimmed(p, name, sizeof(name)) > 0) {
                eran_buf_printf(&b, "/dev/input/%s: %s\n", list[i]->d_name, name);
                inp_added++;
            }
        }
        free_namelist(list, n);
    }
    if (inp_added == 0) eran_buf_puts(&b, "None\n");

    if (b.len > 0 && b.data[b.len - 1] == '\n') b.data[--b.len] = '\0';
    *out = eran_buf_take(&b);
    return *out ? 0 : -1;
}

int eran_dev_modules(char **out) {
    if (!out) return -1;
    *out = NULL;
    char *mods = NULL;
    if (eran_read_file_alloc("/proc/modules", &mods, NULL) == 0 && mods && mods[0]) {
        size_t len = strlen(mods);
        while (len > 0 && isspace((unsigned char)mods[len - 1])) mods[--len] = '\0';
        *out = mods;
        return 0;
    }
    free(mods);
    *out = strdup("No loadable kernel modules currently loaded.");
    return *out ? 0 : -1;
}
