#ifndef SISH_SYSTEM_PATH_H
#define SISH_SYSTEM_PATH_H

#include <stddef.h>

typedef struct {
  size_t count;
  size_t capacity;
  char **paths;
} path_t;

int path_init(void);
void path_free(void);
const path_t *path_get(void);
char *path_resolve(const char *cmd);

#endif
