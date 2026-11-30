#ifndef SISH_COMMANDS_COMMAND_H
#define SISH_COMMANDS_COMMAND_H

#include "exec/executor.h"

typedef struct {
  const char *name;
  int (*execute)(context_t *context, size_t argc, char **argv);
} command_t;

const command_t *command_find(const char *name);

#endif
