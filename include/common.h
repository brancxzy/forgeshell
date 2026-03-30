/*
 * common.h — shared types and constants for ForgeShell
 */

#ifndef FORGESHELL_COMMON_H
#define FORGESHELL_COMMON_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>

/* ─── Limits ────────────────────────────────────────────────────────────── */

#define MAX_INPUT_LEN    8192
#define MAX_ARGS         256
#define MAX_PIPES        32
#define MAX_JOBS         64
#define MAX_PATH_LEN     4096
#define MAX_ENV_VARS     256
#define MAX_ALIAS_COUNT  128
#define MAX_ALIAS_NAME   64
#define MAX_ALIAS_VALUE  1024
#define MAX_HISTORY      1000

#define SHELL_NAME       "forgeshell"
#define SHELL_VERSION    "1.0"

/* ─── Return codes ──────────────────────────────────────────────────────── */

typedef enum {
    SH_OK          =  0,
    SH_ERR_PARSE   = -1,
    SH_ERR_EXEC    = -2,
    SH_ERR_IO      = -3,
    SH_ERR_OOM     = -4,
    SH_ERR_SYNTAX  = -5,
} sh_result_t;

#endif /* FORGESHELL_COMMON_H */
