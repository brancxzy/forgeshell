/*
 * test_main.c — ForgeShell test suite
 *
 * Tests covering lexer, parser, builtins, alias, and history.
 */

#include <assert.h>
#include "common.h"
#include "lexer.h"
#include "parser.h"
#include "builtins.h"

int g_last_status = 0;

static int tests_run    = 0;
static int tests_passed = 0;

#define TEST(name) \
    do { printf("  [%2d] %-55s ", ++tests_run, name); fflush(stdout); } while (0)
#define PASS() do { tests_passed++; printf("PASS\n"); } while (0)

/* ─── Test 1: Tokenize simple command ───────────────────────────────────── */

static void test_tokenize_simple(void) {
    TEST("Lexer: simple command (ls -la /tmp)");
    token_list_t tl;
    assert(tokenize("ls -la /tmp", &tl) == SH_OK);
    assert(tl.count == 4);  /* ls, -la, /tmp, EOF */
    assert(tl.tokens[0].type == TOK_WORD);
    assert(strcmp(tl.tokens[0].value, "ls") == 0);
    assert(strcmp(tl.tokens[1].value, "-la") == 0);
    assert(strcmp(tl.tokens[2].value, "/tmp") == 0);
    assert(tl.tokens[3].type == TOK_EOF);
    token_list_free(&tl);
    PASS();
}

/* ─── Test 2: Tokenize pipe ─────────────────────────────────────────────── */

static void test_tokenize_pipe(void) {
    TEST("Lexer: pipe (ls | grep foo)");
    token_list_t tl;
    assert(tokenize("ls | grep foo", &tl) == SH_OK);
    assert(tl.tokens[0].type == TOK_WORD);
    assert(tl.tokens[1].type == TOK_PIPE);
    assert(tl.tokens[2].type == TOK_WORD);
    assert(tl.tokens[3].type == TOK_WORD);
    token_list_free(&tl);
    PASS();
}

/* ─── Test 3: Tokenize redirections ─────────────────────────────────────── */

static void test_tokenize_redirects(void) {
    TEST("Lexer: redirections (> >> < 2> &>)");
    token_list_t tl;
    assert(tokenize("cmd > out.txt 2> err.txt", &tl) == SH_OK);
    assert(tl.tokens[0].type == TOK_WORD);
    assert(tl.tokens[1].type == TOK_REDIR_OUT);
    assert(tl.tokens[2].type == TOK_WORD);
    assert(strcmp(tl.tokens[2].value, "out.txt") == 0);
    assert(tl.tokens[3].type == TOK_REDIR_ERR);
    assert(tl.tokens[4].type == TOK_WORD);
    assert(strcmp(tl.tokens[4].value, "err.txt") == 0);
    token_list_free(&tl);
    PASS();
}

/* ─── Test 4: Tokenize && and || ────────────────────────────────────────── */

static void test_tokenize_logical(void) {
    TEST("Lexer: logical operators (&& ||)");
    token_list_t tl;
    assert(tokenize("cmd1 && cmd2 || cmd3", &tl) == SH_OK);
    assert(tl.tokens[0].type == TOK_WORD);
    assert(tl.tokens[1].type == TOK_AND);
    assert(tl.tokens[2].type == TOK_WORD);
    assert(tl.tokens[3].type == TOK_OR);
    assert(tl.tokens[4].type == TOK_WORD);
    token_list_free(&tl);
    PASS();
}

/* ─── Test 5: Tokenize background ───────────────────────────────────────── */

static void test_tokenize_background(void) {
    TEST("Lexer: background (&)");
    token_list_t tl;
    assert(tokenize("sleep 10 &", &tl) == SH_OK);
    assert(tl.tokens[0].type == TOK_WORD);
    assert(tl.tokens[1].type == TOK_WORD);
    assert(tl.tokens[2].type == TOK_BG);
    token_list_free(&tl);
    PASS();
}

/* ─── Test 6: Tokenize single quotes ────────────────────────────────────── */

static void test_tokenize_single_quotes(void) {
    TEST("Lexer: single quotes (literal, no expansion)");
    token_list_t tl;
    assert(tokenize("echo 'hello world'", &tl) == SH_OK);
    assert(tl.count == 3);
    assert(strcmp(tl.tokens[1].value, "hello world") == 0);
    token_list_free(&tl);
    PASS();
}

/* ─── Test 7: Tokenize double quotes ────────────────────────────────────── */

static void test_tokenize_double_quotes(void) {
    TEST("Lexer: double quotes (with variable expansion)");
    setenv("TESTVAR", "hello", 1);
    token_list_t tl;
    assert(tokenize("echo \"$TESTVAR world\"", &tl) == SH_OK);
    assert(tl.count == 3);
    assert(strcmp(tl.tokens[1].value, "hello world") == 0);
    unsetenv("TESTVAR");
    token_list_free(&tl);
    PASS();
}

