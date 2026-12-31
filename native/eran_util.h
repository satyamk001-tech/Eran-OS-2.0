#ifndef ERAN_UTIL_H
#define ERAN_UTIL_H

#include <stddef.h>

typedef struct {
    char *data;
    size_t len;
    size_t cap;
    int oom;
} eran_buf_t;

void eran_buf_init(eran_buf_t *b);
void eran_buf_append(eran_buf_t *b, const char *s, size_t n);
void eran_buf_puts(eran_buf_t *b, const char *s);
void eran_buf_printf(eran_buf_t *b, const char *fmt, ...)
    __attribute__((format(printf, 2, 3)));
char *eran_buf_take(eran_buf_t *b);

/* Read entire small sysfs/procfs file (trimmed of trailing whitespace/newlines).
 * Returns bytes read (>= 0) on success, -1 on open/read failure. */
int eran_read_trimmed(const char *path, char *out, size_t cap);

/* Read entire arbitrary-size proc/sys file into heap buffer (NUL-terminated).
 * Returns 0 on success, -1 on error. */
int eran_read_file_alloc(const char *path, char **out, size_t *out_len);

/* Read basename of a symlink target (e.g. driver symlink). Returns 0 on success. */
int eran_read_link_name(const char *path, char *out, size_t cap);

/* Case-insensitive ASCII substring search (returns 1 if needle empty or found, else 0). */
int eran_strcasestr(const char *hay, const char *needle);

#endif /* ERAN_UTIL_H */
