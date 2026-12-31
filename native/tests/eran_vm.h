#ifndef ERAN_VM_H
#define ERAN_VM_H

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

typedef struct {
    pid_t pid;
    int mon_in;
    int mon_out;
    int ser_tx;
    int ser_rx;
    int qmp;
    char serial_prefix[512];
} eran_vm_t;

int eran_vm_spawn(eran_vm_t *vm, const char *const argv[], const char *serial_prefix, int qmp_mode);
void eran_vm_close(eran_vm_t *vm);
void eran_sleep_ms(long ms);

/* Wait for needle on serial pipe, appending output to log_path. timeout_sec is scaled by 3x like original harness. */
int eran_vm_read_serial_until(eran_vm_t *vm, const char *log_path, const char *needle, int timeout_sec);
int eran_vm_send_serial(eran_vm_t *vm, const char *text);

/* Wait until serial log file contains all needles. */
int eran_vm_wait_log(const char *log_path, const char *const needles[], size_t count, int timeout_sec);

/* QMP / HMP input & screenshot helpers */
int eran_vm_qmp_call(eran_vm_t *vm, const char *cmd_json);
int eran_vm_hmp_cmd(eran_vm_t *vm, const char *line);
int eran_vm_key(eran_vm_t *vm, const char *combo);
int eran_vm_type(eran_vm_t *vm, const char *text);
int eran_vm_click(eran_vm_t *vm, int x, int y);
int eran_vm_screendump_rgb(eran_vm_t *vm, const char *png_path, int *w_out, int *h_out, uint8_t **rgb_out);

/* PNG / RGB inspection helpers */
int eran_png_load_rgb(const char *path, int *w_out, int *h_out, uint8_t **rgb_out);
size_t eran_rgb_count(const uint8_t *rgb, int w, int h, uint8_t r, uint8_t g, uint8_t b);
int eran_rgb_find_row_run(const uint8_t *rgb, int w, int h, uint8_t r, uint8_t g, uint8_t b, int min_run, int min_rows);

#endif /* ERAN_VM_H */
