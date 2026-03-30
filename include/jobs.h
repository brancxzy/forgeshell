/*
 * jobs.h — job control declarations
 *
 * Tracks background and suspended processes. Supports:
 *   - jobs     — list all jobs
 *   - fg [%n]  — bring job to foreground
 *   - bg [%n]  — resume job in background
 *   - Ctrl-Z   — suspend foreground job (SIGTSTP)
 *   - Ctrl-C   — interrupt foreground job (SIGINT)
 */

#ifndef FORGESHELL_JOBS_H
#define FORGESHELL_JOBS_H

#include <sys/types.h>
#include "common.h"

typedef enum {
    JOB_RUNNING,
    JOB_STOPPED,
    JOB_DONE,
    JOB_KILLED,
} job_status_t;

typedef struct {
    int          job_id;
    pid_t        pgid;           /* process group ID              */
    pid_t       *pids;           /* array of PIDs in the pipeline */
    int          num_pids;
    job_status_t status;
    char        *command;        /* display string                */
    bool         notified;       /* user has been told it's done  */
    bool         foreground;
} job_t;

typedef struct {
    job_t  jobs[MAX_JOBS];
    int    num_jobs;
    int    next_job_id;
    pid_t  shell_pgid;
    int    shell_terminal;
    bool   interactive;
} job_list_t;

void  job_list_init(job_list_t *jl);
void  job_list_free(job_list_t *jl);

/* Add a new job. Returns the job_id. */
int   job_add(job_list_t *jl, pid_t pgid, pid_t *pids, int num_pids,
              const char *cmd, bool foreground);

/* Find a job by job_id. Returns NULL if not found. */
job_t *job_find(job_list_t *jl, int job_id);

/* Find the most recent non-done job. */
job_t *job_find_current(job_list_t *jl);

/* Remove completed jobs and print notifications. */
void  job_check_completed(job_list_t *jl);

/* Wait for a foreground job to finish. Returns exit status. */
int   job_wait_fg(job_list_t *jl, job_t *job);

/* Send a job to the foreground. */
int   job_foreground(job_list_t *jl, job_t *job, bool cont);

/* Send a job to the background. */
void  job_background(job_list_t *jl, job_t *job, bool cont);

/* Print all jobs. */
void  job_list_print(const job_list_t *jl);

/* Mark a job as done by pid. */
void  job_mark_status(job_list_t *jl, pid_t pid, int status);

#endif /* FORGESHELL_JOBS_H */