/* ─── Test 8: Tokenize backslash escape ─────────────────────────────────── */

static void test_tokenize_escape(void) {
    TEST("Lexer: backslash escape");
    token_list_t tl;
    assert(tokenize("echo hello\\ world", &tl) == SH_OK);
    assert(tl.count == 3);
    assert(strcmp(tl.tokens[1].value, "hello world") == 0);
    token_list_free(&tl);
    PASS();
}

/* ─── Test 9: Tokenize comments ─────────────────────────────────────────── */

static void test_tokenize_comments(void) {
    TEST("Lexer: comments (#)");
    token_list_t tl;
    assert(tokenize("echo hello # this is a comment", &tl) == SH_OK);
    assert(tl.count == 3);  /* echo, hello, EOF */
    token_list_free(&tl);
    PASS();
}

/* ─── Test 10: Tokenize semicolons ──────────────────────────────────────── */

static void test_tokenize_semicolons(void) {
    TEST("Lexer: semicolons (cmd1 ; cmd2)");
    token_list_t tl;
    assert(tokenize("echo hi ; echo bye", &tl) == SH_OK);
    assert(tl.tokens[2].type == TOK_SEMICOLON);
    token_list_free(&tl);
    PASS();
}

/* ─── Test 11: Parse simple command ─────────────────────────────────────── */

static void test_parse_simple(void) {
    TEST("Parser: simple command");
    token_list_t tl;
    tokenize("ls -la /tmp", &tl);
    command_list_t cl;
    assert(parse(&tl, &cl) == SH_OK);
    assert(cl.num_pipelines == 1);
    assert(cl.pipelines[0].num_commands == 1);
    assert(cl.pipelines[0].commands[0].argc == 3);
    assert(strcmp(cl.pipelines[0].commands[0].args[0], "ls") == 0);
    command_list_free(&cl);
    token_list_free(&tl);
    PASS();
}

/* ─── Test 12: Parse pipeline ───────────────────────────────────────────── */

static void test_parse_pipeline(void) {
    TEST("Parser: pipeline (cmd1 | cmd2 | cmd3)");
    token_list_t tl;
    tokenize("cat file | grep pattern | wc -l", &tl);
    command_list_t cl;
    assert(parse(&tl, &cl) == SH_OK);
    assert(cl.num_pipelines == 1);
    assert(cl.pipelines[0].num_commands == 3);
    assert(strcmp(cl.pipelines[0].commands[0].args[0], "cat") == 0);
    assert(strcmp(cl.pipelines[0].commands[1].args[0], "grep") == 0);
    assert(strcmp(cl.pipelines[0].commands[2].args[0], "wc") == 0);
    command_list_free(&cl);
    token_list_free(&tl);
    PASS();
}

/* ─── Test 13: Parse with redirections ──────────────────────────────────── */

static void test_parse_redirects(void) {
    TEST("Parser: I/O redirections");
    token_list_t tl;
    tokenize("sort < input.txt > output.txt", &tl);
    command_list_t cl;
    assert(parse(&tl, &cl) == SH_OK);
    assert(cl.pipelines[0].commands[0].argc == 1);
    assert(cl.pipelines[0].commands[0].num_redirects == 2);
    assert(cl.pipelines[0].commands[0].redirects[0].type == REDIR_IN);
    assert(strcmp(cl.pipelines[0].commands[0].redirects[0].filename, "input.txt") == 0);
    assert(cl.pipelines[0].commands[0].redirects[1].type == REDIR_OUT);
    command_list_free(&cl);
    token_list_free(&tl);
    PASS();
}

/* ─── Test 14: Parse background ─────────────────────────────────────────── */

static void test_parse_background(void) {
    TEST("Parser: background execution (&)");
    token_list_t tl;
    tokenize("sleep 100 &", &tl);
    command_list_t cl;
    assert(parse(&tl, &cl) == SH_OK);
    assert(cl.pipelines[0].background == true);
    command_list_free(&cl);
    token_list_free(&tl);
    PASS();
}

/* ─── Test 15: Parse conditional ────────────────────────────────────────── */

static void test_parse_conditional(void) {
    TEST("Parser: conditional (cmd1 && cmd2 || cmd3)");
    token_list_t tl;
    tokenize("make && make install || echo failed", &tl);
    command_list_t cl;
    assert(parse(&tl, &cl) == SH_OK);
    assert(cl.num_pipelines == 3);
    assert(cl.connectors[0] == CONN_NONE);
    assert(cl.connectors[1] == CONN_AND);
    assert(cl.connectors[2] == CONN_OR);
    command_list_free(&cl);
    token_list_free(&tl);
    PASS();
}

