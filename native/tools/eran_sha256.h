#ifndef ERAN_SHA256_H
#define ERAN_SHA256_H

#include <stddef.h>

/* Compute lowercase hex SHA-256 of bytes [data, data+len). hex_out must be >= 65 bytes. */
void eran_sha256_bytes(const void *data, size_t len, char hex_out[65]);

/* Compute lowercase hex SHA-256 of file at path. Returns 0 on success, -1 on I/O error. */
int eran_sha256_file(const char *path, char hex_out[65]);

/* Ensure directory hierarchy exists (mkdir -p semantics). Returns 0 on success. */
int eran_mkdir_p(const char *path, unsigned mode);

/* Spawn argv cleanly via fork/execvp and wait. Returns exit status (0 on success), -1 on spawn fail. */
int eran_spawn_wait(char *const argv[]);

#endif /* ERAN_SHA256_H */
