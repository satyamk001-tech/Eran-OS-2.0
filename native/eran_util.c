#define _GNU_SOURCE
#include "eran_native.h"
#include "eran_util.h"

#include <ctype.h>
#include <fcntl.h>
#include <libgen.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

void eran_free(void *ptr) {
    free(ptr);
}

void eran_buf_init(eran_buf_t *b) {
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
    b->oom = 0;
}

static int buf_grow(eran_buf_t *b, size_t add) {
    if (b->oom) return -1;
    if (b->len + add + 1 <= b->cap) return 0;
    size_t ncap = b->cap ? b->cap * 2 : 1024;
    while (ncap < b->len + add + 1) {
        if (ncap > ((size_t)-1) / 2) {
            b->oom = 1;
            return -1;
        }
        ncap *= 2;
    }
    char *p = realloc(b->data, ncap);
    if (!p) {
        b->oom = 1;
        return -1;
    }
    b->data = p;
    b->cap = ncap;
    return 0;
}

void eran_buf_append(eran_buf_t *b, const char *s, size_t n) {
    if (!s || n == 0 || buf_grow(b, n) != 0) return;
    memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = '\0';
}

void eran_buf_puts(eran_buf_t *b, const char *s) {
    if (s) eran_buf_append(b, s, strlen(s));
}

void eran_buf_printf(eran_buf_t *b, const char *fmt, ...) {
    if (b->oom) return;
    va_list ap, ap2;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    char tmp[512];
    int need = vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    if (need < 0) {
        va_end(ap2);
        return;
    }
    if ((size_t)need < sizeof(tmp)) {
        va_end(ap2);
        eran_buf_append(b, tmp, (size_t)need);
        return;
    }
    if (buf_grow(b, (size_t)need) == 0) {
        vsnprintf(b->data + b->len, (size_t)need + 1, fmt, ap2);
        b->len += (size_t)need;
    }
    va_end(ap2);
}

char *eran_buf_take(eran_buf_t *b) {
    if (b->oom) {
        free(b->data);
        eran_buf_init(b);
        return NULL;
    }
    if (!b->data) {
        char *empty = malloc(1);
        if (empty) empty[0] = '\0';
        return empty;
    }
    char *ret = b->data;
    eran_buf_init(b);
    return ret;
}

int eran_read_trimmed(const char *path, char *out, size_t cap) {
    if (!path || !out || cap == 0) return -1;
    out[0] = '\0';
    int fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    size_t total = 0;
    while (total + 1 < cap) {
        ssize_t r = read(fd, out + total, cap - 1 - total);
        if (r <= 0) break;
        total += (size_t)r;
    }
    close(fd);
    out[total] = '\0';
    while (total > 0 && isspace((unsigned char)out[total - 1])) {
        out[--total] = '\0';
    }
    size_t lead = 0;
    while (out[lead] && isspace((unsigned char)out[lead])) lead++;
    if (lead > 0) {
        memmove(out, out + lead, total - lead + 1);
        total -= lead;
    }
    return (int)total;
}

int eran_read_file_alloc(const char *path, char **out, size_t *out_len) {
    if (!path || !out) return -1;
    *out = NULL;
    int fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    eran_buf_t b;
    eran_buf_init(&b);
    char tmp[4096];
    for (;;) {
        ssize_t r = read(fd, tmp, sizeof(tmp));
        if (r < 0) {
            close(fd);
            free(b.data);
            return -1;
        }
        if (r == 0) break;
        eran_buf_append(&b, tmp, (size_t)r);
        if (b.oom) {
            close(fd);
            free(b.data);
            return -1;
        }
    }
    close(fd);
    if (out_len) *out_len = b.len;
    *out = eran_buf_take(&b);
    return *out ? 0 : -1;
}

int eran_read_link_name(const char *path, char *out, size_t cap) {
    char linkbuf[512];
    ssize_t n = readlink(path, linkbuf, sizeof(linkbuf) - 1);
    if (n <= 0) return -1;
    linkbuf[n] = '\0';
    const char *slash = strrchr(linkbuf, '/');
    const char *base = slash ? slash + 1 : linkbuf;
    snprintf(out, cap, "%s", base);
    return 0;
}

int eran_strcasestr(const char *hay, const char *needle) {
    if (!needle || !needle[0]) return 1;
    if (!hay) return 0;
    size_t nl = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0;
        while (i < nl && p[i] && tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) i++;
        if (i == nl) return 1;
    }
    return 0;
}
