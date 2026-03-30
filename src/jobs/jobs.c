/*
 * jobs.c — job control
 *
 * Manages background and suspended processes. Handles:
 *   - Adding/removing jobs
 *   - Foreground/background transitions
 *   - Waiting for jobs with proper signal handling
 *   - SIGCHLD reaping
 */

#include <sys/wait.h>
#include <signal.h>
#include "jobs.h"

/* ─── Job list management ───────────────────────────────────────────────── */

void job_list_init(job_list_t *jl) {
    memset(jl, 0, sizeof(job_list_t));
    jl->next_job_id    = 1;
    jl->shell_pgid     = getpgrp();
    jl->shell_terminal = STDIN_FILENO;
    jl->interactive    = isatty(STDIN_FILENO);
}

void job_list_free(job_list_t *jl) {
    for (int i = 0; i < jl->num_jobs; i++) {
        free(jl->jobs[i].pids);
        free(jl->jobs[i].command);
    }
}

/* ─── Add a job ─────────────────────────────────────────────────────────── */

int job_add(job_list_t *jl, pid_t pgid, pid_t *pids, int num_pids,
            const char *cmd, bool foreground) {
    if (jl->num_jobs >= MAX_JOBS) {
        /* Compact: remove done jobs */
        job_check_completed(jl);
        if (jl->num_jobs >= MAX_JOBS) return -1;
    }

    job_t *job = &jl->jobs[jl->num_jobs];
    job->job_id    = jl->next_job_id++;
    job->pgid      = pgid;
    job->pids      = malloc(num_pids * sizeof(pid_t));
    memcpy(job->pids, pids, num_pids * sizeof(pid_t));
    job->num_pids  = num_pids;
    job->status    = JOB_RUNNING;
    job->command   = strdup(cmd);
    job->notified  = false;
    job->foreground = foreground;

    jl->num_jobs++;
    return job->job_id;
}

/* ─── Find jobs ─────────────────────────────────────────────────────────── */

job_t *job_find(job_list_t *jl, int job_id) {
    for (int i = 0; i < jl->num_jobs; i++) {
        if (jl->jobs[i].job_id == job_id)
            return &jl->jobs[i];
    }
    return NULL;
}

job_t *job_find_current(job_list_t *jl) {
    /* Most recent non-done job */
    for (int i = jl->num_jobs - 1; i >= 0; i--) {
        if (jl->jobs[i].status != JOB_DONE && jl->jobs[i].status != JOB_KILLED)
            return &jl->jobs[i];
    }
    return NULL;
}

/* ─── Mark status ───────────────────────────────────────────────────────── */

void job_mark_status(job_list_t *jl, pid_t pid, int status) {
    for (int i = 0; i < jl->num_jobs; i++) {
        job_t *job = &jl->jobs[i];
        bool found = false;
        for (int p = 0; p < job->num_pids; p++) {
            if (job->pids[p] == pid) {
                found = true;
                job->pids[p] = -1;  /* mark as reaped */
                break;
            }
        }

        if (found) {
            if (WIFSTOPPED(status)) {
                job->status = JOB_STOPPED;
                job->notified = false;
            } else {
                /* Check if all pids in this job are done */
                bool all_done = true;
                for (int p = 0; p < job->num_pids; p++) {
                    if (job->pids[p] > 0) { all_done = false; break; }
                }
                if (all_done) {
                    if (WIFSIGNALED(status))
                        job->status = JOB_KILLED;
                    else
                        job->status = JOB_DONE;
                    job->notified = false;
                }
            }
            return;
        }
    }
}

/* ─── Check completed jobs ──────────────────────────────────────────────── */

