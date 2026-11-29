#include "system/path.h"
#include "utils/file_utils.h"
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define SISH_NAME ".sish"
#define START_CAPACITY 8

static path_t paths = {0, 0, NULL};

static void create_sish(const char *filepath) {
  int fd = open(filepath, O_WRONLY | O_CREAT | O_EXCL, 0644);
  if (fd != -1)
    close(fd);
}

static int append_path(const char *new_path) {
  if (!new_path || new_path[0] == '\0' || new_path[0] == '#')
    return 0;

  if (paths.count == paths.capacity) {
    if (paths.capacity == 0) {
      paths.capacity = START_CAPACITY;
      paths.paths = calloc(START_CAPACITY, sizeof(char *));
      if (paths.paths == NULL)
        return -1;
    } else {
      paths.capacity *= 2;
      char **new_paths = realloc(paths.paths, paths.capacity * sizeof(char *));
      if (new_paths == NULL)
        return -1;
      paths.paths = new_paths;
    }
  }

  char *to_add = strdup(new_path);
  if (to_add == NULL)
    return -1;

  paths.paths[paths.count++] = to_add;
  return 0;
}

static int parse_paths(const char *input, const char *delim) {
  if (input == NULL)
    return 0;

  char *to_parse = strdup(input);
  if (!to_parse)
    goto error_exit;

  char *save = NULL;
  char *token = strtok_r(to_parse, delim, &save);
  while (1) {
    if (token == NULL)
      break;
    if (append_path(token) != 0)
      goto error_exit;
    token = strtok_r(NULL, delim, &save);
  }

  free(to_parse);
  return 0;
error_exit:
  free(to_parse);
  return -1;
}

int path_init(void) {
  path_free();
  char *sish_path = NULL;

  if (parse_paths(getenv("PATH"), ":") != 0)
    goto error_exit;
  const char *home = getenv("HOME");
  if (home != NULL) {
    char home_path[PATH_MAX];
    size_t home_len = strlen(home);
    int check = snprintf(
        home_path, sizeof(home_path), "%s%s%s", home,
        (home_len == 0 || home[home_len - 1] != '/') ? "/" : "", SISH_NAME);

    if (check < 0 || (size_t)check >= sizeof(home_path))
      goto error_exit;

    sish_path = read_text(home_path);
    if (sish_path == NULL) {
      if (errno == ENOENT)
        create_sish(home_path);
    } else if (parse_paths(sish_path, "\n") != 0)
      goto error_exit;
  }

  free(sish_path);
  return 0;
error_exit:
  free(sish_path);
  path_free();
  return -1;
}

void path_free(void) {
  for (size_t i = 0; i < paths.count; i++)
    free(paths.paths[i]);
  free(paths.paths);

  paths.count = 0;
  paths.capacity = 0;
  paths.paths = NULL;
}

const path_t *path_get(void) { return &paths; }

static bool is_executable(const char *path) {
  struct stat st;
  if (stat(path, &st) != 0)
    return false;
  if (!S_ISREG(st.st_mode))
    return false;
  return access(path, X_OK) == 0;
}

char *path_resolve(const char *cmd) {
  if (cmd == NULL || cmd[0] == '\0')
    goto error_exit;

  if (strchr(cmd, '/') != NULL)
    return is_executable(cmd) ? strdup(cmd) : NULL;

  for (size_t i = 0; i < paths.count; i++) {
    const char *path = paths.paths[i];
    size_t path_size = strlen(path);

    char buffer[PATH_MAX];
    int check =
        snprintf(buffer, sizeof(buffer), "%s%s%s", path,
                 path_size > 0 && path[path_size - 1] != '/' ? "/" : "", cmd);

    if (check < 0)
      goto error_exit;
    if ((size_t)check >= sizeof(buffer))
      continue;

    if (is_executable(buffer))
      return strdup(buffer);
  }
error_exit:
  return NULL;
}
