/*
 * executor.c — command execution engine
 *
 * Handles:
 *   - fork() + execvp() for external commands
 *   - pipe() for multi-stage pipelines
 *   - dup2() for I/O redirection
 *   - Foreground and background job management
 *   - Conditional execution (&&, ||, ;)
 */

#include <sys/wait.h>
#include <fcntl.h>
#include <signal.h>
#include "executor.h"
#include "builtins.h"

/* Last exit status (used by $?) */
int g_last_status = 0;

/* ─── Apply I/O redirections in child process ───────────────────────────── */

static int apply_redirects(const command_t *cmd) {
    for (int i = 0; i < cmd->num_redirects; i++) {
        const redir_t *rd = &cmd->redirects[i];
        int fd, flags;

        switch (rd->type) {
            case REDIR_IN:
                fd = open(rd->filename, O_RDONLY);
                if (fd < 0) {
                    fprintf(stderr, "forgeshell: %s: %s\n",
                            rd->filename, strerror(errno));
                    return -1;
                }
                dup2(fd, STDIN_FILENO);
                close(fd);
                break;

            case REDIR_OUT:
                flags = O_WRONLY | O_CREAT | O_TRUNC;
                fd = open(rd->filename, flags, 0644);
                if (fd < 0) {
                    fprintf(stderr, "forgeshell: %s: %s\n",
                            rd->filename, strerror(errno));
                    return -1;
                }
                dup2(fd, STDOUT_FILENO);
                close(fd);
                break;

            case REDIR_APPEND:
                flags = O_WRONLY | O_CREAT | O_APPEND;
                fd = open(rd->filename, flags, 0644);
                if (fd < 0) {
                    fprintf(stderr, "forgeshell: %s: %s\n",
                            rd->filename, strerror(errno));
                    return -1;
                }
                dup2(fd, STDOUT_FILENO);
                close(fd);
                break;

            case REDIR_ERR:
                flags = O_WRONLY | O_CREAT | O_TRUNC;
                fd = open(rd->filename, flags, 0644);
                if (fd < 0) {
                    fprintf(stderr, "forgeshell: %s: %s\n",
                            rd->filename, strerror(errno));
                    return -1;
                }
                dup2(fd, STDERR_FILENO);
                close(fd);
                break;

            case REDIR_ERR_APPEND:
                flags = O_WRONLY | O_CREAT | O_APPEND;
                fd = open(rd->filename, flags, 0644);
                if (fd < 0) {
                    fprintf(stderr, "forgeshell: %s: %s\n",
                            rd->filename, strerror(errno));
                    return -1;
                }
                dup2(fd, STDERR_FILENO);
                close(fd);
                break;

            case REDIR_BOTH:
                flags = O_WRONLY | O_CREAT | O_TRUNC;
                fd = open(rd->filename, flags, 0644);
                if (fd < 0) {
                    fprintf(stderr, "forgeshell: %s: %s\n",
                            rd->filename, strerror(errno));
                    return -1;
                }
                dup2(fd, STDOUT_FILENO);
                dup2(fd, STDERR_FILENO);
                close(fd);
                break;

            default:
                break;
        }
    }
    return 0;
}

/* ─── Build command string for job display ──────────────────────────────── */

static char *build_cmd_string(const pipeline_t *pl) {
    char buf[MAX_INPUT_LEN];
    int off = 0;

    for (int c = 0; c < pl->num_commands; c++) {
        if (c > 0) off += snprintf(buf + off, sizeof(buf) - off, " | ");
        const command_t *cmd = &pl->commands[c];
        for (int a = 0; a < cmd->argc; a++) {
            if (a > 0) off += snprintf(buf + off, sizeof(buf) - off, " ");
            off += snprintf(buf + off, sizeof(buf) - off, "%s", cmd->args[a]);
        }
    }
    if (pl->background) off += snprintf(buf + off, sizeof(buf) - off, " &");

    return strdup(buf);
}

/* ─── Execute a single pipeline ─────────────────────────────────────────── */

int execute_pipeline(pipeline_t *pl, job_list_t *jobs) {
    int n = pl->num_commands;

    /* Single command, no pipe — check for builtin */
    if (n == 1 && !pl->background && is_builtin(pl->commands[0].args[0])) {
        g_last_status = exec_builtin(&pl->commands[0], jobs);
        return g_last_status;
    }

    /* Create pipes */
    int pipes[MAX_PIPES][2];
    for (int i = 0; i < n - 1; i++) {
        if (pipe(pipes[i]) < 0) {
            perror("forgeshell: pipe");
            return 1;
        }
    }

    /* Fork children */
    pid_t pids[MAX_PIPES + 1];
    pid_t pgid = 0;

    for (int i = 0; i < n; i++) {
        pids[i] = fork();

        if (pids[i] < 0) {
            perror("forgeshell: fork");
            return 1;
        }

        if (pids[i] == 0) {
            /* ── Child process ─────────────────────────────────────── */

            /* Set process group */
            if (pgid == 0) pgid = getpid();
            setpgid(0, pgid);

            /* Reset signal handlers to defaults */
            signal(SIGINT,  SIG_DFL);
            signal(SIGQUIT, SIG_DFL);
            signal(SIGTSTP, SIG_DFL);
            signal(SIGTTIN, SIG_DFL);
            signal(SIGTTOU, SIG_DFL);

            /* Wire up pipes */
            if (i > 0) {
                /* Read from previous pipe */
                dup2(pipes[i-1][0], STDIN_FILENO);
            }
            if (i < n - 1) {
                /* Write to next pipe */
                dup2(pipes[i][1], STDOUT_FILENO);
            }

            /* Close all pipe fds */
            for (int j = 0; j < n - 1; j++) {
                close(pipes[j][0]);
                close(pipes[j][1]);
            }

            /* Apply redirections */
            if (apply_redirects(&pl->commands[i]) < 0)
                _exit(1);

            /* Check for builtin (in pipeline context) */
            if (is_builtin(pl->commands[i].args[0])) {
                int rc = exec_builtin(&pl->commands[i], jobs);
                _exit(rc);
            }

            /* Execute external command */
            execvp(pl->commands[i].args[0], pl->commands[i].args);
            fprintf(stderr, "forgeshell: %s: command not found\n",
                    pl->commands[i].args[0]);
            _exit(127);
        }

        /* ── Parent process ────────────────────────────────────────── */
        if (i == 0) pgid = pids[0];
        setpgid(pids[i], pgid);
    }

    /* Close all pipe fds in parent */
    for (int i = 0; i < n - 1; i++) {
        close(pipes[i][0]);
        close(pipes[i][1]);
    }

    /* Register as a job */
    char *cmd_str = build_cmd_string(pl);
    int job_id = job_add(jobs, pgid, pids, n, cmd_str, !pl->background);
    free(cmd_str);

    if (pl->background) {
        /* Background job — just print and return */
        printf("[%d] %d\n", job_id, pgid);
        return 0;
    } else {
        /* Foreground job — wait for completion */
        job_t *job = job_find(jobs, job_id);
        if (job) {
            g_last_status = job_wait_fg(jobs, job);
        }
        return g_last_status;
    }
}

/* ─── Execute a command list (with &&, ||, ;) ───────────────────────────── */

int execute(command_list_t *cl, job_list_t *jobs) {
    int status = 0;

    for (int i = 0; i < cl->num_pipelines; i++) {
        /* Check connector */
        connector_t conn = cl->connectors[i];
        if (conn == CONN_AND && status != 0) continue;
        if (conn == CONN_OR  && status == 0) continue;

        status = execute_pipeline(&cl->pipelines[i], jobs);
    }

    return status;
}
