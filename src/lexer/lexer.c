/*
 * lexer.c — shell input tokenizer
 *
 * Tokenizes shell input into words, operators, and redirections.
 * Handles quoting (single, double, backslash), variable expansion,
 * and tilde expansion.
 */

#include <ctype.h>
#include "lexer.h"

/* ─── Token list management ─────────────────────────────────────────────── */

void token_list_init(token_list_t *tl) {
    tl->tokens   = NULL;
    tl->count    = 0;
    tl->capacity = 0;
}

void token_list_free(token_list_t *tl) {
    for (int i = 0; i < tl->count; i++) {
        free(tl->tokens[i].value);
    }
    free(tl->tokens);
    tl->tokens   = NULL;
    tl->count    = 0;
    tl->capacity = 0;
}

static sh_result_t token_list_add(token_list_t *tl, token_type_t type,
                                   const char *value) {
    if (tl->count >= tl->capacity) {
        int new_cap = (tl->capacity == 0) ? 16 : tl->capacity * 2;
        token_t *new_toks = realloc(tl->tokens, new_cap * sizeof(token_t));
        if (!new_toks) return SH_ERR_OOM;
        tl->tokens   = new_toks;
        tl->capacity = new_cap;
    }
    tl->tokens[tl->count].type  = type;
    tl->tokens[tl->count].value = value ? strdup(value) : NULL;
    tl->count++;
    return SH_OK;
}

/* ─── Character classification ──────────────────────────────────────────── */

static bool is_operator_char(char c) {
    return c == '|' || c == '&' || c == ';' || c == '<' || c == '>' ||
           c == '(' || c == ')';
}

static bool is_word_char(char c) {
    return c != '\0' && !isspace((unsigned char)c) && !is_operator_char(c);
}

/* ─── Variable expansion ───────────────────────────────────────────────── */

static int expand_var(const char *src, int pos, char *out, int out_size, int *out_pos) {
    int i = pos + 1;  /* skip $ */

    /* $? — last exit status */
    if (src[i] == '?') {
        /* We'll handle this at runtime; for now emit literal */
        const char *val = getenv("?");
        if (!val) val = "0";
        int len = (int)strlen(val);
        if (*out_pos + len < out_size) {
            memcpy(out + *out_pos, val, len);
            *out_pos += len;
        }
        return i + 1;
    }

    /* $$ — shell PID */
    if (src[i] == '$') {
        char pid_str[32];
        snprintf(pid_str, sizeof(pid_str), "%d", getpid());
        int len = (int)strlen(pid_str);
        if (*out_pos + len < out_size) {
            memcpy(out + *out_pos, pid_str, len);
            *out_pos += len;
        }
        return i + 1;
    }

    /* ${VAR} */
    if (src[i] == '{') {
        i++;
        int name_start = i;
        while (src[i] && src[i] != '}') i++;
        int name_len = i - name_start;
        if (src[i] == '}') i++;

        char name[256];
        if (name_len > 0 && name_len < (int)sizeof(name)) {
            memcpy(name, src + name_start, name_len);
            name[name_len] = '\0';
            const char *val = getenv(name);
            if (val) {
                int len = (int)strlen(val);
                if (*out_pos + len < out_size) {
                    memcpy(out + *out_pos, val, len);
                    *out_pos += len;
                }
            }
        }
        return i;
    }

    /* $VAR — alphanumeric + underscore */
    int name_start = i;
    while (isalnum((unsigned char)src[i]) || src[i] == '_') i++;
    int name_len = i - name_start;

    if (name_len > 0) {
        char name[256];
        if (name_len < (int)sizeof(name)) {
            memcpy(name, src + name_start, name_len);
            name[name_len] = '\0';
            const char *val = getenv(name);
            if (val) {
                int len = (int)strlen(val);
                if (*out_pos + len < out_size) {
                    memcpy(out + *out_pos, val, len);
                    *out_pos += len;
                }
            }
        }
    }
    return i;
}

/* ─── Tilde expansion ──────────────────────────────────────────────────── */

static void expand_tilde(const char *word, char *out, int out_size) {
    if (word[0] != '~') {
        strncpy(out, word, out_size - 1);
        out[out_size - 1] = '\0';
        return;
    }

    const char *home = getenv("HOME");
    if (!home) {
        strncpy(out, word, out_size - 1);
        out[out_size - 1] = '\0';
        return;
    }

    if (word[1] == '\0' || word[1] == '/') {
        snprintf(out, out_size, "%s%s", home, word + 1);
    } else {
        strncpy(out, word, out_size - 1);
        out[out_size - 1] = '\0';
    }
}

/* ─── Read a word (with quoting and expansion) ──────────────────────────── */

