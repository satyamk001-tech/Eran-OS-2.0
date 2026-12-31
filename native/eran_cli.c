#include "eran_native.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void print_usage(void) {
    fprintf(stderr,
            "Usage:\n"
            "  eran-sys calc <expression>\n"
            "  eran-sys ps\n"
            "  eran-sys mem\n"
            "  eran-sys devices\n");
}

int main(int argc, char **argv) {
    if (argc < 2) {
        print_usage();
        return 1;
    }
    if (strcmp(argv[1], "calc") == 0) {
        if (argc < 3) {
            print_usage();
            return 1;
        }
        double val = 0.0;
        char err[128] = "";
        if (eran_calc_eval(argv[2], &val, err, sizeof(err)) != 0) {
            fprintf(stderr, "Error: %s\n", err);
            return 1;
        }
        if (fabs(val - round(val)) < 1e-12 && fabs(val) < 1e15) {
            printf("%.0f\n", round(val));
        } else {
            printf("%.12g\n", val);
        }
        return 0;
    }
    if (strcmp(argv[1], "ps") == 0) {
        char *tsv = NULL;
        int ncpu = (int)sysconf(_SC_NPROCESSORS_ONLN);
        long page_kb = sysconf(_SC_PAGESIZE) / 1024;
        if (eran_scan_procs(1, NULL, NULL, 0, ncpu, page_kb, &tsv) != 0) return 1;
        printf("%s", tsv);
        eran_free(tsv);
        return 0;
    }
    if (strcmp(argv[1], "mem") == 0) {
        eran_meminfo_t m;
        if (eran_read_meminfo(&m) != 0) return 1;
        uint64_t used = m.mem_total_kib >= m.mem_avail_kib ? m.mem_total_kib - m.mem_avail_kib : 0;
        printf("RAM: %llu / %llu MiB (Buffers %llu MiB, Cached %llu MiB)\n",
               (unsigned long long)(used / 1024),
               (unsigned long long)(m.mem_total_kib / 1024),
               (unsigned long long)(m.buffers_kib / 1024),
               (unsigned long long)(m.cached_kib / 1024));
        return 0;
    }
    if (strcmp(argv[1], "devices") == 0) {
        typedef int (*sec_fn)(char **);
        const struct {
            const char *name;
            sec_fn fn;
        } secs[] = {
            {"System & CPU", eran_dev_system_cpu},
            {"PCI Devices", eran_dev_pci_sysfs},
            {"USB Devices", eran_dev_usb},
            {"Storage & Drives", eran_dev_storage},
            {"Network Adapters", eran_dev_net_sys},
            {"Display & Input", eran_dev_drm_input},
            {"Kernel Modules", eran_dev_modules},
        };
        for (size_t i = 0; i < sizeof(secs) / sizeof(secs[0]); i++) {
            char *body = NULL;
            if (secs[i].fn(&body) == 0 && body) {
                printf("=== %s ===\n%s\n\n", secs[i].name, body);
                eran_free(body);
            }
        }
        return 0;
    }
    print_usage();
    return 1;
}
