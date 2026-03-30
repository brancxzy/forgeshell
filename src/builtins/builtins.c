/*
 * builtins.c — built-in shell commands
 *
 * Commands that run in the shell process itself:
 *   cd, pwd, exit, export, unset, alias, unalias,
 *   history, jobs, fg, bg, help, echo, type
 */

#include <ctype.h>
#include <limits.h>
#include "builtins.h"

extern int g_last_status;

/* ─── Alias table ───────────────────────────────────────────────────────── */

alias_table_t g_aliases;

void alias_init(alias_table_t *at) {
    memset(at, 0, sizeof(alias_table_t));
}

const char *alias_lookup(const alias_table_t *at, const char *name) {
    for (int i = 0; i < at->count; i++) {
        if (strcmp(at->entries[i].name, name) == 0)
            return at->entries[i].value;
    }
    return NULL;
}

void alias_set(alias_table_t *at, const char *name, const char *value) {
    /* Update existing */
    for (int i = 0; i < at->count; i++) {
        if (strcmp(at->entries[i].name, name) == 0) {
            strncpy(at->entries[i].value, value, MAX_ALIAS_VALUE - 1);
            return;
        }
    }
    /* Add new */
    if (at->count < MAX_ALIAS_COUNT) {
        strncpy(at->entries[at->count].name, name, MAX_ALIAS_NAME - 1);
        strncpy(at->entries[at->count].value, value, MAX_ALIAS_VALUE - 1);
        at->count++;
    }
}

void alias_unset(alias_table_t *at, const char *name) {
    for (int i = 0; i < at->count; i++) {
        if (strcmp(at->entries[i].name, name) == 0) {
            at->entries[i] = at->entries[at->count - 1];
            at->count--;
            return;
        }
    }
}

/* ─── History ───────────────────────────────────────────────────────────── */

history_t g_history;

void history_init(history_t *h) {
    memset(h, 0, sizeof(history_t));
}

void history_free(history_t *h) {
    for (int i = 0; i < MAX_HISTORY; i++) {
        free(h->entries[i]);
        h->entries[i] = NULL;
    }
}

void history_add(history_t *h, const char *line) {
    /* Skip empty lines and duplicates of last entry */
    if (!line || !line[0]) return;
    if (h->count > 0) {
        int last = (h->start + h->count - 1) % MAX_HISTORY;
        if (h->entries[last] && strcmp(h->entries[last], line) == 0)
            return;
    }

    if (h->count < MAX_HISTORY) {
        int idx = (h->start + h->count) % MAX_HISTORY;
        h->entries[idx] = strdup(line);
        h->count++;
    } else {
        /* Overwrite oldest */
        free(h->entries[h->start]);
        h->entries[h->start] = strdup(line);
        h->start = (h->start + 1) % MAX_HISTORY;
    }
}

void history_print(const history_t *h) {
    for (int i = 0; i < h->count; i++) {
        int idx = (h->start + i) % MAX_HISTORY;
        printf("  %4d  %s\n", i + 1, h->entries[idx]);
    }
}

int history_count(const history_t *h) { return h->count; }

/* ─── Builtin dispatch table ────────────────────────────────────────────── */

static const char *builtin_names[] = {
    "cd", "pwd", "exit", "export", "unset", "alias", "unalias",
    "history", "jobs", "fg", "bg", "help", "echo", "type", NULL
};

bool is_builtin(const char *name) {
    if (!name) return false;
    for (int i = 0; builtin_names[i]; i++) {
        if (strcmp(name, builtin_names[i]) == 0)
            return true;
    }
    return false;
}

/* ─── cd ────────────────────────────────────────────────────────────────── */

static int builtin_cd(const command_t *cmd) {
    const char *dir;
    if (cmd->argc < 2) {
        dir = getenv("HOME");
        if (!dir) {
            fprintf(stderr, "cd: HOME not set\n");
            return 1;
        }
    } else if (strcmp(cmd->args[1], "-") == 0) {
        dir = getenv("OLDPWD");
        if (!dir) {
            fprintf(stderr, "cd: OLDPWD not set\n");
            return 1;
        }
        printf("%s\n", dir);
    } else {
        dir = cmd->args[1];
    }

    char oldpwd[MAX_PATH_LEN];
    if (getcwd(oldpwd, sizeof(oldpwd)))
        setenv("OLDPWD", oldpwd, 1);

    if (chdir(dir) != 0) {
        fprintf(stderr, "cd: %s: %s\n", dir, strerror(errno));
        return 1;
    }

    char newpwd[MAX_PATH_LEN];
    if (getcwd(newpwd, sizeof(newpwd)))
        setenv("PWD", newpwd, 1);

    return 0;
}

