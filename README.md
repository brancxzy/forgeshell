# ForgeShell

A Unix shell built from scratch in C — process forking, pipes, I/O redirection, job control, and signal handling.

ForgeShell implements the core features of a real Unix shell: command parsing with quoting and variable expansion, multi-stage pipelines, I/O redirection, background job control with `fg`/`bg`, conditional execution (`&&`, `||`), and 14 built-in commands — all in ~4,000 lines of C.

## Features

- **Command Execution** — `fork()` + `execvp()` with proper process group management
- **Pipelines** — Multi-stage pipes (`cmd1 | cmd2 | cmd3`) using `pipe()` + `dup2()`
- **I/O Redirection** — Input (`<`), output (`>`), append (`>>`), stderr (`2>`, `2>>`), and combined (`&>`)
- **Job Control** — Background execution (`&`), `jobs`, `fg`, `bg`, Ctrl-Z suspend (SIGTSTP), Ctrl-C interrupt (SIGINT)
- **Conditional Execution** — `&&` (run if success), `||` (run if failure), `;` (unconditional)
- **Quoting** — Single quotes (literal), double quotes (with `$VAR` expansion), backslash escaping
- **Variable Expansion** — `$VAR`, `${VAR}`, `$$` (PID), with tilde expansion (`~`)
- **14 Built-in Commands** — `cd`, `pwd`, `exit`, `export`, `unset`, `echo`, `alias`, `unalias`, `history`, `jobs`, `fg`, `bg`, `type`, `help`
- **Command History** — Ring buffer with duplicate suppression
- **Aliases** — `alias ll='ls -la'` with expansion
- **Signal Handling** — SIGINT, SIGTSTP, SIGCHLD, SIGQUIT properly handled for shell vs child processes
- **Readline Support** — Line editing and history when readline is available
- **Script Execution** — Run script files or `-c` command strings
- **Color Prompt** — Shows current directory, red on error

## Architecture

```
Input: "ls -la | grep foo > out.txt &"
         │
         ▼
    ┌──────────┐
    │  Lexer   │  Tokenizes: words, operators, quotes, $expansion
    │          │  Handles: 'single' "double" \escape $VAR ${VAR} ~
    └────┬─────┘
         │ token_list_t
         ▼
    ┌──────────┐
    │  Parser  │  Builds: command_list → pipeline → command
    │          │  Parses: |  &&  ||  ;  &  < > >> 2> &>
    └────┬─────┘
         │ command_list_t
         ▼
    ┌──────────┐
    │ Executor │  fork() + execvp() for external commands
    │          │  pipe() + dup2() for pipelines
    │          │  open() + dup2() for redirections
    │          │  Builtins run in-process (no fork)
    └────┬─────┘
         │
    ┌────▼─────┐
    │   Jobs   │  Background/stopped process tracking
    │ Manager  │  waitpid(), SIGCHLD, fg/bg transitions
    └──────────┘
```

## Build

Requires a C11 compiler (GCC, Clang). Readline is optional but recommended.

```bash
make          # Build forgeshell binary
make test     # Build and run test suite (22 tests)
make clean    # Remove build artifacts
```

## Usage

```bash
./forgeshell                   # Interactive shell
./forgeshell script.sh         # Execute a script file
./forgeshell -c "echo hello"   # Execute a command string
```

### Example Session

```
ForgeShell v1.0 — type 'help' for commands
forgeshell ~ $ echo "Hello, World!"
Hello, World!

forgeshell ~ $ ls -la | grep ".c" | wc -l
3

forgeshell ~ $ echo hello > /tmp/test.txt && cat /tmp/test.txt
hello

forgeshell ~ $ sleep 100 &
[1] 12345

forgeshell ~ $ jobs
[1]  Running    sleep 100 &

forgeshell ~ $ fg %1
sleep 100
^Z
[1]  Stopped                 sleep 100

forgeshell ~ $ bg %1
[1]  sleep 100 &

forgeshell ~ $ cd /tmp && pwd
/tmp

forgeshell tmp $ export GREETING="hi there"
forgeshell tmp $ echo $GREETING
hi there

forgeshell tmp $ alias ll='ls -la'
forgeshell tmp $ type ll
ll is aliased to 'ls -la'

forgeshell tmp $ make && echo "Build succeeded" || echo "Build failed"
Build succeeded

forgeshell tmp $ history
     1  echo "Hello, World!"
     2  ls -la | grep ".c" | wc -l
     3  ...

forgeshell tmp $ exit
```

## Built-in Commands

| Command | Description |
|---------|-------------|
| `cd [dir]` | Change directory (`cd -` for previous, `cd` for home) |
| `pwd` | Print working directory |
| `echo [-n] [args]` | Print arguments (`-n` to suppress newline) |
| `export [VAR=val]` | Set/list environment variables |
| `unset VAR` | Remove environment variable |
| `alias [name=val]` | Set or list aliases |
| `unalias name` | Remove an alias |
| `history` | Show command history |
| `jobs` | List background/stopped jobs |
| `fg [%n]` | Bring job to foreground |
| `bg [%n]` | Resume stopped job in background |
| `type name` | Show how a command is interpreted |
| `help` | Show available commands |
| `exit [n]` | Exit with status code |

## Operators

| Operator | Description |
|----------|-------------|
| `\|` | Pipe stdout to next command |
| `&&` | Run next only if previous succeeded |
| `\|\|` | Run next only if previous failed |
| `;` | Run next unconditionally |
| `&` | Run pipeline in background |
| `<` | Redirect stdin from file |
| `>` | Redirect stdout to file (overwrite) |
| `>>` | Redirect stdout to file (append) |
| `2>` | Redirect stderr to file |
| `2>>` | Redirect stderr to file (append) |
| `&>` | Redirect both stdout and stderr |

## Project Structure

```
forgeshell/
├── include/
│   ├── common.h      # Types, constants, limits
│   ├── lexer.h       # Token types, tokenizer
│   ├── parser.h      # AST types, parser
│   ├── executor.h    # Command execution
│   ├── jobs.h        # Job control
│   └── builtins.h    # Built-in commands, aliases, history
├── src/
│   ├── main.c             # REPL loop, signal setup, prompt
│   ├── lexer/lexer.c      # Tokenizer with quoting + expansion
│   ├── parser/parser.c    # Recursive descent parser
│   ├── executor/executor.c # fork/exec/pipe/redirect
│   ├── builtins/builtins.c # 14 built-in commands
│   └── jobs/jobs.c        # Job control + process tracking
├── tests/
│   └── test_main.c   # 22-test suite
├── Makefile
└── README.md
```

## License

MIT