void job_check_completed(job_list_t *jl) {
    /* Reap any finished children */
    pid_t pid;
    int status;
    while ((pid = waitpid(-1, &status, WNOHANG | WUNTRACED)) > 0) {
        job_mark_status(jl, pid, status);
    }

    /* Notify about completed background jobs */
    for (int i = 0; i < jl->num_jobs; i++) {
        job_t *job = &jl->jobs[i];
        if (!job->foreground && !job->notified) {
            if (job->status == JOB_DONE) {
                printf("[%d]  Done                    %s\n",
                       job->job_id, job->command);
                job->notified = true;
            } else if (job->status == JOB_STOPPED) {
                printf("[%d]  Stopped                 %s\n",
                       job->job_id, job->command);
                job->notified = true;
            } else if (job->status == JOB_KILLED) {
                printf("[%d]  Killed                  %s\n",
                       job->job_id, job->command);
                job->notified = true;
            }
        }
    }

    /* Compact: remove notified done/killed jobs */
    int write_pos = 0;
    for (int i = 0; i < jl->num_jobs; i++) {
        if ((jl->jobs[i].status == JOB_DONE || jl->jobs[i].status == JOB_KILLED)
            && jl->jobs[i].notified) {
            free(jl->jobs[i].pids);
            free(jl->jobs[i].command);
        } else {
            if (write_pos != i)
                jl->jobs[write_pos] = jl->jobs[i];
            write_pos++;
        }
    }
    jl->num_jobs = write_pos;
}

/* ─── Wait for foreground job ───────────────────────────────────────────── */

int job_wait_fg(job_list_t *jl, job_t *job) {
    int status = 0;

    /* Give terminal control to the job's process group */
    if (jl->interactive) {
        tcsetpgrp(jl->shell_terminal, job->pgid);
    }

    /* Wait for all processes in the job */
    while (job->status == JOB_RUNNING) {
        pid_t pid = waitpid(-job->pgid, &status, WUNTRACED);
        if (pid > 0) {
            job_mark_status(jl, pid, status);
        } else if (pid < 0) {
            if (errno == ECHILD) {
                job->status = JOB_DONE;
                break;
            }
        }
    }

    /* Take back terminal control */
    if (jl->interactive) {
        tcsetpgrp(jl->shell_terminal, jl->shell_pgid);
    }

    if (job->status == JOB_STOPPED) {
        printf("\n[%d]  Stopped                 %s\n",
               job->job_id, job->command);
        job->foreground = false;
        job->notified = true;
        return 128 + SIGTSTP;
    }

    int exit_status = 0;
    if (WIFEXITED(status))
        exit_status = WEXITSTATUS(status);
    else if (WIFSIGNALED(status))
        exit_status = 128 + WTERMSIG(status);

    /* Clean up the job */
    job->notified = true;

    return exit_status;
}

/* ─── Foreground ────────────────────────────────────────────────────────── */

int job_foreground(job_list_t *jl, job_t *job, bool cont) {
    job->foreground = true;
    printf("%s\n", job->command);

    if (cont) {
        job->status = JOB_RUNNING;
        /* Reset pids for waiting (un-reap) — we need to refresh */
        killpg(job->pgid, SIGCONT);
    }

    return job_wait_fg(jl, job);
}

/* ─── Background ───────────────────────────────────────────────────────── */

void job_background(job_list_t *jl, job_t *job, bool cont) {
    (void)jl;
    job->foreground = false;
    job->status = JOB_RUNNING;

    if (cont) {
        killpg(job->pgid, SIGCONT);
    }

    printf("[%d]  %s &\n", job->job_id, job->command);
}

/* ─── Print all jobs ────────────────────────────────────────────────────── */

void job_list_print(const job_list_t *jl) {
    for (int i = 0; i < jl->num_jobs; i++) {
        const job_t *job = &jl->jobs[i];
        const char *status_str;
        switch (job->status) {
            case JOB_RUNNING: status_str = "Running"; break;
            case JOB_STOPPED: status_str = "Stopped"; break;
            case JOB_DONE:    status_str = "Done";    break;
            case JOB_KILLED:  status_str = "Killed";  break;
            default:          status_str = "Unknown"; break;
        }
        printf("[%d]  %-10s %s\n", job->job_id, status_str, job->command);
    }
}
