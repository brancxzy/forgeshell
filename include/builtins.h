/*
 * builtins.h — built-in shell commands
 *
 * Built-in commands execute within the shell process (no fork):
 *   cd, pwd, exit, export, unset, alias, unalias, history,
 *   jobs, fg, bg, help, echo, type
 */

#ifndef FORGESHELL_BUILTINS_H
#define FORGESHELL_BUILTINS_H

#include "parser.h"
#include "jobs.h"

/* Check if a command name is a builtin. */
bool is_builtin(const char *name);

/* Execute a builtin command. Returns exit status (0 = success). */
int exec_builtin(const command_t *cmd, job_list_t *jobs);

/* ─── Alias support ─────────────────────────────────────────────────────── */

typedef struct {
    char name[MAX_ALIAS_NAME];
    char value[MAX_ALIAS_VALUE];
} alias_t;

typedef struct {
    alias_t  entries[MAX_ALIAS_COUNT];
    int      count;
} alias_table_t;

extern alias_table_t g_aliases;

void         alias_init(alias_table_t *at);
const char  *alias_lookup(const alias_table_t *at, const char *name);
void         alias_set(alias_table_t *at, const char *name, const char *value);
void         alias_unset(alias_table_t *at, const char *name);

/* ─── History ───────────────────────────────────────────────────────────── */

typedef struct {
    char *entries[MAX_HISTORY];
    int   count;
    int   start;    /* ring buffer start index */
} history_t;

extern history_t g_history;

void  history_init(history_t *h);
void  history_free(history_t *h);
void  history_add(history_t *h, const char *line);
void  history_print(const history_t *h);
int   history_count(const history_t *h);

#endif /* FORGESHELL_BUILTINS_H */
