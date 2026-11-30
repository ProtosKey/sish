#include "commands/command.h"
#include "utils/file_utils.h"
#include "utils/logger.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <unistd.h>

static void format_rlim(char *buf, size_t cap, rlim_t val) {
  if (val == RLIM_INFINITY) {
    snprintf(buf, cap, "unlimited");
  } else {
    snprintf(buf, cap, "%llu", (unsigned long long)val);
  }
}

static void print_limit_entry(const char *name, int resource,
                              const limit_t *entry) {
  struct rlimit rl;
  if (getrlimit(resource, &rl) != 0) {
    log_errno("limit: getrlimit(%s)", name);
    return;
  }

  char child_buf[32];
  char soft_buf[32];
  char hard_buf[32];

  if (entry->set)
    snprintf(child_buf, sizeof(child_buf), "%llu",
             (unsigned long long)entry->value);
  else
    snprintf(child_buf, sizeof(child_buf), "inherit");

  format_rlim(soft_buf, sizeof(soft_buf), rl.rlim_cur);
  format_rlim(hard_buf, sizeof(hard_buf), rl.rlim_max);

  write_fmt(STDOUT_FILENO, "%-8s child=%-10s soft=%-12s hard=%s\n", name,
            child_buf, soft_buf, hard_buf);
}

static limit_t *find_limit_field(limits_t *limits, const char *name) {
  if (strcmp(name, "nofile") == 0)
    return &limits->nofile;
  if (strcmp(name, "fsize") == 0)
    return &limits->fsize;
  if (strcmp(name, "as") == 0)
    return &limits->as;
  if (strcmp(name, "stack") == 0)
    return &limits->stack;
  return NULL;
}

static int limit_exec(context_t *context, size_t argc, char **argv) {
  if (argc == 1 || (argc == 2 && strcmp(argv[1], "show") == 0)) {
    print_limit_entry("nofile", RLIMIT_NOFILE, &context->limits.nofile);
    print_limit_entry("fsize", RLIMIT_FSIZE, &context->limits.fsize);
    print_limit_entry("as", RLIMIT_AS, &context->limits.as);
    print_limit_entry("stack", RLIMIT_STACK, &context->limits.stack);
    return 0;
  }

  if (argc == 2 && strcmp(argv[1], "reset") == 0) {
    memset(&context->limits, 0, sizeof(context->limits));
    return 0;
  }

  if (argc != 3) {
    log_error("limit: usage: limit [show | reset | <nofile|fsize|as|stack> <value|reset>]");
    return 1;
  }

  limit_t *target = find_limit_field(&context->limits, argv[1]);
  if (target == NULL) {
    log_error("limit: unknown resource '%s'", argv[1]);
    return 1;
  }

  if (strcmp(argv[2], "reset") == 0) {
    target->set = false;
    target->value = 0;
    return 0;
  }

  errno = 0;
  char *end = NULL;
  unsigned long long val = strtoull(argv[2], &end, 10);
  if (errno != 0 || argv[2][0] == '\0' || argv[2][0] == '-' || *end != '\0') {
    log_error("limit: invalid value '%s'", argv[2]);
    return 1;
  }

  target->set = true;
  target->value = (rlim_t)val;
  return 0;
}

const command_t CMD_LIMIT = {
    .name = "limit",
    .execute = limit_exec,
};
