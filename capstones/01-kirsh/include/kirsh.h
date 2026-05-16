#ifndef KIRSH_H
#define KIRSH_H

#include <stddef.h>

#define KIRSH_MAX_ARGS    64
#define KIRSH_MAX_LINE    4096
#define KIRSH_MAX_PIPELINE 8

/* One command in a pipeline: argv and optional redirections. */
typedef struct {
    char  *argv[KIRSH_MAX_ARGS + 1];   /* NULL-terminated */
    int    argc;
    char  *in_file;       /* '<' redirection or NULL */
    char  *out_file;      /* '>' redirection or NULL */
    int    out_append;    /* 1 for '>>', 0 for '>' */
    char  *err_file;      /* '2>' redirection or NULL */
} kirsh_cmd_t;

/* A pipeline = ordered list of commands. */
typedef struct {
    kirsh_cmd_t cmds[KIRSH_MAX_PIPELINE];
    int         n;
} kirsh_pipeline_t;

/* Owns a backing buffer; pointers in cmds[] alias into it. */
typedef struct {
    char *buf;
    size_t buflen;
    kirsh_pipeline_t pipeline;
} kirsh_parsed_t;

/* Tokenise + parse a single command line.
 *   line: input string (will be modified in-place)
 * Returns 0 on success, -1 on parse error (with reason in errbuf). */
int kirsh_parse(const char *line, kirsh_parsed_t *out, char errbuf[128]);

/* Free anything allocated by kirsh_parse. */
void kirsh_parsed_free(kirsh_parsed_t *p);

/* Execute a parsed pipeline.
 * Returns the exit status of the last command, or -1 on fork/exec error. */
int kirsh_exec(const kirsh_pipeline_t *p);

/* Builtins. Returns 1 if argv[0] was a builtin (and ran it), 0 otherwise. */
int kirsh_try_builtin(int argc, char **argv, int *rc_out);

#endif
