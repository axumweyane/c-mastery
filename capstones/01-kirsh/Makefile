# Capstone 01 — kirsh

CC       ?= gcc
STD       = -std=c11
WARN      = -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion \
            -Wnull-dereference -Wstrict-prototypes
CFLAGS    = $(STD) $(WARN) -O2 -g -Iinclude
DBGFLAGS  = $(STD) $(WARN) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude

# Auto-detect libreadline. Override with NO_READLINE=1.
HAVE_READLINE := $(shell test -f /usr/include/readline/readline.h && echo 1)
ifneq ($(NO_READLINE),)
    HAVE_READLINE :=
endif
ifeq ($(HAVE_READLINE),1)
    CFLAGS   += -DHAVE_READLINE
    DBGFLAGS += -DHAVE_READLINE
    LDLIBS   = -lreadline
else
    LDLIBS   =
endif

SRCS = src/kirsh.c src/parser.c src/builtin.c src/exec.c

.PHONY: all debug valgrind clean test

all: kirsh

kirsh: $(SRCS) include/kirsh.h
	$(CC) $(CFLAGS) $(SRCS) -o $@ $(LDLIBS)

# Sanitizer build: also force NO_READLINE to avoid noisy interposing.
debug: kirsh.dbg

kirsh.dbg: $(SRCS) include/kirsh.h
	$(CC) $(DBGFLAGS) -UHAVE_READLINE $(SRCS) -o $@

tests/test_parser: tests/test_parser.c src/parser.c include/kirsh.h
	$(CC) $(CFLAGS) tests/test_parser.c src/parser.c -o $@

test: tests/test_parser
	tests/test_parser

# Valgrind: feed a small script via stdin so we don't need a tty/interactive.
valgrind: kirsh
	@echo 'echo hello | tr a-z A-Z' | valgrind --leak-check=full \
	    --error-exitcode=99 --errors-for-leak-kinds=all ./kirsh

clean:
	rm -f kirsh kirsh.dbg tests/test_parser core core.* vgcore.*
