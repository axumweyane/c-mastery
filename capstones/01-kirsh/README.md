# Capstone 01 — `kirsh`: a Unix Shell

## What it does

A working POSIX-ish shell. Features:

- **Pipelines**: `cmd1 | cmd2 | cmd3`
- **I/O redirection**: `cmd > out`, `cmd < in`, `cmd 2> err`, `cmd >> append`
- **Builtins**: `cd`, `pwd`, `export`, `unset`, `env`, `echo`, `help`, `exit`, `history`
- **Job control basics**: foreground only (no `&` backgrounding to keep code small),
  but **Ctrl-C is forwarded to children**, not the shell.
- **Signal handling**: SIGINT during a child kills the child, not the shell.
- **Environment variable expansion**: `echo $HOME`, `echo "$PATH"`.
- **Tilde expansion**: `cd ~`, `ls ~/work`.
- **Comments**: `# anything after a hash`.
- **Line editing**: GNU readline if installed (rich history, emacs/vi
  bindings, tab completion of filenames). **Falls back to plain `fgets`**
  if `libreadline-dev` isn't present.

## What it deliberately doesn't do

- Job control with `&`, `fg`, `bg`, suspend (`Ctrl-Z`). Adding these is
  ~300 lines of `tcsetpgrp` and process-group choreography — interesting
  but out of scope.
- Shell scripting language: no `if`/`for`/`while`, no functions, no `[ ]`.
- Globbing (`*.c`): could add via `glob(3)`, left as exercise.
- Command substitution `$(...)`.

The point is to learn fork/exec/pipe/dup2/waitpid, not to clone bash.

## Recommended viewing

- **Jacob Sorber — "Building a shell in C"** (a multi-part series)
  <https://www.youtube.com/playlist?list=PL9IEJIKnBJjFw2bH-EeF8frZroPpHFGoy>
- **Stephen Brennan — "Tutorial: write a shell in C"**
  <https://brennan.io/2015/01/16/write-a-shell-in-c/>

## Layout

```
src/
  kirsh.c          main loop, REPL, signal setup
  parser.c         tokenise + build a Command list (pipeline of commands)
  exec.c           fork/exec, pipe chain, redirection
  builtin.c        cd / pwd / export / ...
  history.c        ring buffer; readline integration if present
include/
  kirsh.h
tests/
  test_parser.c    unit tests for the parser
Makefile           builds; detects libreadline at make-time
test.sh            integration: spawn kirsh, run scripts via stdin, check output
notes.md
```

## Build / test

```bash
make                # auto-detects libreadline
./kirsh             # interactive
./kirsh < script.sh # batch
./test.sh
```

To force readline off (useful for sanitizer builds in valgrind):
```bash
make NO_READLINE=1
```
