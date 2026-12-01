#include "commands/command.h"
#include "utils/logger.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static int cd_exec(context_t *context, size_t argc, char **argv) {
  (void)context;

  if (argc > 2) {
    log_error("cd: usage: cd [path]");
    return 1;
  }

  const char *target = NULL;
  if (argc == 1) {
    target = getenv("HOME");
    if (target == NULL) {
      log_error("cd: home not set");
      return 1;
    }
  } else
    target = argv[1];

  char buffer[PATH_MAX];
  if (target[0] == '~' && (target[1] == '\0' || target[1] == '/')) {
    const char *home = getenv("HOME");
    if (home == NULL) {
      log_error("cd: home not set");
      return 1;
    }
    int n = snprintf(buffer, sizeof(buffer), "%s%s", home, target + 1);
    if (n < 0 || (size_t)n >= sizeof(buffer)) {
      log_error("cd: path too long");
      return 1;
    }
    target = buffer;
  }

  if (chdir(target) != 0) {
    log_errno("cd: %s", target);
    return 1;
  }

  return 0;
}

const command_t CMD_CD = {
    .name = "cd",
    .execute = cd_exec,
};
