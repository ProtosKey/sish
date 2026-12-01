#include "exec/executor.h"
#include "commands/command.h"
#include "parser/parser.h"
#include "system/path.h"
#include "utils/file_utils.h"
#include "utils/logger.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

void exec_init(context_t *context) {
  if (context == NULL)
    return;
  memset(context, 0, sizeof(*context));
  context->next_job_id = 1;
}

void exec_free(context_t *context) {
  if (context == NULL)
    return;
  free(context->jobs);
  memset(context, 0, sizeof(*context));
}

static int wait_for_pid(pid_t pid) {
  int status = 0;
  while (waitpid(pid, &status, 0) == -1) {
    if (errno == EINTR)
      continue;
    log_errno("waitpid");
    return 1;
  }
  if (WIFEXITED(status))
    return WEXITSTATUS(status);
  if (WIFSIGNALED(status))
    return 128 + WTERMSIG(status);
  return 1;
}

static int redirect_fd(const char *file, int flags, int target_fd) {
  int fd = open(file, flags, 0644);
  if (fd == -1) {
    log_errno("%s", file);
    return -1;
  }
  if (dup2(fd, target_fd) == -1) {
    log_errno("dup2");
    close(fd);
    return -1;
  }
  close(fd);
  return 0;
}

static int apply_redirects(const ast_node_t *node) {
  if (node->data.cmd.in_file != NULL &&
      redirect_fd(node->data.cmd.in_file, O_RDONLY, STDIN_FILENO) != 0)
    return -1;

  if (node->data.cmd.out_file != NULL &&
      redirect_fd(node->data.cmd.out_file,
                  O_WRONLY | O_CREAT |
                      (node->data.cmd.append ? O_APPEND : O_TRUNC),
                  STDOUT_FILENO) != 0) {
    return -1;
  }

  return 0;
}

static int apply_one_rlimit(int resource, const char *name,
                            const limit_t *entry) {
  if (!entry->set)
    return 0;

  struct rlimit cur;
  if (getrlimit(resource, &cur) != 0) {
    log_errno("getrlimit(%s)", name);
    return -1;
  }

  struct rlimit next = cur;
  next.rlim_cur = entry->value;
  if (cur.rlim_max != RLIM_INFINITY && next.rlim_cur > cur.rlim_max) {
    log_error("setrlimit(%s): value exceeds hard limit", name);
    return -1;
  }

  if (setrlimit(resource, &next) != 0) {
    log_errno("setrlimit(%s)", name);
    return -1;
  }
  return 0;
}

static int apply_rlimits(const limits_t *limits) {
  if (apply_one_rlimit(RLIMIT_NOFILE, "nofile", &limits->nofile) != 0)
    return -1;
  if (apply_one_rlimit(RLIMIT_FSIZE, "fsize", &limits->fsize) != 0)
    return -1;
  if (apply_one_rlimit(RLIMIT_AS, "as", &limits->as) != 0)
    return -1;
  if (apply_one_rlimit(RLIMIT_STACK, "stack", &limits->stack) != 0)
    return -1;
  return 0;
}

static int exec_builtin(context_t *context, const ast_node_t *node,
                        const command_t *builtin) {
  int saved_in = -1;
  int saved_out = -1;

  if (node->data.cmd.in_file != NULL)
    saved_in = dup(STDIN_FILENO);
  if (node->data.cmd.out_file != NULL)
    saved_out = dup(STDOUT_FILENO);

  int rc = 1;
  if (apply_redirects(node) == 0)
    rc = builtin->execute(context, node->data.cmd.argc, node->data.cmd.argv);

  if (saved_in != -1) {
    dup2(saved_in, STDIN_FILENO);
    close(saved_in);
  }
  if (saved_out != -1) {
    dup2(saved_out, STDOUT_FILENO);
    close(saved_out);
  }
  return rc;
}

static int exec_command(context_t *context, const ast_node_t *node) {
  if (context == NULL || node == NULL)
    return 0;

  if (node->data.cmd.argc == 0 || node->data.cmd.argv == NULL ||
      node->data.cmd.argv[0] == NULL)
    return 0;

  const command_t *check_builtin = command_find(node->data.cmd.argv[0]);
  if (check_builtin != NULL)
    return exec_builtin(context, node, check_builtin);

  fflush(NULL);
  pid_t pid = fork();
  if (pid == -1) {
    log_errno("fork error");
    return 1;
  }

  if (pid == 0) {
    signal(SIGINT, SIG_DFL);
    if (apply_redirects(node) != 0)
      _exit(1);
    if (apply_rlimits(&context->limits) != 0)
      _exit(1);
    char *command = path_resolve(node->data.cmd.argv[0]);
    if (command == NULL) {
      if (strchr(node->data.cmd.argv[0], '/') != NULL) {
        struct stat st;
        if (stat(node->data.cmd.argv[0], &st) == 0) {
          log_error("%s: permission denied or not executable",
                    node->data.cmd.argv[0]);
          _exit(126);
        }
      }
      log_error("%s: command not found", node->data.cmd.argv[0]);
      _exit(127);
    }
    execv(command, node->data.cmd.argv);
    int err = errno;
    log_errno("%s", command);
    free(command);
    _exit((err == ENOENT || err == ENOTDIR) ? 127 : 126);
  }

  return wait_for_pid(pid);
}

