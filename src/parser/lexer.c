#include "parser/lexer.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#define DEFAULT_BUFFER 16
#define START_CAPACITY 32

static int add_token(token_list_t *out, token_type_t type, char *label) {
  if (out->capacity == out->count) {
    if (out->capacity == 0) {
      out->capacity = START_CAPACITY;
      out->tokens = calloc(START_CAPACITY, sizeof(token_t));
      if (out->tokens == NULL)
        return -1;
    } else {
      out->capacity *= 2;
      token_t *new_tokens =
          realloc(out->tokens, out->capacity * sizeof(token_t));
      if (new_tokens == NULL)
        return -1;
      out->tokens = new_tokens;
    }
  }
  out->tokens[out->count++] = (token_t){type, label};
  return 0;
}

static bool is_delimiter(char c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '&' || c == '|' ||
         c == '>' || c == '<' || c == ';' || c == '(' || c == ')';
}

static lexer_status_t read_word(const char *input, size_t *pos,
                                char **out_word) {
  size_t current_buffer = DEFAULT_BUFFER;
  size_t current_size = 0;
  char *buffer = calloc(current_buffer, sizeof(char));
  if (buffer == NULL)
    return LEX_ERR_NOMEM;

  *out_word = NULL;
  char quote = '\0';
  while (input[*pos] != '\0') {
    char c = input[*pos];

    if (quote == '\0') {
      if (is_delimiter(c))
        break;
      if (c == '\'' || c == '"') {
        quote = c;
        (*pos)++;
        continue;
      }
      if (c == '\\' && input[*pos + 1] != '\0') {
        (*pos)++;
        c = input[*pos];
      }
    } else if (c == quote) {
      quote = '\0';
      (*pos)++;
      continue;
    } else if (quote == '"' && c == '\\' &&
               (input[*pos + 1] == '"' || input[*pos + 1] == '\\')) {
      (*pos)++;
      c = input[*pos];
    }

    if (current_size + 1 >= current_buffer) {
      current_buffer *= 2;
      char *new_buffer = realloc(buffer, current_buffer * sizeof(char));
      if (new_buffer == NULL)
        goto error_memory_exit;
      buffer = new_buffer;
    }

    buffer[current_size++] = c;
    (*pos)++;
  }

  if (quote != '\0') {
    free(buffer);
    return LEX_ERR_UNCLOSED_QUOTE;
  }

  buffer[current_size] = '\0';
  *out_word = buffer;
  return LEX_OK;

error_memory_exit:
  free(buffer);
  return LEX_ERR_NOMEM;
}

lexer_status_t lexer_tokenize(const char *input, token_list_t *out) {
  size_t i = 0;
  while (input[i] != '\0') {
    if (input[i] == ' ' || input[i] == '\t' || input[i] == '\n')
      i++;
    else if (input[i] == '&') {
      i++;
      if (input[i] == '&') {
        i++;
        add_token(out, AND, strdup("&&"));
      } else
        add_token(out, BACKGROUND, strdup("&"));
    } else if (input[i] == '|') {
      i++;
      if (input[i] == '|') {
        i++;
        add_token(out, OR, strdup("||"));
      } else
        add_token(out, PIPE, strdup("|"));
    } else if (input[i] == '>') {
      i++;
      if (input[i] == '>') {
        i++;
        add_token(out, APPEND, strdup(">>"));
      } else
        add_token(out, OUT, strdup(">"));
    } else if (input[i] == '<') {
      i++;
      add_token(out, IN, strdup("<"));
    } else if (input[i] == ';') {
      i++;
      add_token(out, NEXT, strdup(";"));
    } else if (input[i] == '(') {
      i++;
      add_token(out, LPAREN, strdup("("));
    } else if (input[i] == ')') {
      i++;
      add_token(out, RPAREN, strdup(")"));
    } else {
      char *word = NULL;
      lexer_status_t status = read_word(input, &i, &word);
      if (status != LEX_OK) {
        lexer_free(out);
        return status;
      }
      if (add_token(out, WORD, word) != 0) {
        free(word);
        lexer_free(out);
        return LEX_ERR_NOMEM;
      }
    }
  }
  return 1;
}

void lexer_free(token_list_t *list) {
  if (list == NULL)
    return;
  for (size_t i = 0; i < list->count; i++)
    free(list->tokens[i].value);
  free(list->tokens);

  list->count = 0;
  list->capacity = 0;
  list->tokens = NULL;
}

const char *lex_token_name(token_type_t type);
