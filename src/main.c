/*
 * main.c — ForgeShell entry point
 *
 * The main REPL loop: read → tokenize → parse → execute.
 * Sets up signal handling for job control (SIGINT, SIGTSTP, SIGCHLD).
 * Supports readline for interactive line editing and history.
 */

#include <ctype.h>
#include <signal.h>
#include <sys/wait.h>
#include "common.h"
#include "lexer.h"
#include "parser.h"
#include "executor.h"
#include "builtins.h"
#include "jobs.h"

#ifdef HAVE_READLINE
#include <readline/readline.h>
#include <readline/history.h>
#endif

extern int g_last_status;

static job_list_t g_jobs;

/* ─── Signal handlers ───────────────────────────────────────────────────── */

static void sigchld_handler(int sig) {
    (void)sig;
    /* Reap children without blocking */
    int status;
    pid_t pid;
    while ((pid = waitpid(-1, &status, WNOHANG | WUNTRACED)) > 0) {
        job_mark_status(&g_jobs, pid, status);
    }
}

/* ─── Build the prompt ──────────────────────────────────────────────────── */

static void build_prompt(char *buf, size_t size) {
    char cwd[MAX_PATH_LEN];
    char *dir = getcwd(cwd, sizeof(cwd));
    if (!dir) dir = "?";

    /* Shorten home directory to ~ */
    const char *home = getenv("HOME");
    const char *display = dir;
    char shortened[MAX_PATH_LEN];

    if (home && strncmp(dir, home, strlen(home)) == 0) {
        snprintf(shortened, sizeof(shortened), "~%s", dir + strlen(home));
        display = shortened;
    }

    /* Just the last component for brevity */
    const char *last_slash = strrchr(display, '/');
    const char *dirname = last_slash ? last_slash + 1 : display;
    if (dirname[0] == '\0') dirname = "/";

    if (g_last_status != 0)
        snprintf(buf, size, "\033[1;31m%s\033[0m \033[1;34m%s\033[0m $ ",
                 SHELL_NAME, dirname);
    else
        snprintf(buf, size, "\033[1;32m%s\033[0m \033[1;34m%s\033[0m $ ",
                 SHELL_NAME, dirname);
}

/* ─── Read a line of input ──────────────────────────────────────────────── */

static char *read_line(bool interactive) {
    if (interactive) {
        char prompt[512];
        build_prompt(prompt, sizeof(prompt));

#ifdef HAVE_READLINE
        char *line = readline(prompt);
        if (line && *line) add_history(line);
        return line;
#else
        printf("%s", prompt);
        fflush(stdout);
#endif
    }

    /* Fallback: fgets */
    char *buf = malloc(MAX_INPUT_LEN);
    if (!buf) return NULL;

    if (!fgets(buf, MAX_INPUT_LEN, stdin)) {
        free(buf);
        return NULL;
    }

    /* Strip trailing newline */
    size_t len = strlen(buf);
    if (len > 0 && buf[len - 1] == '\n') buf[len - 1] = '\0';

    return buf;
}

/* ─── Process one line of input ─────────────────────────────────────────── */

static int process_line(const char *line) {
    /* Skip empty lines and comments */
    const char *p = line;
    while (*p && isspace((unsigned char)*p)) p++;
    if (*p == '\0' || *p == '#') return 0;

    /* Add to history */
    history_add(&g_history, line);

    /* Tokenize */
    token_list_t tokens;
    if (tokenize(line, &tokens) != SH_OK) {
        fprintf(stderr, "forgeshell: tokenization error\n");
        return 1;
    }

    /* Check for empty token list */
    if (tokens.count <= 1) {  /* only EOF */
        token_list_free(&tokens);
        return 0;
    }

    /* Alias expansion on first word of each command */
    if (tokens.count > 0 && tokens.tokens[0].type == TOK_WORD) {
        const char *alias_val = alias_lookup(&g_aliases, tokens.tokens[0].value);
        if (alias_val) {
            /* Re-tokenize with alias expansion */
            char expanded[MAX_INPUT_LEN];
            snprintf(expanded, sizeof(expanded), "%s%s",
                     alias_val, line + strlen(tokens.tokens[0].value));
            token_list_free(&tokens);
            if (tokenize(expanded, &tokens) != SH_OK) {
                fprintf(stderr, "forgeshell: alias expansion error\n");
                return 1;
            }
        }
    }

    /* Parse */
    command_list_t cmd_list;
    if (parse(&tokens, &cmd_list) != SH_OK) {
        fprintf(stderr, "forgeshell: parse error\n");
        token_list_free(&tokens);
        return 1;
    }

    /* Execute */
    g_last_status = execute(&cmd_list, &g_jobs);

    /* Cleanup */
    command_list_free(&cmd_list);
    token_list_free(&tokens);

    return g_last_status;
}

/* ─── Main ──────────────────────────────────────────────────────────────── */

int main(int argc, char *argv[]) {
    bool interactive = isatty(STDIN_FILENO);

    /* Initialize subsystems */
    job_list_init(&g_jobs);
    alias_init(&g_aliases);
    history_init(&g_history);

    /* Set up signal handling for job control */
    if (interactive) {
        /* Put shell in its own process group */
        g_jobs.shell_pgid = getpid();
        setpgid(0, g_jobs.shell_pgid);
        tcsetpgrp(STDIN_FILENO, g_jobs.shell_pgid);

        /* Ignore job control signals in the shell itself */
        signal(SIGINT,  SIG_IGN);
        signal(SIGQUIT, SIG_IGN);
        signal(SIGTSTP, SIG_IGN);
        signal(SIGTTIN, SIG_IGN);
        signal(SIGTTOU, SIG_IGN);

        /* Handle SIGCHLD to reap background jobs */
        struct sigaction sa;
        sa.sa_handler = sigchld_handler;
        sigemptyset(&sa.sa_mask);
        sa.sa_flags = SA_RESTART | SA_NOCLDSTOP;
        sigaction(SIGCHLD, &sa, NULL);

        printf("ForgeShell v%s — type 'help' for commands\n", SHELL_VERSION);
    }

    /* Non-interactive: execute a script file or -c command */
    if (argc > 1) {
        if (strcmp(argv[1], "-c") == 0 && argc > 2) {
            /* Execute string */
            return process_line(argv[2]);
        } else {
            /* Execute script file */
            FILE *fp = fopen(argv[1], "r");
            if (!fp) {
                fprintf(stderr, "forgeshell: %s: %s\n", argv[1], strerror(errno));
                return 1;
            }
            char line[MAX_INPUT_LEN];
            while (fgets(line, sizeof(line), fp)) {
                size_t len = strlen(line);
                if (len > 0 && line[len - 1] == '\n') line[len - 1] = '\0';
                process_line(line);
            }
            fclose(fp);
            return g_last_status;
        }
    }

    /* ── Main REPL loop ─────────────────────────────────────────────── */

    while (1) {
        /* Check for completed background jobs */
        job_check_completed(&g_jobs);

        char *line = read_line(interactive);
        if (!line) {
            /* EOF — Ctrl-D */
            if (interactive) printf("\nexit\n");
            break;
        }

        process_line(line);
        free(line);
    }

    /* Cleanup */
    history_free(&g_history);
    job_list_free(&g_jobs);

    return g_last_status;
}
