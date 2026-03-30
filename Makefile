# ──────────────────────────────────────────────────────────────────────────────
# ForgeShell — Makefile
# ──────────────────────────────────────────────────────────────────────────────

CC       = cc
CFLAGS   = -Wall -Wextra -std=c11 -g -O2 -Iinclude -D_GNU_SOURCE
LDFLAGS  =

# Try to link readline if available
READLINE := $(shell echo 'int main(){return 0;}' | $(CC) -x c - -lreadline -o /dev/null 2>/dev/null && echo yes || echo no)
ifeq ($(READLINE),yes)
  CFLAGS  += -DHAVE_READLINE
  LDFLAGS += -lreadline
endif

# ─── Source files ─────────────────────────────────────────────────────────

SRCS = src/main.c \
       src/lexer/lexer.c \
       src/parser/parser.c \
       src/executor/executor.c \
       src/builtins/builtins.c \
       src/jobs/jobs.c

OBJS = $(SRCS:.c=.o)

TEST_SRCS = tests/test_main.c \
            src/lexer/lexer.c \
            src/parser/parser.c \
            src/builtins/builtins.c \
            src/jobs/jobs.c

TEST_OBJS = $(TEST_SRCS:.c=.o)

# ─── Targets ─────────────────────────────────────────────────────────────

.PHONY: all clean test install

all: forgeshell

forgeshell: $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

test: forgeshell_test
	./forgeshell_test

forgeshell_test: $(TEST_OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

install: forgeshell
	cp forgeshell /usr/local/bin/forgeshell

# ─── Implicit rules ──────────────────────────────────────────────────────

%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<

# ─── Clean ────────────────────────────────────────────────────────────────

clean:
	rm -f $(OBJS) $(TEST_OBJS) forgeshell forgeshell_test
