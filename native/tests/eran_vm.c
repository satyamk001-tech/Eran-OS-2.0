#define _POSIX_C_SOURCE 200809L

#include "eran_vm.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <png.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

void eran_sleep_ms(long ms) {
    struct timespec ts = {.tv_sec = ms / 1000L, .tv_nsec = (ms % 1000L) * 1000000L};
    nanosleep(&ts, NULL);
}

static void sleep_ms(long ms) { eran_sleep_ms(ms); }

static uint64_t mono_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000L);
}

static int write_all(int fd, const char *buf, size_t len) {
    size_t off = 0;
    while (off < len) {
        ssize_t w = write(fd, buf + off, len - off);
        if (w < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        off += (size_t)w;
    }
    return 0;
}

static int read_line_timeout(int fd, char *buf, size_t cap, int timeout_ms) {
    size_t pos = 0;
    uint64_t deadline = mono_ms() + (uint64_t)timeout_ms;
    while (pos + 1 < cap) {
        uint64_t now = mono_ms();
        int rem = now >= deadline ? 0 : (int)(deadline - now);
        struct pollfd pfd = {.fd = fd, .events = POLLIN};
        int pr = poll(&pfd, 1, rem);
        if (pr <= 0) return -1;
        char ch = '\0';
        ssize_t r = read(fd, &ch, 1);
        if (r < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (r == 0) return -1;
        buf[pos++] = ch;
        if (ch == '\n') break;
    }
    buf[pos] = '\0';
    return 0;
}

int eran_vm_spawn(eran_vm_t *vm, const char *const argv[], const char *serial_prefix, int qmp_mode) {
    signal(SIGPIPE, SIG_IGN);
    memset(vm, 0, sizeof(*vm));
    vm->mon_in = vm->mon_out = vm->ser_tx = vm->ser_rx = -1;
    vm->qmp = qmp_mode;

    if (serial_prefix && serial_prefix[0]) {
        snprintf(vm->serial_prefix, sizeof(vm->serial_prefix), "%s", serial_prefix);
        char p_in[600], p_out[600];
        snprintf(p_in, sizeof(p_in), "%s.in", serial_prefix);
        snprintf(p_out, sizeof(p_out), "%s.out", serial_prefix);
        unlink(p_in);
        unlink(p_out);
        if (mkfifo(p_in, 0600) != 0 || mkfifo(p_out, 0600) != 0) return -1;
        vm->ser_tx = open(p_in, O_RDWR | O_CLOEXEC);
        vm->ser_rx = open(p_out, O_RDWR | O_CLOEXEC);
        if (vm->ser_tx < 0 || vm->ser_rx < 0) return -1;
    }

    int in_p[2], out_p[2];
    if (pipe(in_p) != 0 || pipe(out_p) != 0) return -1;
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        close(in_p[1]);
        close(out_p[0]);
        dup2(in_p[0], STDIN_FILENO);
        if (qmp_mode) dup2(out_p[1], STDOUT_FILENO);
        else {
            int dn = open("/dev/null", O_WRONLY);
            if (dn >= 0) { dup2(dn, STDOUT_FILENO); close(dn); }
        }
        close(in_p[0]);
        close(out_p[1]);
        execvp(argv[0], (char *const *)argv);
        _exit(127);
    }

    close(in_p[0]);
    close(out_p[1]);
    vm->pid = pid;
    vm->mon_in = in_p[1];
    vm->mon_out = out_p[0];

    if (qmp_mode) {
        char greet[2048];
        if (read_line_timeout(vm->mon_out, greet, sizeof(greet), 30000) != 0) return -1;
        if (eran_vm_qmp_call(vm, "{\"execute\":\"qmp_capabilities\"}") != 0) return -1;
    }
    return 0;
}

void eran_vm_close(eran_vm_t *vm) {
    if (!vm) return;
    if (vm->ser_tx >= 0) { close(vm->ser_tx); vm->ser_tx = -1; }
    if (vm->ser_rx >= 0) { close(vm->ser_rx); vm->ser_rx = -1; }
    int st = 0;
    if (vm->pid > 0 && waitpid(vm->pid, &st, WNOHANG) == vm->pid) {
        vm->pid = 0;
    }
    if (vm->mon_in >= 0) {
        if (vm->pid > 0) {
            if (vm->qmp) (void)write_all(vm->mon_in, "{\"execute\":\"quit\"}\n", 19);
            else (void)write_all(vm->mon_in, "quit\n", 5);
        }
        close(vm->mon_in);
        vm->mon_in = -1;
    }
    if (vm->mon_out >= 0) { close(vm->mon_out); vm->mon_out = -1; }
    if (vm->pid > 0) {
        for (int i = 0; i < 40; i++) {
            pid_t w = waitpid(vm->pid, &st, WNOHANG);
            if (w == vm->pid) { vm->pid = 0; return; }
            sleep_ms(100);
        }
        kill(vm->pid, SIGTERM);
        for (int i = 0; i < 30; i++) {
            if (waitpid(vm->pid, &st, WNOHANG) == vm->pid) { vm->pid = 0; return; }
            sleep_ms(100);
        }
        kill(vm->pid, SIGKILL);
        waitpid(vm->pid, &st, 0);
        vm->pid = 0;
    }
}

int eran_vm_read_serial_until(eran_vm_t *vm, const char *log_path, const char *needle, int timeout_sec) {
    FILE *lfp = fopen(log_path, "a");
    if (!lfp) return -1;
    size_t cap = 65536, len = 0;
    char *buf = malloc(cap);
    if (!buf) { fclose(lfp); return -1; }
    buf[0] = '\0';

    uint64_t deadline = mono_ms() + (uint64_t)timeout_sec * 3000ULL;
    int found = 0;
    while (mono_ms() < deadline) {
        int st = 0;
        if (waitpid(vm->pid, &st, WNOHANG) == vm->pid) break;
        struct pollfd pfd = {.fd = vm->ser_rx, .events = POLLIN};
        if (poll(&pfd, 1, 400) > 0 && (pfd.revents & POLLIN)) {
            char chunk[4096];
            ssize_t r = read(vm->ser_rx, chunk, sizeof(chunk));
            if (r <= 0) break;
            fwrite(chunk, 1, (size_t)r, lfp);
            fflush(lfp);
            if (len + (size_t)r + 1 > cap) {
                cap *= 2;
                char *nb = realloc(buf, cap);
                if (!nb) break;
                buf = nb;
            }
            memcpy(buf + len, chunk, (size_t)r);
            len += (size_t)r;
            buf[len] = '\0';
            if (strstr(buf, needle)) { found = 1; break; }
        }
    }
    if (!found && len > 0) {
        size_t tail = len > 800 ? len - 800 : 0;
        fprintf(stderr, "eran_vm: timeout waiting for '%s'; tail:\n%s\n", needle, buf + tail);
    }
    free(buf);
    fclose(lfp);
    return found ? 0 : -1;
}

int eran_vm_send_serial(eran_vm_t *vm, const char *text) {
    return write_all(vm->ser_tx, text, strlen(text));
}

int eran_vm_wait_log(const char *log_path, const char *const needles[], size_t count, int timeout_sec) {
    uint64_t deadline = mono_ms() + (uint64_t)timeout_sec * 1000ULL;
    while (mono_ms() < deadline) {
        FILE *fp = fopen(log_path, "rb");
        if (fp) {
            fseek(fp, 0, SEEK_END);
            long sz = ftell(fp);
            fseek(fp, 0, SEEK_SET);
            if (sz > 0) {
                char *buf = malloc((size_t)sz + 1);
                if (buf) {
                    size_t n = fread(buf, 1, (size_t)sz, fp);
                    buf[n] = '\0';
                    int all = 1;
                    for (size_t i = 0; i < count; i++) {
                        if (!strstr(buf, needles[i])) { all = 0; break; }
                    }
                    free(buf);
                    if (all) { fclose(fp); return 0; }
                }
            }
            fclose(fp);
        }
        sleep_ms(500);
    }
    fprintf(stderr, "eran_vm: timeout waiting in %s for %s\n", log_path, needles[0]);
    return -1;
}

int eran_vm_qmp_call(eran_vm_t *vm, const char *cmd_json) {
    size_t len = strlen(cmd_json);
    if (write_all(vm->mon_in, cmd_json, len) != 0 || write_all(vm->mon_in, "\n", 1) != 0) return -1;
    char line[4096];
    for (;;) {
        if (read_line_timeout(vm->mon_out, line, sizeof(line), 30000) != 0) return -1;
        if (strstr(line, "\"error\"")) {
            fprintf(stderr, "QMP error: %s", line);
            return -1;
        }
        if (strstr(line, "\"return\"")) return 0;
    }
}

int eran_vm_hmp_cmd(eran_vm_t *vm, const char *line) {
    if (vm->qmp) {
        char json[1024];
        snprintf(json, sizeof(json),
                 "{\"execute\":\"human-monitor-command\",\"arguments\":{\"command-line\":\"%s\"}}",
                 line);
        return eran_vm_qmp_call(vm, json);
    }
    if (write_all(vm->mon_in, line, strlen(line)) != 0 || write_all(vm->mon_in, "\n", 1) != 0) return -1;
    sleep_ms(160);
    return 0;
}

int eran_vm_key(eran_vm_t *vm, const char *combo) {
    if (!vm->qmp) {
        char cmd[256];
        snprintf(cmd, sizeof(cmd), "sendkey %s 25", combo);
        return eran_vm_hmp_cmd(vm, cmd);
    }
    char copy[128];
    snprintf(copy, sizeof(copy), "%s", combo);
    const char *parts[6];
    int np = 0;
    char *save = NULL;
    for (char *tok = strtok_r(copy, "-", &save); tok && np < 6; tok = strtok_r(NULL, "-", &save)) {
        parts[np++] = tok;
    }
    char json[2048] = "{\"execute\":\"input-send-event\",\"arguments\":{\"events\":[";
    int first = 1;
    for (int i = 0; i < np; i++) {
        char ev[160];
        snprintf(ev, sizeof(ev),
                 "%s{\"type\":\"key\",\"data\":{\"down\":true,\"key\":{\"type\":\"qcode\",\"data\":\"%s\"}}}",
                 first ? "" : ",", parts[i]);
        strncat(json, ev, sizeof(json) - strlen(json) - 1);
        first = 0;
    }
    for (int i = np - 1; i >= 0; i--) {
        char ev[160];
        snprintf(ev, sizeof(ev),
                 ",{\"type\":\"key\",\"data\":{\"down\":false,\"key\":{\"type\":\"qcode\",\"data\":\"%s\"}}}",
                 parts[i]);
        strncat(json, ev, sizeof(json) - strlen(json) - 1);
    }
    strncat(json, "]}}", sizeof(json) - strlen(json) - 1);
    int rc = eran_vm_qmp_call(vm, json);
    sleep_ms(180);
    return rc;
}

int eran_vm_type(eran_vm_t *vm, const char *text) {
    for (const char *p = text; *p; p++) {
        char k[24];
        if (*p == ' ') strcpy(k, "spc");
        else if (*p == '\n') strcpy(k, "ret");
        else if (*p == '.') strcpy(k, "dot");
        else if (*p == '/') strcpy(k, "slash");
        else if (*p == '-') strcpy(k, "minus");
        else if (*p == '=') strcpy(k, "equal");
        else if (*p == '*') strcpy(k, "shift-8");
        else if (*p == '+') strcpy(k, "shift-equal");
        else if (*p == '(') strcpy(k, "shift-9");
        else if (*p == ')') strcpy(k, "shift-0");
        else if (*p == '_') strcpy(k, "shift-minus");
        else if (*p == ':') strcpy(k, "shift-semicolon");
        else if (*p == '>') strcpy(k, "shift-dot");
        else if (*p == '&') strcpy(k, "shift-7");
        else if (*p >= 'A' && *p <= 'Z') snprintf(k, sizeof(k), "shift-%c", *p + 32);
        else snprintf(k, sizeof(k), "%c", *p);
        if (eran_vm_key(vm, k) != 0) return -1;
    }
    return 0;
}

int eran_vm_click(eran_vm_t *vm, int x, int y) {
    int qx = (x * 32767 + 511) / 1023;
    int qy = (y * 32767 + 383) / 767;
    char json[512];
    snprintf(json, sizeof(json),
             "{\"execute\":\"input-send-event\",\"arguments\":{\"events\":["
             "{\"type\":\"abs\",\"data\":{\"axis\":\"x\",\"value\":%d}},"
             "{\"type\":\"abs\",\"data\":{\"axis\":\"y\",\"value\":%d}}]}}",
             qx, qy);
    if (eran_vm_qmp_call(vm, json) != 0) return -1;
    sleep_ms(220);
    if (eran_vm_qmp_call(vm, "{\"execute\":\"input-send-event\",\"arguments\":{\"events\":["
                             "{\"type\":\"btn\",\"data\":{\"button\":\"left\",\"down\":true}}]}}") != 0) return -1;
    sleep_ms(180);
    return eran_vm_qmp_call(vm, "{\"execute\":\"input-send-event\",\"arguments\":{\"events\":["
                                "{\"type\":\"btn\",\"data\":{\"button\":\"left\",\"down\":false}}]}}");
}

int eran_png_load_rgb(const char *path, int *w_out, int *h_out, uint8_t **rgb_out) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return -1;
    uint8_t sig[8];
    if (fread(sig, 1, 8, fp) != 8 || png_sig_cmp(sig, 0, 8) != 0) {
        fclose(fp);
        return -1;
    }
    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    png_infop info = png ? png_create_info_struct(png) : NULL;
    if (!png || !info) {
        if (png) png_destroy_read_struct(&png, NULL, NULL);
        fclose(fp);
        return -1;
    }
    uint8_t *rgb = NULL;
    png_bytep *rows = NULL;
    if (setjmp(png_jmpbuf(png))) {
        free(rows);
        free(rgb);
        png_destroy_read_struct(&png, &info, NULL);
        fclose(fp);
        return -1;
    }
    png_init_io(png, fp);
    png_set_sig_bytes(png, 8);
    png_read_info(png, info);

    int w = (int)png_get_image_width(png, info);
    int h = (int)png_get_image_height(png, info);
    int ct = png_get_color_type(png, info);
    int bd = png_get_bit_depth(png, info);
    if (bd == 16) png_set_strip_16(png);
    if (ct == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png);
    if (ct == PNG_COLOR_TYPE_GRAY && bd < 8) png_set_expand_gray_1_2_4_to_8(png);
    if (ct == PNG_COLOR_TYPE_GRAY || ct == PNG_COLOR_TYPE_GRAY_ALPHA) png_set_gray_to_rgb(png);
    if (ct & PNG_COLOR_MASK_ALPHA) png_set_strip_alpha(png);
    png_read_update_info(png, info);

    rgb = malloc((size_t)w * (size_t)h * 3U);
    rows = malloc((size_t)h * sizeof(png_bytep));
    if (!rgb || !rows) longjmp(png_jmpbuf(png), 1);
    for (int y = 0; y < h; y++) rows[y] = rgb + (size_t)y * (size_t)w * 3U;
    png_read_image(png, rows);
    png_read_end(png, NULL);

    free(rows);
    png_destroy_read_struct(&png, &info, NULL);
    fclose(fp);
    *w_out = w;
    *h_out = h;
    *rgb_out = rgb;
    return 0;
}

