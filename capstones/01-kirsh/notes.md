# Capstone 01 — Notes

## The fork/exec/pipe choreography for `a | b | c`

```
parent:
    pipe()  -> pipes[0]      (a's stdout -> b's stdin)
    pipe()  -> pipes[1]      (b's stdout -> c's stdin)

    fork() -> child_a
        dup2(pipes[0][1], 1)        # stdout = pipes[0].write
        close all pipe fds
        exec(a)
    fork() -> child_b
        dup2(pipes[0][0], 0)        # stdin  = pipes[0].read
        dup2(pipes[1][1], 1)        # stdout = pipes[1].write
        close all pipe fds
        exec(b)
    fork() -> child_c
        dup2(pipes[1][0], 0)        # stdin  = pipes[1].read
        close all pipe fds
        exec(c)

    parent closes ALL pipe fds
    waitpid for each child
```

**Closing pipe fds in the parent is critical.** A pipe's read-end gets
EOF only when *every* writer has closed its end. If the parent keeps a
pipe write-end open, `read()` on the read-end blocks forever — even
after the child exits.

## Why builtins must run in the parent (mostly)

`cd` changes `cwd` of the calling process. If you fork+`chdir`, the
parent's cwd doesn't change. Same for `export`, `unset`, etc.

For a single-command pipeline (`cd /tmp`), we run the builtin in the
parent. For a builtin inside a multi-command pipeline (`echo foo | grep
f`), we run it in a child — the user clearly wants pipeline semantics,
and `echo` doesn't need to mutate parent state.

## Redirecting a builtin's stdout

To support `pwd > file.txt`, we'd normally redirect inside a child. But
builtins must run in the parent. The trick:

```c
int saved_out = dup(1);          // save current stdout
int new_fd    = open(file, ...);
dup2(new_fd, 1);                 // stdout now points to file
close(new_fd);
run_builtin();
fflush(stdout);                  // flush before restoring!
dup2(saved_out, 1);              // restore
close(saved_out);
```

The `fflush(stdout)` is easy to forget. Without it, libc's userspace
buffer for stdout still contains "/tmp\n", and when we restore stdout
the buffer eventually flushes to the **original** stdout — completely
defeating the redirect.

## Signal handling

The shell ignores SIGINT (well, swallows it without doing anything) so
Ctrl-C while the user is typing doesn't kill the shell. Children get
**`SIG_DFL`** restored before `exec()`, so Ctrl-C kills the child but
returns to the shell prompt.

`SIGPIPE` is ignored in the shell — if a builtin like `pwd` writes to
a pipe whose reader has closed, we don't want to die.

## Tokenisation is harder than it looks

```
echo "hello world" > "out file"
```

A naive split on whitespace breaks `hello world` into two args. We
have to track quoting state across the whole line. Likewise:

```
echo $HOME/Documents
```

Without proper word-boundary tracking we'd emit two arguments instead
of one. Our parser builds each "word" character-by-character, expanding
`$VAR` inline, and only emits a complete word at the next unquoted
whitespace.

## The `read_line` abstraction

When `libreadline-dev` is installed, we get nice history (up arrow),
emacs/vi bindings, filename completion. When it's not, we fall back to
plain `fgets`. The Makefile checks for `/usr/include/readline/readline.h`
at build time and sets `-DHAVE_READLINE`.

This is the same pattern most real Unix tools use — `vim`, `bash`,
`psql` all gracefully degrade if readline isn't available, though they
typically prefer to link against it.

## What we deliberately punted on

- **Job control** (`&`, `fg`, `bg`, `^Z`). The kernel-level machinery
  is process groups (`tcsetpgrp`, `setpgid`) and is ~300 LOC to get
  right.
- **Globbing** (`*.c`). One call to `glob(3)` per word, easy add.
- **`$(command)` substitution**. Needs a recursive parse: parse, exec,
  capture stdout, substitute into outer command.
- **Scripting** (if/while/for). At that point we're a real language
  and need an AST + evaluator. Different lecture.
