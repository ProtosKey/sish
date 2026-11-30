#ifndef SISH_UTILS_FILE_UTILS_H
#define SISH_UTILS_FILE_UTILS_H

#include <stddef.h>

char *read_text(const char *path);
char *link_basename(const char *path);
int write_all(int fd, const void *buf, size_t len);
int write_fmt(int fd, const char *fmt, ...);

#endif
