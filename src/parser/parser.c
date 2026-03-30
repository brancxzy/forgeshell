/*
 * parser.c — shell command parser
 *
 * Builds a command list from tokens:
 *   command_list = pipeline { (';' | '&&' | '||') pipeline }
 *   pipeline     = command { '|' command } ['&']
 *   command      = word+ { redirection }
 *   redirection  = ('<' | '>' | '>>' | '2>' | '2>>' | '&>') word
 */

#include "parser.h"

/* ─── Parser state ──────────────────────────────────────────────────────── */

typedef struct {
    const token_list_t *tokens;
    int                 pos;
} parser_state_t;

static token_t *current(parser_state_t *ps) {
    if (ps->pos < ps->tokens->count)
        return &ps->tokens->tokens[ps->pos];
    return NULL;
}

static token_t *advance(parser_state_t *ps) {
    token_t *t = current(ps);
    if (t && t->type != TOK_EOF) ps->pos++;
    return t;
}

static bool check(parser_state_t *ps, token_type_t type) {
    token_t *t = current(ps);
    return t && t->type == type;
}

static bool is_redir_token(token_type_t t) {
    return t == TOK_REDIR_IN || t == TOK_REDIR_OUT || t == TOK_REDIR_APPEND ||
           t == TOK_REDIR_ERR || t == TOK_REDIR_ERR_APP || t == TOK_REDIR_BOTH;
}

/* ─── Parse a single command ────────────────────────────────────────────── */

static sh_result_t parse_command(parser_state_t *ps, command_t *cmd) {
    memset(cmd, 0, sizeof(command_t));

    while (current(ps) && current(ps)->type != TOK_EOF) {
        token_t *t = current(ps);

        /* Stop at pipeline/list operators */
        if (t->type == TOK_PIPE || t->type == TOK_AND || t->type == TOK_OR ||
            t->type == TOK_SEMICOLON || t->type == TOK_BG ||
            t->type == TOK_NEWLINE || t->type == TOK_RPAREN)
            break;

        /* Handle redirections */
        if (is_redir_token(t->type)) {
            if (cmd->num_redirects >= MAX_REDIRECTS) return SH_ERR_SYNTAX;

            redir_t *rd = &cmd->redirects[cmd->num_redirects];
            switch (t->type) {
                case TOK_REDIR_IN:      rd->type = REDIR_IN;         break;
                case TOK_REDIR_OUT:     rd->type = REDIR_OUT;        break;
                case TOK_REDIR_APPEND:  rd->type = REDIR_APPEND;     break;
                case TOK_REDIR_ERR:     rd->type = REDIR_ERR;        break;
                case TOK_REDIR_ERR_APP: rd->type = REDIR_ERR_APPEND; break;
                case TOK_REDIR_BOTH:    rd->type = REDIR_BOTH;       break;
                default: break;
            }
            advance(ps);

            /* Next token must be a word (the filename) */
            if (!check(ps, TOK_WORD)) return SH_ERR_SYNTAX;
            rd->filename = strdup(current(ps)->value);
            advance(ps);
            cmd->num_redirects++;
            continue;
        }

        /* Word — add as argument */
        if (t->type == TOK_WORD) {
            if (cmd->argc >= MAX_ARGS - 1) return SH_ERR_SYNTAX;
            cmd->args[cmd->argc++] = strdup(t->value);
            advance(ps);
            continue;
        }

        break;
    }

    cmd->args[cmd->argc] = NULL;  /* NULL-terminate for execvp */
    return (cmd->argc > 0) ? SH_OK : SH_ERR_SYNTAX;
}

/* ─── Parse a pipeline ──────────────────────────────────────────────────── */

static sh_result_t parse_pipeline(parser_state_t *ps, pipeline_t *pl) {
    memset(pl, 0, sizeof(pipeline_t));
    pl->background = false;

    /* Parse first command */
    sh_result_t rc = parse_command(ps, &pl->commands[0]);
    if (rc != SH_OK) return rc;
    pl->num_commands = 1;

    /* Parse additional pipe stages */
    while (check(ps, TOK_PIPE)) {
        advance(ps);  /* consume | */
        if (pl->num_commands > MAX_PIPES) return SH_ERR_SYNTAX;
        rc = parse_command(ps, &pl->commands[pl->num_commands]);
        if (rc != SH_OK) return rc;
        pl->num_commands++;
    }

    /* Background? */
    if (check(ps, TOK_BG)) {
        pl->background = true;
        advance(ps);
    }

    return SH_OK;
}

