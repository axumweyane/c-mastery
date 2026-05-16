/*
 * builtin.c — shell builtins.
 *
 * Builtins run in the parent process (unlike external commands) so they
 * can modify state like cwd and environment.
 */

#define _POSIX_C_SOURCE 200809L

#include "../include/kirsh.h"

#include <errno.h>
#include <limits.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

extern char **environ;

static int bi_cd(int argc, char **argv)
{
    const char *target = NULL;
    if (argc < 2) {
        target = getenv("HOME");
        if (!target) {
            struct passwd *pw = getpwuid(getuid());
            if (pw) target = pw->pw_dir;
        }
        if (!target) { fputs("cd: HOME not set\n", stderr); return 1; }
    } else if (argc == 2) {
        target = argv[1];
    } else {
        fputs("cd: too many args\n", stderr); return 1;
    }
    if (chdir(target) < 0) { fprintf(stderr, "cd: %s: %s\n", target, strerror(errno)); return 1; }
    char buf[PATH_MAX];
    if (getcwd(buf, sizeof buf)) setenv("PWD", buf, 1);
    return 0;
}

static int bi_pwd(int argc, char **argv)
{
    (void)argc; (void)argv;
    char buf[PATH_MAX];
    if (!getcwd(buf, sizeof buf)) { perror("pwd"); return 1; }
    puts(buf);
    return 0;
}

static int bi_echo(int argc, char **argv)
{
    int newline = 1;
    int start = 1;
    if (argc > 1 && strcmp(argv[1], "-n") == 0) { newline = 0; start = 2; }
    for (int i = start; i < argc; i++) {
        fputs(argv[i], stdout);
        if (i + 1 < argc) putchar(' ');
    }
    if (newline) putchar('\n');
    return 0;
}

static int bi_export(int argc, char **argv)
{
    if (argc == 1) {
        for (char **e = environ; *e; e++) printf("%s\n", *e);
        return 0;
    }
    for (int i = 1; i < argc; i++) {
        char *eq = strchr(argv[i], '=');
        if (!eq) { fprintf(stderr, "export: bad assignment '%s'\n", argv[i]); return 1; }
        *eq = '\0';
        if (setenv(argv[i], eq + 1, 1) < 0) { *eq = '='; return 1; }
        *eq = '=';
    }
    return 0;
}

static int bi_unset(int argc, char **argv)
{
    for (int i = 1; i < argc; i++) {
        if (unsetenv(argv[i]) < 0) { perror("unset"); return 1; }
    }
    return 0;
}

static int bi_env(int argc, char **argv)
{
    (void)argc; (void)argv;
    for (char **e = environ; *e; e++) printf("%s\n", *e);
    return 0;
}

static int bi_help(int argc, char **argv)
{
    (void)argc; (void)argv;
    puts("kirsh — minimal shell");
    puts("builtins: cd, pwd, echo, export, unset, env, history, help, exit");
    puts("features: pipes (|), redirections (< > >> 2>), $VAR, ~, '...', \"...\"");
    return 0;
}

static int bi_exit(int argc, char **argv)
{
    int rc = 0;
    if (argc > 1) rc = atoi(argv[1]);
    /* shell main loop checks for this magic flag */
    extern int kirsh_should_quit;
    kirsh_should_quit = 1;
    return rc;
}

int kirsh_should_quit = 0;

int kirsh_try_builtin(int argc, char **argv, int *rc_out)
{
    if (argc < 1) return 0;
    const char *n = argv[0];
    if (strcmp(n, "cd")     == 0) { *rc_out = bi_cd(argc, argv);     return 1; }
    if (strcmp(n, "pwd")    == 0) { *rc_out = bi_pwd(argc, argv);    return 1; }
    if (strcmp(n, "echo")   == 0) { *rc_out = bi_echo(argc, argv);   return 1; }
    if (strcmp(n, "export") == 0) { *rc_out = bi_export(argc, argv); return 1; }
    if (strcmp(n, "unset")  == 0) { *rc_out = bi_unset(argc, argv);  return 1; }
    if (strcmp(n, "env")    == 0) { *rc_out = bi_env(argc, argv);    return 1; }
    if (strcmp(n, "help")   == 0) { *rc_out = bi_help(argc, argv);   return 1; }
    if (strcmp(n, "exit")   == 0) { *rc_out = bi_exit(argc, argv);   return 1; }
    return 0;
}
