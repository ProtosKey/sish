#include "parser/parser.h"
#include "lexer/lexer.h"
#include <stdlib.h>
#include <string.h>

#define BUFFER_SIZE 16

static parser_status_t parse_redirect(const token_list_t *tokens, size_t *i,
                                      char **target_file) {
  if (++(*i) >= tokens->count || tokens->tokens[*i].type != WORD)
    return PARSE_ERR_SYNTAX;

  char *copy = strdup(tokens->tokens[*i].value);
  if (copy == NULL)
    return PARSE_ERR_NOMEM;

  free(*target_file);
  *target_file = copy;
  return PARSE_OK;
}

static parser_status_t parse_command(const token_list_t *tokens, size_t *i,
                                     ast_node_t **out_node) {
  parser_status_t status = PARSE_OK;
  ast_node_t *node = calloc(1, sizeof(ast_node_t));
  if (node == NULL)
    return PARSE_ERR_NOMEM;

  node->type = NODE_CMD;
  *out_node = NULL;

  while (*i < tokens->count) {
    if (tokens->tokens[*i].type == IN) {
      if ((status = parse_redirect(tokens, i, &node->data.cmd.in_file)) !=
          PARSE_OK)
        goto error_exit;
    } else if (tokens->tokens[*i].type == OUT) {
      if ((status = parse_redirect(tokens, i, &node->data.cmd.out_file)) !=
          PARSE_OK)
        goto error_exit;
      node->data.cmd.append = false;
    } else if (tokens->tokens[*i].type == APPEND) {
      if ((status = parse_redirect(tokens, i, &node->data.cmd.out_file)) !=
          PARSE_OK)
        goto error_exit;
      node->data.cmd.append = true;
    } else if (tokens->tokens[*i].type == WORD) {
      if (node->data.cmd.argc + 1 >= node->data.cmd.capacity) {
        node->data.cmd.capacity = node->data.cmd.capacity == 0
                                      ? BUFFER_SIZE
                                      : node->data.cmd.capacity * 2;
        char **new_argv = realloc(node->data.cmd.argv,
                                  node->data.cmd.capacity * sizeof(char *));
        if (new_argv == NULL) {
          status = PARSE_ERR_NOMEM;
          goto error_exit;
        }
        node->data.cmd.argv = new_argv;
      }

      char *arg = strdup(tokens->tokens[*i].value);
      if (arg == NULL) {
        status = PARSE_ERR_NOMEM;
        goto error_exit;
      }
      node->data.cmd.argv[node->data.cmd.argc++] = arg;
      node->data.cmd.argv[node->data.cmd.argc] = NULL;
    } else {
      break;
    }
    (*i)++;
  }

  if (node->data.cmd.argc == 0) {
    status = PARSE_ERR_SYNTAX;
    goto error_exit;
  }

  *out_node = node;
  return status;
error_exit:
  ast_free(node);
  return status;
}

static parser_status_t parse_background_next(const token_list_t *tokens,
                                             size_t *i, ast_node_t **out_node);

static parser_status_t parse_unit(const token_list_t *tokens, size_t *i,
                                  ast_node_t **out_node) {
  parser_status_t status = PARSE_OK;
  *out_node = NULL;
  if (*i >= tokens->count) {
    status = PARSE_ERR_SYNTAX;
    goto error_exit;
  }

  if (tokens->tokens[*i].type == LPAREN) {
    if (++(*i) >= tokens->count || tokens->tokens[*i].type == RPAREN) {
      status = PARSE_ERR_SYNTAX;
      goto error_exit;
    }

    ast_node_t *sub = NULL;
    status = parse_background_next(tokens, i, &sub);
    if (status != PARSE_OK)
      goto error_exit;

    if (*i >= tokens->count || tokens->tokens[*i].type != RPAREN) {
      ast_free(sub);
      status = PARSE_ERR_SYNTAX;
      goto error_exit;
    }
    (*i)++;

    ast_node_t *node = calloc(1, sizeof(ast_node_t));
    if (node == NULL) {
      ast_free(sub);
      status = PARSE_ERR_NOMEM;
      goto error_exit;
    }
    node->type = NODE_SUBSHELL;
    node->data.unary.child = sub;
    *out_node = node;
    return status;
  error_exit:
    return status;
  }

  return parse_command(tokens, i, out_node);
}

#define PIPE_CAPACITY 4

static int pipe_add_cmd(ast_node_t *pipe_node, ast_node_t *cmd) {
  if (pipe_node->data.pipe.count == pipe_node->data.pipe.capacity) {
    size_t new_cap = pipe_node->data.pipe.capacity == 0
                         ? PIPE_CAPACITY
                         : pipe_node->data.pipe.capacity * 2;
    ast_node_t **new_cmds =
        realloc(pipe_node->data.pipe.cmds, new_cap * sizeof(ast_node_t *));
    if (new_cmds == NULL)
      return -1;
    pipe_node->data.pipe.cmds = new_cmds;
    pipe_node->data.pipe.capacity = new_cap;
  }
  pipe_node->data.pipe.cmds[pipe_node->data.pipe.count++] = cmd;
  return 0;
}

