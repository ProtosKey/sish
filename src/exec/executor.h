#ifndef SISH_EXEC_EXECUTOR_H
#define SISH_EXEC_EXECUTOR_H

#include "parser/parser.h"
#include <stdbool.h>
#include <stddef.h>
#include <sys/resource.h>
#include <sys/types.h>

typedef struct {
  bool set;
  rlim_t value;
} limit_t;

typedef struct {
  limit_t nofile;
  limit_t fsize;
  limit_t as;
  limit_t stack;
} limits_t;

typedef struct {
  int id;
  pid_t pid;
} jobs_t;

typedef struct {
  bool should_exit;
  int exit_code;
  int last_status;
  limits_t limits;
  jobs_t *jobs;
  size_t job_count;
  size_t job_cap;
  int next_job_id;
} context_t;

void exec_init(context_t *context);
void exec_free(context_t *context);
int exec_ast(context_t *context, const ast_node_t *node);
void exec_background(context_t *context);

#endif
