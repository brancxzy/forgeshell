/*
 * executor.h — command execution engine
 *
 * Executes parsed command lists:
 *   - fork + execvp for external commands
 *   - pipe() for pipelines
 *   - dup2() for I/O redirection
 *   - waitpid() for foreground, WNOHANG for background
 *   - Conditional execution (&&, ||)
 */

#ifndef FORGESHELL_EXECUTOR_H
#define FORGESHELL_EXECUTOR_H

#include "parser.h"
#include "jobs.h"

/* Execute a parsed command list. Returns the exit status of the last command. */
int execute(command_list_t *cl, job_list_t *jobs);

/* Execute a single pipeline. Returns exit status. */
int execute_pipeline(pipeline_t *pl, job_list_t *jobs);

#endif /* FORGESHELL_EXECUTOR_H */
