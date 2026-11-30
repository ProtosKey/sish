#ifndef SISH_PARSER_LEXER_H
#define SISH_PARSER_LEXER_H

#include <stddef.h>

typedef enum {
  WORD,
  BACKGROUND, // &
  AND,        // &&
  PIPE,       // |
  OR,         // ||
  NEXT,       // ;
  IN,         // <
  OUT,        // >
  APPEND,     // >>
  LPAREN,     // (
  RPAREN,     // )
  END
} token_type_t;

typedef struct {
  token_type_t type;
  char *value;
} token_t;

typedef struct {
  size_t count;
  size_t capacity;
  token_t *tokens;
} token_list_t;

typedef enum {
  LEX_OK = 0,
  LEX_ERR_UNCLOSED_QUOTE = -1,
  LEX_ERR_NOMEM = -2
} lexer_status_t;

lexer_status_t lexer_tokenize(const char *input, token_list_t *out);
void lexer_free(token_list_t *list);
const char *lex_token_name(token_type_t type);

#endif
