/*
 * kirsh.c — REPL.
 *
 * Reads a line at a time (via readline if available, else fgets), parses,
 * executes, reports.
 */

#define _POSIX_C_SOURCE 200809L
#define _GNU_SOURCE 1

#include "../include/kirsh.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifdef HAVE_READLINE
#include <readline/readline.h>
#include <readline/history.h>
#endif

extern int kirsh_should_quit;

static void on_sigint(int sig) { (void)sig; /* swallow; readline handles redisplay */ }

#define PROMPT_CAP 1024

static char *make_prompt(char buf[PROMPT_CAP])
{
    char cwd[512] = "?";
    (void)!getcwd(cwd, sizeof cwd);
    /* short-form: replace $HOME prefix with ~ */
    const char *home = getenv("HOME");
    const char *display = cwd;
    char tilded[512];
    if (home && strncmp(cwd, home, strlen(home)) == 0) {
        snprintf(tilded, sizeof tilded, "~%.500s", cwd + strlen(home));
        display = tilded;
    }
    snprintf(buf, PROMPT_CAP, "kirsh:%.500s$ ", display);
    return buf;
}

static char *read_line(int tty)
{
#ifdef HAVE_READLINE
    if (tty) {
        char p[PROMPT_CAP];
        char *line = readline(make_prompt(p));
        if (line && *line) add_history(line);
        return line;
    }
#endif
    if (tty) { char p[PROMPT_CAP]; fputs(make_prompt(p), stdout); fflush(stdout); }
    char *buf = malloc(KIRSH_MAX_LINE);
    if (!buf) return NULL;
    if (!fgets(buf, KIRSH_MAX_LINE, stdin)) { free(buf); return NULL; }
    size_t L = strlen(buf);
    while (L > 0 && (buf[L-1] == '\n' || buf[L-1] == '\r')) buf[--L] = '\0';
    return buf;
}

int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    int tty = isatty(fileno(stdin));

    /* Ignore SIGINT in the shell itself; children get SIG_DFL via exec.c. */
    struct sigaction sa = {0};
    sa.sa_handler = on_sigint;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    sigaction(SIGINT, &sa, NULL);
    signal(SIGPIPE, SIG_IGN);

    if (tty) puts("kirsh — type 'help' for builtins, 'exit' to quit");

    while (!kirsh_should_quit) {
        char *line = read_line(tty);
        if (!line) break;
        if (line[0] == '\0') { free(line); continue; }

        kirsh_parsed_t parsed = {0};
        char err[128] = {0};
        if (kirsh_parse(line, &parsed, err) < 0) {
            fprintf(stderr, "kirsh: parse error: %s\n", err);
            free(line);
            continue;
        }
        if (parsed.pipeline.n == 0) { kirsh_parsed_free(&parsed); free(line); continue; }
        kirsh_exec(&parsed.pipeline);
        kirsh_parsed_free(&parsed);
        free(line);
    }
    return 0;
}
