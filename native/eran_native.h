#ifndef ERAN_NATIVE_H
#define ERAN_NATIVE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint64_t mem_total_kib;
    uint64_t mem_avail_kib;
    uint64_t mem_free_kib;
    uint64_t buffers_kib;
    uint64_t cached_kib;
    uint64_t swap_total_kib;
    uint64_t swap_free_kib;
} eran_meminfo_t;

/* Free heap buffers allocated by eran_native_* functions. */
void eran_free(void *ptr);

/* Safe recursive-descent arithmetic & scientific expression evaluator.
 * Supports +, -, *, /, %, ^ (right-assoc), unary +/-, UTF-8 × and ÷,
 * constants (pi, e), and functions (sqrt, sin, cos, tan [deg], log, ln, abs).
 * Returns 0 on success, -1 on syntax/domain error. */
int eran_calc_eval(const char *expr, double *out, char *err, size_t err_cap);

/* System monitor (/proc & statvfs) */
int eran_read_cpu_times(uint64_t *total_out, uint64_t *idle_out);
int eran_read_meminfo(eran_meminfo_t *out);
int eran_read_uptime(double *uptime_sec, char *load1, size_t load1_cap);
int eran_read_net_stats(uint64_t *rx_total, uint64_t *tx_total, char **ifaces_tsv);
int eran_scan_procs(uint64_t d_total, const uint64_t *prev_pids,
                    const uint64_t *prev_jiffies, size_t prev_count,
                    int ncpu, long page_kb, char **procs_tsv);
int eran_scan_mounts(char **mounts_tsv);

/* Hardware & driver inventory (/sys & /proc) */
int eran_dev_system_cpu(char **out);
int eran_dev_pci_sysfs(char **out);
int eran_dev_usb(char **out);
int eran_dev_storage(char **out);
int eran_dev_net_sys(char **out);
int eran_dev_drm_input(char **out);
int eran_dev_modules(char **out);

#ifdef __cplusplus
}
#endif

#endif /* ERAN_NATIVE_H */