/* ─── Parse a command list ──────────────────────────────────────────────── */

sh_result_t parse(const token_list_t *tokens, command_list_t *out) {
    memset(out, 0, sizeof(command_list_t));

    parser_state_t ps = { .tokens = tokens, .pos = 0 };

    /* Skip leading semicolons/newlines */
    while (check(&ps, TOK_SEMICOLON) || check(&ps, TOK_NEWLINE))
        advance(&ps);

    if (check(&ps, TOK_EOF)) return SH_OK;

    /* Parse first pipeline */
    out->connectors[0] = CONN_NONE;
    sh_result_t rc = parse_pipeline(&ps, &out->pipelines[0]);
    if (rc != SH_OK) return rc;
    out->num_pipelines = 1;

    /* Parse subsequent pipelines with connectors */
    while (current(&ps) && current(&ps)->type != TOK_EOF) {
        connector_t conn;
        if (check(&ps, TOK_SEMICOLON)) {
            conn = CONN_SEMI;
            advance(&ps);
        } else if (check(&ps, TOK_AND)) {
            conn = CONN_AND;
            advance(&ps);
        } else if (check(&ps, TOK_OR)) {
            conn = CONN_OR;
            advance(&ps);
        } else {
            break;
        }

        /* Skip extra semicolons */
        while (check(&ps, TOK_SEMICOLON)) advance(&ps);
        if (check(&ps, TOK_EOF)) break;

        if (out->num_pipelines >= MAX_PIPELINES) return SH_ERR_SYNTAX;

        out->connectors[out->num_pipelines] = conn;
        rc = parse_pipeline(&ps, &out->pipelines[out->num_pipelines]);
        if (rc != SH_OK) return rc;
        out->num_pipelines++;
    }

    return SH_OK;
}

/* ─── Free ──────────────────────────────────────────────────────────────── */

void command_list_free(command_list_t *cl) {
    for (int p = 0; p < cl->num_pipelines; p++) {
        pipeline_t *pl = &cl->pipelines[p];
        for (int c = 0; c < pl->num_commands; c++) {
            command_t *cmd = &pl->commands[c];
            for (int a = 0; a < cmd->argc; a++)
                free(cmd->args[a]);
            for (int r = 0; r < cmd->num_redirects; r++)
                free(cmd->redirects[r].filename);
        }
    }
}

/* ─── Debug print ───────────────────────────────────────────────────────── */

void command_list_print(const command_list_t *cl) {
    for (int p = 0; p < cl->num_pipelines; p++) {
        if (p > 0) {
            switch (cl->connectors[p]) {
                case CONN_SEMI: printf(" ; "); break;
                case CONN_AND:  printf(" && "); break;
                case CONN_OR:   printf(" || "); break;
                default: break;
            }
        }
        const pipeline_t *pl = &cl->pipelines[p];
        for (int c = 0; c < pl->num_commands; c++) {
            if (c > 0) printf(" | ");
            const command_t *cmd = &pl->commands[c];
            for (int a = 0; a < cmd->argc; a++) {
                if (a > 0) printf(" ");
                printf("%s", cmd->args[a]);
            }
            for (int r = 0; r < cmd->num_redirects; r++) {
                const redir_t *rd = &cmd->redirects[r];
                const char *sym = "?";
                switch (rd->type) {
                    case REDIR_IN:         sym = "<";   break;
                    case REDIR_OUT:        sym = ">";   break;
                    case REDIR_APPEND:     sym = ">>";  break;
                    case REDIR_ERR:        sym = "2>";  break;
                    case REDIR_ERR_APPEND: sym = "2>>"; break;
                    case REDIR_BOTH:       sym = "&>";  break;
                    default: break;
                }
                printf(" %s %s", sym, rd->filename);
            }
        }
        if (pl->background) printf(" &");
    }
    printf("\n");
}