/* ─── pwd ───────────────────────────────────────────────────────────────── */

static int builtin_pwd(void) {
    char cwd[MAX_PATH_LEN];
    if (getcwd(cwd, sizeof(cwd))) {
        printf("%s\n", cwd);
        return 0;
    }
    perror("pwd");
    return 1;
}

/* ─── export ────────────────────────────────────────────────────────────── */

static int builtin_export(const command_t *cmd) {
    if (cmd->argc < 2) {
        /* Print all exported variables */
        extern char **environ;
        for (char **env = environ; *env; env++)
            printf("export %s\n", *env);
        return 0;
    }
    for (int i = 1; i < cmd->argc; i++) {
        char *eq = strchr(cmd->args[i], '=');
        if (eq) {
            *eq = '\0';
            setenv(cmd->args[i], eq + 1, 1);
            *eq = '=';
        } else {
            /* Export existing shell variable */
            const char *val = getenv(cmd->args[i]);
            if (val) setenv(cmd->args[i], val, 1);
        }
    }
    return 0;
}

/* ─── unset ─────────────────────────────────────────────────────────────── */

static int builtin_unset(const command_t *cmd) {
    for (int i = 1; i < cmd->argc; i++)
        unsetenv(cmd->args[i]);
    return 0;
}

/* ─── alias / unalias ───────────────────────────────────────────────────── */

static int builtin_alias(const command_t *cmd) {
    if (cmd->argc < 2) {
        for (int i = 0; i < g_aliases.count; i++)
            printf("alias %s='%s'\n",
                   g_aliases.entries[i].name,
                   g_aliases.entries[i].value);
        return 0;
    }
    for (int i = 1; i < cmd->argc; i++) {
        char *eq = strchr(cmd->args[i], '=');
        if (eq) {
            *eq = '\0';
            alias_set(&g_aliases, cmd->args[i], eq + 1);
            *eq = '=';
        } else {
            const char *val = alias_lookup(&g_aliases, cmd->args[i]);
            if (val) printf("alias %s='%s'\n", cmd->args[i], val);
            else {
                fprintf(stderr, "alias: %s: not found\n", cmd->args[i]);
                return 1;
            }
        }
    }
    return 0;
}

static int builtin_unalias(const command_t *cmd) {
    for (int i = 1; i < cmd->argc; i++)
        alias_unset(&g_aliases, cmd->args[i]);
    return 0;
}

/* ─── echo ──────────────────────────────────────────────────────────────── */

static int builtin_echo(const command_t *cmd) {
    bool newline = true;
    int start = 1;

    if (cmd->argc > 1 && strcmp(cmd->args[1], "-n") == 0) {
        newline = false;
        start = 2;
    }

    for (int i = start; i < cmd->argc; i++) {
        if (i > start) printf(" ");
        printf("%s", cmd->args[i]);
    }
    if (newline) printf("\n");
    return 0;
}

/* ─── type ──────────────────────────────────────────────────────────────── */

static int builtin_type(const command_t *cmd) {
    if (cmd->argc < 2) {
        fprintf(stderr, "type: usage: type name\n");
        return 1;
    }
    for (int i = 1; i < cmd->argc; i++) {
        if (is_builtin(cmd->args[i])) {
            printf("%s is a shell builtin\n", cmd->args[i]);
        } else {
            const char *alias_val = alias_lookup(&g_aliases, cmd->args[i]);
            if (alias_val) {
                printf("%s is aliased to '%s'\n", cmd->args[i], alias_val);
            } else {
                /* Search PATH */
                char *path = getenv("PATH");
                if (!path) { printf("%s: not found\n", cmd->args[i]); continue; }

                char *path_copy = strdup(path);
                char *dir = strtok(path_copy, ":");
                bool found = false;
                while (dir) {
                    char full[MAX_PATH_LEN];
                    snprintf(full, sizeof(full), "%s/%s", dir, cmd->args[i]);
                    if (access(full, X_OK) == 0) {
                        printf("%s is %s\n", cmd->args[i], full);
                        found = true;
                        break;
                    }
                    dir = strtok(NULL, ":");
                }
                free(path_copy);
                if (!found) {
                    printf("%s: not found\n", cmd->args[i]);
                    return 1;
                }
            }
        }
    }
    return 0;
}

