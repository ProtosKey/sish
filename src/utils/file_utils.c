#include "utils/file_utils.h"
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define READ_CHUNK 256

char *read_text(const char *path) {
  char *buffer = NULL;
  int fd = open(path, O_RDONLY);
  if (fd == -1) {
    goto error_exit;
  }

  size_t capacity = READ_CHUNK;
  buffer = malloc(capacity * sizeof(char));
  if (buffer == NULL) {
    goto error_exit;
  }

  size_t total_bytes = 0;
  ssize_t bytes_read = 0;
  while (1) {
    if (capacity - total_bytes <= 1) {
      capacity *= 2;
      char *new_buffer = realloc(buffer, capacity * sizeof(char));
      if (new_buffer == NULL) {
        goto error_exit;
      }
      buffer = new_buffer;
    }

    bytes_read = read(fd, buffer + total_bytes, capacity - total_bytes - 1);
    if (bytes_read == 0) {
      break;
    }
    if (bytes_read == -1) {
      if (errno == EINTR) {
        continue;
      }
      goto error_exit;
    }
    total_bytes += bytes_read;
  }

  close(fd);
  buffer[total_bytes] = '\0';
  if (total_bytes > 0 && buffer[total_bytes - 1] == '\n') {
    buffer[total_bytes - 1] = '\0';
  }

  return buffer;
error_exit:
  if (fd != -1)
    close(fd);
  free(buffer);
  return NULL;
}

char *link_basename(const char *path) {
  char target[PATH_MAX];
  ssize_t len = readlink(path, target, sizeof(target) - 1);
  if (len <= 0) {
    return NULL;
  }
  target[len] = '\0';

  const char *slash = strrchr(target, '/');
  return strdup(slash ? slash + 1 : target);
}

int write_all(int fd, const void *buffer, size_t size) {
  if (size == 0) {
    return 0;
  }
  if (!buffer) {
    errno = EINVAL;
    return -1;
  }

  const char *ptr = (const char *)buffer;
  size_t total_bytes = 0;
  ssize_t bytes_write = 0;
  while (1) {
    if (total_bytes >= size)
      break;

    bytes_write = write(fd, ptr + total_bytes, size - total_bytes);
    if (bytes_write == 0)
      return -1;
    if (bytes_write == -1) {
      if (errno == EINTR)
        continue;
      return -1;
    }
    total_bytes += (size_t)bytes_write;
  }

  return 0;
}

int write_fmt(int fd, const char *fmt, ...) {
  char buf[1024];
  va_list args;
  va_start(args, fmt);
  int n = vsnprintf(buf, sizeof(buf), fmt, args);
  va_end(args);

  if (n < 0)
    return -1;
  size_t len = (size_t)n < sizeof(buf) ? (size_t)n : sizeof(buf) - 1;
  return write_all(fd, buf, len);
}
