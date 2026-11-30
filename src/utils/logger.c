#include "utils/logger.h"
#include "utils/file_utils.h"
#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define LOG_BUF_SIZE 1024

#define ANSI_RED "\033[31m"
#define ANSI_YELLOW "\033[33m"
#define ANSI_CYAN "\033[36m"
#define ANSI_RESET "\033[0m"

static void buf_append_vfmt(char *buf, size_t cap, size_t *pos, const char *fmt,
                            va_list args) {
  if (*pos >= cap - 1)
    return;
  int n = vsnprintf(buf + *pos, cap - *pos, fmt, args);
  if (n > 0) {
    size_t avail = cap - *pos - 1;
    *pos += (size_t)n < avail ? (size_t)n : avail;
  }
}

static void buf_append_str(char *buf, size_t cap, size_t *pos, const char *s) {
  if (!s || *pos >= cap - 1)
    return;
  int n = snprintf(buf + *pos, cap - *pos, "%s", s);
  if (n > 0) {
    size_t avail = cap - *pos - 1;
    *pos += (size_t)n < avail ? (size_t)n : avail;
  }
}

static void log_vprint(const char *color, const char *prefix, bool with_errno,
                       int saved_errno, const char *fmt, va_list args) {
  bool is_tty = isatty(STDERR_FILENO);
  char buf[LOG_BUF_SIZE];
  size_t pos = 0;

  if (is_tty)
    buf_append_str(buf, sizeof(buf), &pos, color);
  buf_append_str(buf, sizeof(buf), &pos, prefix);
  buf_append_vfmt(buf, sizeof(buf), &pos, fmt, args);

  if (with_errno) {
    buf_append_str(buf, sizeof(buf), &pos, ": ");
    buf_append_str(buf, sizeof(buf), &pos, strerror(saved_errno));
  }

  if (is_tty)
    buf_append_str(buf, sizeof(buf), &pos, ANSI_RESET);

  buf[pos++] = '\n';
  write_all(STDERR_FILENO, buf, pos);
}

void log_error(const char *fmt, ...) {
  int saved_errno = errno;
  va_list args;
  va_start(args, fmt);
  log_vprint(ANSI_RED, "sish: error: ", false, saved_errno, fmt, args);
  va_end(args);
}

void log_warn(const char *fmt, ...) {
  int saved_errno = errno;
  va_list args;
  va_start(args, fmt);
  log_vprint(ANSI_YELLOW, "sish: warn: ", false, saved_errno, fmt, args);
  va_end(args);
}

void log_info(const char *fmt, ...) {
  int saved_errno = errno;
  va_list args;
  va_start(args, fmt);
  log_vprint(ANSI_CYAN, "sish: ", false, saved_errno, fmt, args);
  va_end(args);
}

void log_errno(const char *fmt, ...) {
  int saved_errno = errno;
  va_list args;
  va_start(args, fmt);
  log_vprint(ANSI_RED, "sish: ", true, saved_errno, fmt, args);
  va_end(args);
}