/* ─── Test 16: Parse command list ───────────────────────────────────────── */

static void test_parse_command_list(void) {
    TEST("Parser: command list (cmd1 ; cmd2 ; cmd3)");
    token_list_t tl;
    tokenize("echo a ; echo b ; echo c", &tl);
    command_list_t cl;
    assert(parse(&tl, &cl) == SH_OK);
    assert(cl.num_pipelines == 3);
    assert(cl.connectors[1] == CONN_SEMI);
    assert(cl.connectors[2] == CONN_SEMI);
    command_list_free(&cl);
    token_list_free(&tl);
    PASS();
}

/* ─── Test 17: Alias set/lookup ─────────────────────────────────────────── */

static void test_alias(void) {
    TEST("Builtins: alias set and lookup");
    alias_table_t at;
    alias_init(&at);
    alias_set(&at, "ll", "ls -la");
    assert(alias_lookup(&at, "ll") != NULL);
    assert(strcmp(alias_lookup(&at, "ll"), "ls -la") == 0);
    assert(alias_lookup(&at, "missing") == NULL);
    alias_unset(&at, "ll");
    assert(alias_lookup(&at, "ll") == NULL);
    PASS();
}

/* ─── Test 18: History ──────────────────────────────────────────────────── */

static void test_history(void) {
    TEST("Builtins: history add and count");
    history_t h;
    history_init(&h);
    history_add(&h, "ls");
    history_add(&h, "pwd");
    history_add(&h, "echo hello");
    assert(history_count(&h) == 3);
    /* Duplicate suppression */
    history_add(&h, "echo hello");
    assert(history_count(&h) == 3);
    history_free(&h);
    PASS();
}

/* ─── Test 19: Builtin detection ────────────────────────────────────────── */

static void test_is_builtin(void) {
    TEST("Builtins: is_builtin detection");
    assert(is_builtin("cd") == true);
    assert(is_builtin("pwd") == true);
    assert(is_builtin("exit") == true);
    assert(is_builtin("jobs") == true);
    assert(is_builtin("fg") == true);
    assert(is_builtin("help") == true);
    assert(is_builtin("ls") == false);
    assert(is_builtin("grep") == false);
    assert(is_builtin(NULL) == false);
    PASS();
}

/* ─── Test 20: Tilde expansion ──────────────────────────────────────────── */

static void test_tilde_expansion(void) {
    TEST("Lexer: tilde expansion (~)");
    const char *home = getenv("HOME");
    if (!home) { PASS(); return; }

    token_list_t tl;
    tokenize("echo ~", &tl);
    assert(tl.count == 3);
    assert(strcmp(tl.tokens[1].value, home) == 0);
    token_list_free(&tl);
    PASS();
}

/* ─── Test 21: Variable expansion ───────────────────────────────────────── */

static void test_variable_expansion(void) {
    TEST("Lexer: variable expansion ($VAR, ${VAR})");
    setenv("MYVAR", "testvalue", 1);

    token_list_t tl;
    tokenize("echo $MYVAR", &tl);
    assert(tl.count == 3);
    assert(strcmp(tl.tokens[1].value, "testvalue") == 0);
    token_list_free(&tl);

    tokenize("echo ${MYVAR}", &tl);
    assert(tl.count == 3);
    assert(strcmp(tl.tokens[1].value, "testvalue") == 0);
    token_list_free(&tl);

    unsetenv("MYVAR");
    PASS();
}

/* ─── Test 22: Append redirection ───────────────────────────────────────── */

static void test_tokenize_append(void) {
    TEST("Lexer: append redirection (>>)");
    token_list_t tl;
    assert(tokenize("echo hello >> log.txt", &tl) == SH_OK);
    assert(tl.tokens[2].type == TOK_REDIR_APPEND);
    token_list_free(&tl);
    PASS();
}

/* ─── Main ──────────────────────────────────────────────────────────────── */

int main(void) {
    printf("\n=== ForgeShell Test Suite ===\n\n");

    test_tokenize_simple();
    test_tokenize_pipe();
    test_tokenize_redirects();
    test_tokenize_logical();
    test_tokenize_background();
    test_tokenize_single_quotes();
    test_tokenize_double_quotes();
    test_tokenize_escape();
    test_tokenize_comments();
    test_tokenize_semicolons();
    test_parse_simple();
    test_parse_pipeline();
    test_parse_redirects();
    test_parse_background();
    test_parse_conditional();
    test_parse_command_list();
    test_alias();
    test_history();
    test_is_builtin();
    test_tilde_expansion();
    test_variable_expansion();
    test_tokenize_append();

    printf("\n=== Results: %d/%d passed ===\n\n", tests_passed, tests_run);
    return (tests_passed == tests_run) ? 0 : 1;
}