int eran_vm_screendump_rgb(eran_vm_t *vm, const char *png_path, int *w_out, int *h_out, uint8_t **rgb_out) {
    unlink(png_path);
    if (vm->qmp) {
        char json[1024];
        snprintf(json, sizeof(json),
                 "{\"execute\":\"screendump\",\"arguments\":{\"filename\":\"%s\",\"format\":\"png\"}}",
                 png_path);
        if (eran_vm_qmp_call(vm, json) != 0) return -1;
    } else {
        char cmd[1024];
        snprintf(cmd, sizeof(cmd), "screendump %s -f png", png_path);
        if (eran_vm_hmp_cmd(vm, cmd) != 0) return -1;
    }
    for (int i = 0; i < 40; i++) {
        if (eran_png_load_rgb(png_path, w_out, h_out, rgb_out) == 0) return 0;
        sleep_ms(50);
    }
    return -1;
}

size_t eran_rgb_count(const uint8_t *rgb, int w, int h, uint8_t r, uint8_t g, uint8_t b) {
    size_t n = (size_t)w * (size_t)h, hits = 0;
    for (size_t i = 0; i < n; i++) {
        if (rgb[i * 3] == r && rgb[i * 3 + 1] == g && rgb[i * 3 + 2] == b) hits++;
    }
    return hits;
}

int eran_rgb_find_row_run(const uint8_t *rgb, int w, int h, uint8_t r, uint8_t g, uint8_t b, int min_run, int min_rows) {
    int rows = 0;
    for (int y = 0; y < h; y++) {
        int run = 0, max_run = 0;
        const uint8_t *row = rgb + (size_t)y * (size_t)w * 3U;
        for (int x = 0; x < w; x++) {
            if (row[x * 3] == r && row[x * 3 + 1] == g && row[x * 3 + 2] == b) {
                if (++run > max_run) max_run = run;
            } else {
                run = 0;
            }
        }
        if (max_run >= min_run) rows++;
    }
    return rows >= min_rows;
}