/* ─── help ──────────────────────────────────────────────────────────────── */

static int builtin_help(void) {
    printf("ForgeShell v%s — built-in commands:\n\n", SHELL_VERSION);
    printf("  cd [dir]          Change directory (cd - for previous)\n");
    printf("  pwd               Print working directory\n");
    printf("  echo [-n] [args]  Print arguments\n");
    printf("  export [VAR=val]  Set environment variable\n");
    printf("  unset VAR         Remove environment variable\n");
    printf("  alias [name=val]  Set or list aliases\n");
    printf("  unalias name      Remove alias\n");
    printf("  history           Show command history\n");
    printf("  jobs              List background jobs\n");
    printf("  fg [%%n]           Bring job to foreground\n");
    printf("  bg [%%n]           Resume job in background\n");
    printf("  type name         Show how a command would be interpreted\n");
    printf("  exit [n]          Exit the shell\n");
    printf("  help              Show this help\n");
    printf("\n");
    printf("Operators: |  &&  ||  ;  &  <  >  >>  2>  2>>  &>\n");
    return 0;
}

/* ─── jobs / fg / bg ────────────────────────────────────────────────────── */

static int builtin_jobs(job_list_t *jobs) {
    job_list_print(jobs);
    return 0;
}

static int builtin_fg(const command_t *cmd, job_list_t *jobs) {
    job_t *job;
    if (cmd->argc > 1) {
        /* Parse %n or n */
        const char *arg = cmd->args[1];
        if (arg[0] == '%') arg++;
        int id = atoi(arg);
        job = job_find(jobs, id);
    } else {
        job = job_find_current(jobs);
    }

    if (!job) {
        fprintf(stderr, "fg: no current job\n");
        return 1;
    }

    return job_foreground(jobs, job, job->status == JOB_STOPPED);
}

static int builtin_bg(const command_t *cmd, job_list_t *jobs) {
    job_t *job;
    if (cmd->argc > 1) {
        const char *arg = cmd->args[1];
        if (arg[0] == '%') arg++;
        int id = atoi(arg);
        job = job_find(jobs, id);
    } else {
        job = job_find_current(jobs);
    }

    if (!job) {
        fprintf(stderr, "bg: no current job\n");
        return 1;
    }

    job_background(jobs, job, job->status == JOB_STOPPED);
    return 0;
}

/* ─── Main dispatch ─────────────────────────────────────────────────────── */

int exec_builtin(const command_t *cmd, job_list_t *jobs) {
    const char *name = cmd->args[0];

    if (strcmp(name, "cd")      == 0) return builtin_cd(cmd);
    if (strcmp(name, "pwd")     == 0) return builtin_pwd();
    if (strcmp(name, "echo")    == 0) return builtin_echo(cmd);
    if (strcmp(name, "export")  == 0) return builtin_export(cmd);
    if (strcmp(name, "unset")   == 0) return builtin_unset(cmd);
    if (strcmp(name, "alias")   == 0) return builtin_alias(cmd);
    if (strcmp(name, "unalias") == 0) return builtin_unalias(cmd);
    if (strcmp(name, "history") == 0) { history_print(&g_history); return 0; }
    if (strcmp(name, "jobs")    == 0) return builtin_jobs(jobs);
    if (strcmp(name, "fg")      == 0) return builtin_fg(cmd, jobs);
    if (strcmp(name, "bg")      == 0) return builtin_bg(cmd, jobs);
    if (strcmp(name, "help")    == 0) return builtin_help();
    if (strcmp(name, "type")    == 0) return builtin_type(cmd);
    if (strcmp(name, "exit")    == 0) {
        int code = (cmd->argc > 1) ? atoi(cmd->args[1]) : g_last_status;
        exit(code);
    }

    return 127;
}
