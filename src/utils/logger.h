#ifndef SISH_UTILS_LOGGER_H
#define SISH_UTILS_LOGGER_H

void log_error(const char *fmt, ...);
void log_warn(const char *fmt, ...);
void log_info(const char *fmt, ...);
void log_errno(const char *fmt, ...);

#endif
