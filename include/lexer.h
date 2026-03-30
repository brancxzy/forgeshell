/*
 * lexer.h — shell input tokenizer
 *
 * Breaks raw input into tokens: words, operators, redirections.
 * Handles single quotes, double quotes, backslash escaping,
 * environment variable expansion ($VAR, ${VAR}), and tilde expansion (~).
 */

#ifndef FORGESHELL_LEXER_H
#define FORGESHELL_LEXER_H

#include "common.h"

typedef enum {
    TOK_WORD,         /* a plain word / argument              */
    TOK_PIPE,         /* |                                    */
    TOK_AND,          /* &&                                   */
    TOK_OR,           /* ||                                   */
    TOK_SEMICOLON,    /* ;                                    */
    TOK_BG,           /* &                                    */
    TOK_REDIR_IN,     /* <                                    */
    TOK_REDIR_OUT,    /* >                                    */
    TOK_REDIR_APPEND, /* >>                                   */
    TOK_HEREDOC,      /* <<                                   */
    TOK_REDIR_ERR,    /* 2>                                   */
    TOK_REDIR_ERR_APP,/* 2>>                                  */
    TOK_REDIR_BOTH,   /* &>  or  2>&1                         */
    TOK_LPAREN,       /* (                                    */
    TOK_RPAREN,       /* )                                    */
    TOK_NEWLINE,      /* end of input                         */
    TOK_EOF,
} token_type_t;

typedef struct {
    token_type_t  type;
    char         *value;    /* heap-allocated, caller frees via token_free */
} token_t;

typedef struct {
    token_t  *tokens;
    int       count;
    int       capacity;
} token_list_t;

void         token_list_init(token_list_t *tl);
void         token_list_free(token_list_t *tl);
sh_result_t  tokenize(const char *input, token_list_t *out);

#endif /* FORGESHELL_LEXER_H */
