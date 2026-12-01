#ifndef SISH_PARSER_PARSER_H
#define SISH_PARSER_PARSER_H

#include "lexer/lexer.h"
#include <stdbool.h>
#include <stddef.h>

typedef enum {
  NODE_CMD,     // cmd
  NODE_PIPE,    // |
  NODE_AND,     // &&
  NODE_OR,      // ||
  NODE_NEXT,    // ;
  NODE_BG,      // &
  NODE_SUBSHELL // (...)
} ast_node_type_t;

typedef struct ast_node {
  ast_node_type_t type;
  union {
    struct {
      size_t argc;
      size_t capacity;
      char **argv;
      char *in_file;
      char *out_file;
      bool append;
    } cmd;

    struct {
      size_t count;
      size_t capacity;
      struct ast_node **cmds;
    } pipe;

    struct {
      struct ast_node *left;
      struct ast_node *right;
    } binary;

    struct {
      struct ast_node *child;
    } unary;
  } data;
} ast_node_t;

typedef enum {
  PARSE_OK = 0,
  PARSE_EMPTY = 1,
  PARSE_ERR_SYNTAX = -1,
  PARSE_ERR_NOMEM = -2
} parser_status_t;

parser_status_t parser_parse(const token_list_t *tokens, ast_node_t **out_root);
void ast_free(ast_node_t *node);

#endif
