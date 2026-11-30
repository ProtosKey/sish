#include "commands/command.h"
#include "utils/file_utils.h"
#include "utils/logger.h"
#include <unistd.h>

static int jobs_exec(context_t *context, size_t argc, char **argv) {
  (void)argv;

  if (argc > 1) {
    log_error("jobs: usage: jobs");
    return 1;
  }

  for (size_t i = 0; i < context->job_count; i++) {
    write_fmt(STDOUT_FILENO, "[%d] Running %d\n", context->jobs[i].id,
              (int)context->jobs[i].pid);
  }
  return 0;
}

const command_t CMD_JOBS = {
    .name = "jobs",
    .execute = jobs_exec,
};