static parser_status_t parse_pipe(const token_list_t *tokens, size_t *i,
                                  ast_node_t **out_node) {
  *out_node = NULL;

  ast_node_t *first = NULL;
  parser_status_t status = parse_unit(tokens, i, &first);
  if (status != PARSE_OK)
    return status;

  if (*i >= tokens->count || tokens->tokens[*i].type != PIPE) {
    *out_node = first;
    return PARSE_OK;
  }

  ast_node_t *pipe_node = calloc(1, sizeof(ast_node_t));
  if (pipe_node == NULL) {
    ast_free(first);
    return PARSE_ERR_NOMEM;
  }
  pipe_node->type = NODE_PIPE;

  if (pipe_add_cmd(pipe_node, first) != 0) {
    ast_free(first);
    ast_free(pipe_node);
    return PARSE_ERR_NOMEM;
  }

  while (*i < tokens->count && tokens->tokens[*i].type == PIPE) {
    (*i)++;
    ast_node_t *next = NULL;
    status = parse_unit(tokens, i, &next);
    if (status != PARSE_OK) {
      ast_free(pipe_node);
      return status;
    }
    if (pipe_add_cmd(pipe_node, next) != 0) {
      ast_free(next);
      ast_free(pipe_node);
      return PARSE_ERR_NOMEM;
    }
  }

  *out_node = pipe_node;
  return PARSE_OK;
}

static parser_status_t parse_and_or(const token_list_t *tokens, size_t *i,
                                    ast_node_t **out_node) {
  *out_node = NULL;
  ast_node_t *left = NULL;
  parser_status_t status = parse_pipe(tokens, i, &left);
  if (status != PARSE_OK)
    return status;

  while (*i < tokens->count &&
         (tokens->tokens[*i].type == AND || tokens->tokens[*i].type == OR)) {
    ast_node_type_t op = tokens->tokens[*i].type == AND ? NODE_AND : NODE_OR;
    (*i)++;

    ast_node_t *right = NULL;
    status = parse_pipe(tokens, i, &right);
    if (status != PARSE_OK) {
      ast_free(left);
      return status;
    }

    ast_node_t *node = calloc(1, sizeof(ast_node_t));
    if (node == NULL) {
      ast_free(left);
      ast_free(right);
      return PARSE_ERR_NOMEM;
    }
    node->type = op;
    node->data.binary.left = left;
    node->data.binary.right = right;
    left = node;
  }

  *out_node = left;
  return PARSE_OK;
}

static parser_status_t parse_background_next(const token_list_t *tokens,
                                             size_t *i, ast_node_t **out_node) {
  *out_node = NULL;

  ast_node_t *left = NULL;
  parser_status_t status = parse_and_or(tokens, i, &left);
  if (status != PARSE_OK)
    return status;

  while (*i < tokens->count && (tokens->tokens[*i].type == NEXT ||
                                tokens->tokens[*i].type == BACKGROUND)) {
    token_type_t op = tokens->tokens[*i].type;
    (*i)++;

    if (op == BACKGROUND) {
      ast_node_t *bg = calloc(1, sizeof(ast_node_t));
      if (bg == NULL) {
        ast_free(left);
        return PARSE_ERR_NOMEM;
      }
      bg->type = NODE_BG;
      bg->data.unary.child = left;
      left = bg;
    }

    if (*i >= tokens->count || tokens->tokens[*i].type == END ||
        tokens->tokens[*i].type == RPAREN) {
      break;
    }

    ast_node_t *right = NULL;
    status = parse_and_or(tokens, i, &right);
    if (status != PARSE_OK) {
      ast_free(left);
      return status;
    }

    ast_node_t *seq = calloc(1, sizeof(ast_node_t));
    if (seq == NULL) {
      ast_free(left);
      ast_free(right);
      return PARSE_ERR_NOMEM;
    }
    seq->type = NODE_NEXT;
    seq->data.binary.left = left;
    seq->data.binary.right = right;
    left = seq;
  }

  *out_node = left;
  return PARSE_OK;
}

parser_status_t parser_parse(const token_list_t *tokens,
                             ast_node_t **out_root) {
  if (out_root == NULL)
    return PARSE_ERR_SYNTAX;
  *out_root = NULL;

  if (tokens == NULL || tokens->count == 0 || tokens->tokens[0].type == END) {
    return PARSE_EMPTY;
  }

  size_t i = 0;
  parser_status_t status = parse_background_next(tokens, &i, out_root);
  if (status != PARSE_OK)
    return status;

  if (i >= tokens->count || tokens->tokens[i].type != END) {
    ast_free(*out_root);
    *out_root = NULL;
    return PARSE_ERR_SYNTAX;
  }

  return PARSE_OK;
}

void ast_free(ast_node_t *node) {
  if (node == NULL)
    return;

  switch (node->type) {
  case NODE_CMD:
    for (size_t i = 0; i < node->data.cmd.argc; i++)
      free(node->data.cmd.argv[i]);
    free(node->data.cmd.argv);
    free(node->data.cmd.in_file);
    free(node->data.cmd.out_file);
    break;
  case NODE_PIPE:
    for (size_t i = 0; i < node->data.pipe.count; i++)
      ast_free(node->data.pipe.cmds[i]);
    free(node->data.pipe.cmds);
    break;
  case NODE_AND:
  case NODE_OR:
  case NODE_NEXT:
    ast_free(node->data.binary.left);
    ast_free(node->data.binary.right);
    break;
  case NODE_BG:
  case NODE_SUBSHELL:
    ast_free(node->data.unary.child);
    break;
  }
  free(node);
}
