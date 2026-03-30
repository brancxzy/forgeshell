/*
 * parser.h — shell command parser
 *
 * Builds a command pipeline from tokens:
 *   cmd1 arg1 arg2 | cmd2 | cmd3 > outfile 2>&1 &
 *
 * Supports:
 *   - Simple commands with arguments
 *   - Pipelines (cmd1 | cmd2 | cmd3)
 *   - I/O redirection (<, >, >>, 2>, 2>>, &>)
 *   - Background execution (&)
 *   - Command lists (;, &&, ||)
 */

#ifndef FORGESHELL_PARSER_H
#define FORGESHELL_PARSER_H

#include "lexer.h"

/* ─── I/O Redirection ───────────────────────────────────────────────────── */

typedef enum {
    REDIR_NONE,
    REDIR_IN,          /* < file        */
    REDIR_OUT,         /* > file        */
    REDIR_APPEND,      /* >> file       */
    REDIR_ERR,         /* 2> file       */
    REDIR_ERR_APPEND,  /* 2>> file      */
    REDIR_BOTH,        /* &> file       */
} redir_type_t;

typedef struct {
    redir_type_t type;
    char        *filename;   /* heap-allocated */
} redir_t;

#define MAX_REDIRECTS  8

/* ─── Command ───────────────────────────────────────────────────────────── */

typedef struct {
    char  *args[MAX_ARGS];     /* NULL-terminated argument list     */
    int    argc;
    redir_t redirects[MAX_REDIRECTS];
    int    num_redirects;
} command_t;

/* ─── Pipeline ──────────────────────────────────────────────────────────── */

typedef struct {
    command_t  commands[MAX_PIPES + 1];
    int        num_commands;
    bool       background;       /* ends with &  */
} pipeline_t;

/* ─── Command list connector ────────────────────────────────────────────── */

typedef enum {
    CONN_NONE,      /* first / only pipeline     */
    CONN_SEMI,      /* ;   unconditional         */
    CONN_AND,       /* &&  run if previous ok    */
    CONN_OR,        /* ||  run if previous fail  */
} connector_t;

/* ─── Command list (sequence of pipelines) ──────────────────────────────── */

#define MAX_PIPELINES  16

typedef struct {
    pipeline_t  pipelines[MAX_PIPELINES];
    connector_t connectors[MAX_PIPELINES];  /* connectors[0] is CONN_NONE */
    int         num_pipelines;
} command_list_t;

/* ─── Parser API ────────────────────────────────────────────────────────── */

sh_result_t parse(const token_list_t *tokens, command_list_t *out);
void        command_list_free(command_list_t *cl);
void        command_list_print(const command_list_t *cl);  /* debug */

#endif /* FORGESHELL_PARSER_H */
