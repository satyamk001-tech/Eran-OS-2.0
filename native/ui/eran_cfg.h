#ifndef ERAN_CFG_H
#define ERAN_CFG_H

#include <stddef.h>

/* Read/write INI key under [General] in $HOME/.config/Eran/Desktop.conf */
int eran_cfg_get(const char *key, char *out, size_t cap, const char *def_val);
int eran_cfg_set(const char *key, const char *val);
int eran_cfg_path(char *out, size_t cap);

#endif /* ERAN_CFG_H */
