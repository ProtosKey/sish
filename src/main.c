#include "exec/executor.h"
#include "lexer/lexer.h"
#include "parser/parser.h"
#include "system/path.h"
#include "utils/file_utils.h"
#include "utils/logger.h"
#include <dirent.h>
#include <limits.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <readline/history.h>
#include <readline/readline.h>

static const char *BUILTIN_NAMES[] = {"cd", "exit", "jobs", "limit"};

static char *command_generator(const char *text, int state) {
  static size_t builtin_idx;
  static size_t dir_idx;
  static DIR *dir;
  static size_t text_len;

  if (state == 0) {
    builtin_idx = 0;
    dir_idx = 0;
    if (dir != NULL) {
      closedir(dir);
      dir = NULL;
    }
    text_len = strlen(text);
  }

  size_t builtin_count = sizeof(BUILTIN_NAMES) / sizeof(BUILTIN_NAMES[0]);
  while (builtin_idx < builtin_count) {
    const char *name = BUILTIN_NAMES[builtin_idx++];
    if (strncmp(name, text, text_len) == 0)
      return strdup(name);
  }

  const path_t *paths = path_get();
  while (dir_idx < paths->count) {
    if (dir == NULL) {
      dir = opendir(paths->paths[dir_idx]);
      if (dir == NULL) {
        dir_idx++;
        continue;
      }
    }

    struct dirent *ent = readdir(dir);
    if (ent == NULL) {
      closedir(dir);
      dir = NULL;
      dir_idx++;
      continue;
    }

    if (ent->d_name[0] == '.' && text[0] != '.')
      continue;
    if (strncmp(ent->d_name, text, text_len) == 0)
      return strdup(ent->d_name);
  }

  return NULL;
}

static char **sish_completion(const char *text, int start, int end) {
  (void)end;
  if (start == 0 && strchr(text, '/') == NULL)
    return rl_completion_matches(text, command_generator);
  return NULL;
}

#define HOST_SIZE 512

static void format_prompt(char *buf, size_t cap, int last_status) {
  const char *user = getenv("USER");
  if (user == NULL || user[0] == '\0')
    user = "user";

  char host[HOST_SIZE];
  if (gethostname(host, sizeof(host)) != 0)
    snprintf(host, sizeof(host), "pc");
  host[sizeof(host) - 1] = '\0';

  char cwd[PATH_MAX];
  const char *dir = getcwd(cwd, sizeof(cwd));
  if (dir == NULL)
    dir = "?";

  if (isatty(STDOUT_FILENO)) {
    const char *green = "\001\033[32m\002";
    const char *white = "\001\033[97m\002";
    const char *cyan = "\001\033[36m\002";
    const char *reset = "\001\033[0m\002";
    const char *st_color = (last_status == 0) ? green : "\001\033[31m\002";

    snprintf(buf, cap, "%s%s%s@%s%s%s %s (%s%d%s)> ", green, user, white, cyan,
             host, reset, dir, st_color, last_status, reset);
  } else {
    snprintf(buf, cap, "%s@%s %s (%d)> ", user, host, dir, last_status);
  }
}

static void run_line(context_t *ctx, const char *line) {
  token_list_t tokens;
  lexer_status_t lex_st = lexer_tokenize(line, &tokens);
  if (lex_st != LEX_OK) {
    if (lex_st == LEX_ERR_UNCLOSED_QUOTE)
      log_error("syntax error: unclosed quote");
    else
      log_error("lexer: out of memory");
    ctx->last_status = 2;
    return;
  }

  ast_node_t *root = NULL;
  parser_status_t parse_st = parser_parse(&tokens, &root);
  lexer_free(&tokens);

  if (parse_st == PARSE_EMPTY)
    return;

  if (parse_st != PARSE_OK) {
    if (parse_st == PARSE_ERR_SYNTAX)
      log_error("syntax error");
    else
      log_error("parser: out of memory");
    ctx->last_status = 2;
    return;
  }

  exec_ast(ctx, root);
  ast_free(root);
  exec_background(ctx);
}

#define DEFAULT_LINE 512

int main(void) {
  signal(SIGINT, SIG_IGN);
  signal(SIGQUIT, SIG_IGN);

  if (path_init() != 0) {
    log_error("failed to initialize PATH");
    return 1;
  }

  context_t ctx;
  exec_init(&ctx);

  bool interactive = isatty(STDIN_FILENO);
  if (interactive)
    rl_attempted_completion_function = sish_completion;

  char *line = NULL;
  size_t cap = 0;

  while (!ctx.should_exit) {
    exec_background(&ctx);

    if (interactive) {
      char prompt[PATH_MAX + DEFAULT_LINE];
      format_prompt(prompt, sizeof(prompt), ctx.last_status);
      char *rl_line = readline(prompt);
      if (rl_line == NULL) {
        write_all(STDOUT_FILENO, "\n", 1);
        break;
      }
      if (rl_line[0] != '\0')
        add_history(rl_line);
      run_line(&ctx, rl_line);
      free(rl_line);
    } else {
      ssize_t nread = getline(&line, &cap, stdin);
      if (nread == -1)
        break;
      run_line(&ctx, line);
    }
  }

  free(line);
  if (interactive)
    rl_clear_history();

  int exit_code = ctx.should_exit ? ctx.exit_code : ctx.last_status;
  exec_free(&ctx);
  path_free();
  return exit_code;
}
