#include "commands/command.h"
#include <string.h>

extern const command_t CMD_CD;
extern const command_t CMD_EXIT;
extern const command_t CMD_JOBS;
extern const command_t CMD_LIMIT;

static const command_t *COMMANDS[] = {
    &CMD_CD,
    &CMD_EXIT,
    &CMD_JOBS,
    &CMD_LIMIT,
};

const command_t *command_find(const char *name) {
  if (name == NULL)
    return NULL;

  size_t count = sizeof(COMMANDS) / sizeof(COMMANDS[0]);
  for (size_t i = 0; i < count; i++) {
    if (strcmp(name, COMMANDS[i]->name) == 0)
      return COMMANDS[i];
  }
  return NULL;
}