static int read_word(const char *input, int pos, char *out, int out_size) {
    int out_pos = 0;
    int i = pos;

    while (input[i] && !isspace((unsigned char)input[i]) &&
           (is_word_char(input[i]) || input[i] == '\'' || input[i] == '"' ||
            input[i] == '\\' || input[i] == '$' || input[i] == '~')) {

        /* Single quote — literal, no escaping */
        if (input[i] == '\'') {
            i++;
            while (input[i] && input[i] != '\'') {
                if (out_pos < out_size - 1) out[out_pos++] = input[i];
                i++;
            }
            if (input[i] == '\'') i++;
            continue;
        }

        /* Double quote — variable expansion, backslash for \$ \" \\ */
        if (input[i] == '"') {
            i++;
            while (input[i] && input[i] != '"') {
                if (input[i] == '\\' && input[i+1] &&
                    (input[i+1] == '$' || input[i+1] == '"' ||
                     input[i+1] == '\\' || input[i+1] == '`')) {
                    i++;
                    if (out_pos < out_size - 1) out[out_pos++] = input[i];
                    i++;
                } else if (input[i] == '$') {
                    i = expand_var(input, i, out, out_size, &out_pos);
                } else {
                    if (out_pos < out_size - 1) out[out_pos++] = input[i];
                    i++;
                }
            }
            if (input[i] == '"') i++;
            continue;
        }

        /* Backslash escape */
        if (input[i] == '\\' && input[i+1]) {
            i++;
            if (out_pos < out_size - 1) out[out_pos++] = input[i];
            i++;
            continue;
        }

        /* Variable expansion outside quotes */
        if (input[i] == '$') {
            i = expand_var(input, i, out, out_size, &out_pos);
            continue;
        }

        /* Tilde at start of word */
        if (input[i] == '~' && i == pos) {
            /* Read the rest of the word first, then expand tilde */
            if (out_pos < out_size - 1) out[out_pos++] = input[i];
            i++;
            continue;
        }

        /* Regular character */
        if (out_pos < out_size - 1) out[out_pos++] = input[i];
        i++;
    }

    out[out_pos] = '\0';

    /* Post-process tilde expansion */
    if (out[0] == '~') {
        char expanded[MAX_INPUT_LEN];
        expand_tilde(out, expanded, sizeof(expanded));
        strncpy(out, expanded, out_size - 1);
        out[out_size - 1] = '\0';
    }

    return i;
}

/* ─── Main tokenizer ───────────────────────────────────────────────────── */

sh_result_t tokenize(const char *input, token_list_t *out) {
    token_list_init(out);
    int i = 0;
    int len = (int)strlen(input);

    while (i < len) {
        /* Skip whitespace */
        while (i < len && isspace((unsigned char)input[i])) i++;
        if (i >= len) break;

        /* Comment — skip rest of line */
        if (input[i] == '#') break;

        /* Operators */
        if (input[i] == '|') {
            if (input[i+1] == '|') {
                token_list_add(out, TOK_OR, "||");
                i += 2;
            } else {
                token_list_add(out, TOK_PIPE, "|");
                i++;
            }
            continue;
        }

        if (input[i] == '&') {
            if (input[i+1] == '&') {
                token_list_add(out, TOK_AND, "&&");
                i += 2;
            } else if (input[i+1] == '>') {
                token_list_add(out, TOK_REDIR_BOTH, "&>");
                i += 2;
            } else {
                token_list_add(out, TOK_BG, "&");
                i++;
            }
            continue;
        }

        if (input[i] == ';') {
            token_list_add(out, TOK_SEMICOLON, ";");
            i++;
            continue;
        }

        if (input[i] == '(') {
            token_list_add(out, TOK_LPAREN, "(");
            i++;
            continue;
        }
        if (input[i] == ')') {
            token_list_add(out, TOK_RPAREN, ")");
            i++;
            continue;
        }

        /* Redirections */
        if (input[i] == '<') {
            if (input[i+1] == '<') {
                token_list_add(out, TOK_HEREDOC, "<<");
                i += 2;
            } else {
                token_list_add(out, TOK_REDIR_IN, "<");
                i++;
            }
            continue;
        }

        if (input[i] == '>') {
            if (input[i+1] == '>') {
                token_list_add(out, TOK_REDIR_APPEND, ">>");
                i += 2;
            } else {
                token_list_add(out, TOK_REDIR_OUT, ">");
                i++;
            }
            continue;
        }

        /* 2> and 2>> */
        if (input[i] == '2' && (input[i+1] == '>' || (input[i+1] == '>' && input[i+2] == '>'))) {
            if (input[i+1] == '>' && input[i+2] == '>') {
                token_list_add(out, TOK_REDIR_ERR_APP, "2>>");
                i += 3;
            } else if (input[i+1] == '>' && input[i+2] == '&' && input[i+3] == '1') {
                token_list_add(out, TOK_REDIR_BOTH, "2>&1");
                i += 4;
            } else if (input[i+1] == '>') {
                token_list_add(out, TOK_REDIR_ERR, "2>");
                i += 2;
            } else {
                goto read_word_label;
            }
            continue;
        }

    read_word_label:;
        /* Word */
        char word[MAX_INPUT_LEN];
        i = read_word(input, i, word, sizeof(word));
        if (word[0] != '\0') {
            token_list_add(out, TOK_WORD, word);
        }
    }

    token_list_add(out, TOK_EOF, NULL);
    return SH_OK;
}
