#include "commands/command.h"
#include "utils/logger.h"
#include <errno.h>
#include <stdlib.h>

static int exit_exec(context_t *context, size_t argc, char **argv) {
  if (argc > 2) {
    log_error("exit: usage: exit [code]");
    return 1;
  }

  context->should_exit = true;
  if (argc == 1) {
    context->exit_code = context->last_status;
  } else {
    errno = 0;
    char *end = NULL;
    long code = strtol(argv[1], &end, 10);
    if (errno != 0 || argv[1][0] == '\0' || *end != '\0') {
      log_error("exit: %s: invalid integer", argv[1]);
      context->exit_code = 2;
      return 2;
    }
    context->exit_code = (int)(code & 0xFF);
  }
  return context->exit_code;
}

const command_t CMD_EXIT = {
    .name = "exit",
    .execute = exit_exec,
};