static int add_job(context_t *context, pid_t pid) {
  if (context->job_count == context->job_cap) {
    size_t new_cap = context->job_cap == 0 ? 8 : context->job_cap * 2;
    jobs_t *new_jobs = realloc(context->jobs, new_cap * sizeof(jobs_t));
    if (new_jobs == NULL) {
      log_errno("realloc");
      return -1;
    }
    context->jobs = new_jobs;
    context->job_cap = new_cap;
  }

  int id = context->next_job_id++;
  context->jobs[context->job_count++] = (jobs_t){id, pid};
  if (isatty(STDIN_FILENO))
    write_fmt(STDOUT_FILENO, "[%d] %d\n", id, (int)pid);
  return 0;
}

static int exec_commands_background(context_t *context,
                                    const ast_node_t *node) {
  fflush(NULL);
  pid_t pid = fork();
  if (pid == -1) {
    log_errno("fork error");
    return 1;
  }

  if (pid == 0) {
    signal(SIGINT, SIG_DFL);
    int status = exec_ast(context, node->data.unary.child);
    _exit(status);
  }

  add_job(context, pid);
  return 0;
}

static int exec_subshell(context_t *context, const ast_node_t *node) {
  fflush(NULL);
  pid_t pid = fork();
  if (pid == -1) {
    log_errno("fork error");
    return 1;
  }

  if (pid == 0) {
    signal(SIGINT, SIG_DFL);
    int status = exec_ast(context, node->data.unary.child);
    _exit(status);
  }

  return wait_for_pid(pid);
}

static int exec_pipe(context_t *context, const ast_node_t *node) {
  if (node == NULL || node->data.pipe.count == 0 ||
      node->data.pipe.cmds == NULL)
    return 0;

  size_t count = node->data.pipe.count;
  pid_t *pids = calloc(count, sizeof(pid_t));
  if (pids == NULL) {
    log_errno("calloc");
    return 1;
  }

  int prev_read = -1;
  size_t spawned = 0;

  for (size_t i = 0; i < count; i++) {
    int pipefd[2] = {-1, -1};
    bool has_next = (i + 1 < count);

    if (has_next && pipe(pipefd) == -1) {
      log_errno("pipe");
      if (prev_read != -1)
        close(prev_read);
      break;
    }

    fflush(NULL);
    pid_t pid = fork();
    if (pid == -1) {
      log_errno("fork error");
      if (prev_read != -1)
        close(prev_read);
      if (has_next) {
        close(pipefd[0]);
        close(pipefd[1]);
      }
      break;
    }

    if (pid == 0) {
      signal(SIGINT, SIG_DFL);

      if (prev_read != -1) {
        if (dup2(prev_read, STDIN_FILENO) == -1)
          _exit(1);
        close(prev_read);
      }

      if (has_next) {
        close(pipefd[0]);
        if (dup2(pipefd[1], STDOUT_FILENO) == -1)
          _exit(1);
        close(pipefd[1]);
      }

      int status = exec_ast(context, node->data.pipe.cmds[i]);
      _exit(status);
    }

    pids[spawned++] = pid;
    if (prev_read != -1)
      close(prev_read);

    if (has_next) {
      close(pipefd[1]);
      prev_read = pipefd[0];
    } else {
      prev_read = -1;
    }
  }

  int last_rc = 1;
  for (size_t i = 0; i < spawned; i++)
    last_rc = wait_for_pid(pids[i]);

  free(pids);
  return (spawned == count) ? last_rc : 1;
}

int exec_ast(context_t *context, const ast_node_t *node) {
  if (context == NULL || node == NULL)
    return 0;

  int status = 0;
  switch (node->type) {
  case NODE_CMD:
    status = exec_command(context, node);
    break;
  case NODE_AND:
    status = exec_ast(context, node->data.binary.left);
    if (context->should_exit)
      status = context->exit_code;
    else if (status == 0)
      status = exec_ast(context, node->data.binary.right);
    break;
  case NODE_OR:
    status = exec_ast(context, node->data.binary.left);
    if (context->should_exit)
      status = context->exit_code;
    else if (status != 0)
      status = exec_ast(context, node->data.binary.right);
    break;
  case NODE_BG:
    status = exec_commands_background(context, node);
    break;
  case NODE_PIPE:
    status = exec_pipe(context, node);
    break;
  case NODE_NEXT:
    status = exec_ast(context, node->data.binary.left);
    if (context->should_exit)
      status = context->exit_code;
    else
      status = exec_ast(context, node->data.binary.right);
    break;
  case NODE_SUBSHELL:
    status = exec_subshell(context, node);
    break;
  }

  context->last_status = status;
  return status;
}

void exec_background(context_t *context) {
  if (context == NULL)
    return;

  int status = 0;
  pid_t pid;
  while ((pid = waitpid(-1, &status, WNOHANG)) > 0) {
    for (size_t i = 0; i < context->job_count; i++) {
      if (context->jobs[i].pid == pid) {
        if (isatty(STDIN_FILENO))
          write_fmt(STDOUT_FILENO, "[%d] Done %d\n", context->jobs[i].id,
                    (int)pid);
        context->jobs[i] = context->jobs[context->job_count - 1];
        context->job_count--;
        break;
      }
    }
  }
}
