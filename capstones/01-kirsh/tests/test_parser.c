#include "../include/kirsh.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails = 0;
#define CHECK(cond) do { if (!(cond)) { fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); fails++; } } while (0)

static void dump_parse(const char *line)
{
    kirsh_parsed_t p; char err[128] = {0};
    int rc = kirsh_parse(line, &p, err);
    fprintf(stderr, "  parse('%s') rc=%d err='%s' n=%d\n", line, rc, err, p.pipeline.n);
    for (int i = 0; i < p.pipeline.n; i++) {
        fprintf(stderr, "    cmd %d argc=%d", i, p.pipeline.cmds[i].argc);
        for (int j = 0; j < p.pipeline.cmds[i].argc; j++) fprintf(stderr, " [%s]", p.pipeline.cmds[i].argv[j]);
        if (p.pipeline.cmds[i].in_file)  fprintf(stderr, " <%s",  p.pipeline.cmds[i].in_file);
        if (p.pipeline.cmds[i].out_file) fprintf(stderr, " %s%s", p.pipeline.cmds[i].out_append ? ">>" : ">", p.pipeline.cmds[i].out_file);
        if (p.pipeline.cmds[i].err_file) fprintf(stderr, " 2>%s", p.pipeline.cmds[i].err_file);
        fputc('\n', stderr);
    }
    kirsh_parsed_free(&p);
}

int main(void)
{
    kirsh_parsed_t p; char err[128];

    /* empty */
    CHECK(kirsh_parse("", &p, err) == 0 && p.pipeline.n == 0);
    kirsh_parsed_free(&p);

    /* simple */
    CHECK(kirsh_parse("ls", &p, err) == 0 && p.pipeline.n == 1 && p.pipeline.cmds[0].argc == 1 && strcmp(p.pipeline.cmds[0].argv[0], "ls") == 0);
    kirsh_parsed_free(&p);

    /* two args */
    CHECK(kirsh_parse("ls -la", &p, err) == 0 && p.pipeline.cmds[0].argc == 2);
    kirsh_parsed_free(&p);

    /* pipe */
    CHECK(kirsh_parse("ls | grep foo", &p, err) == 0 && p.pipeline.n == 2 && strcmp(p.pipeline.cmds[1].argv[0], "grep") == 0);
    kirsh_parsed_free(&p);

    /* triple pipe */
    CHECK(kirsh_parse("a | b | c", &p, err) == 0 && p.pipeline.n == 3);
    kirsh_parsed_free(&p);

    /* redirections */
    CHECK(kirsh_parse("echo hi > out.txt", &p, err) == 0 &&
          p.pipeline.cmds[0].out_file && strcmp(p.pipeline.cmds[0].out_file, "out.txt") == 0);
    kirsh_parsed_free(&p);

    CHECK(kirsh_parse("cat < in.txt", &p, err) == 0 &&
          p.pipeline.cmds[0].in_file && strcmp(p.pipeline.cmds[0].in_file, "in.txt") == 0);
    kirsh_parsed_free(&p);

    CHECK(kirsh_parse("cmd >> log.txt", &p, err) == 0 &&
          p.pipeline.cmds[0].out_file && p.pipeline.cmds[0].out_append == 1);
    kirsh_parsed_free(&p);

    CHECK(kirsh_parse("cmd 2> err.txt", &p, err) == 0 &&
          p.pipeline.cmds[0].err_file && strcmp(p.pipeline.cmds[0].err_file, "err.txt") == 0);
    kirsh_parsed_free(&p);

    /* combined: pipe + redirection */
    CHECK(kirsh_parse("a | b > out.txt", &p, err) == 0 && p.pipeline.n == 2 &&
          p.pipeline.cmds[1].out_file != NULL);
    kirsh_parsed_free(&p);

    /* quotes */
    CHECK(kirsh_parse("echo \"hello world\"", &p, err) == 0 &&
          p.pipeline.cmds[0].argc == 2 && strcmp(p.pipeline.cmds[0].argv[1], "hello world") == 0);
    kirsh_parsed_free(&p);

    CHECK(kirsh_parse("echo 'hello $world'", &p, err) == 0 &&
          strcmp(p.pipeline.cmds[0].argv[1], "hello $world") == 0);
    kirsh_parsed_free(&p);

    /* env expansion */
    setenv("KIRSH_TEST_VAR", "marker", 1);
    CHECK(kirsh_parse("echo $KIRSH_TEST_VAR", &p, err) == 0 &&
          strcmp(p.pipeline.cmds[0].argv[1], "marker") == 0);
    kirsh_parsed_free(&p);

    CHECK(kirsh_parse("echo ${KIRSH_TEST_VAR}suffix", &p, err) == 0 &&
          strcmp(p.pipeline.cmds[0].argv[1], "markersuffix") == 0);
    kirsh_parsed_free(&p);

    /* tilde */
    setenv("HOME", "/tmp/fakehome", 1);
    CHECK(kirsh_parse("ls ~/work", &p, err) == 0 &&
          strcmp(p.pipeline.cmds[0].argv[1], "/tmp/fakehome/work") == 0);
    kirsh_parsed_free(&p);

    /* comment */
    CHECK(kirsh_parse("echo hi # this is a comment", &p, err) == 0 &&
          p.pipeline.cmds[0].argc == 2);
    kirsh_parsed_free(&p);

    /* error: pipe at end */
    CHECK(kirsh_parse("ls |", &p, err) < 0);

    /* error: unclosed quote */
    CHECK(kirsh_parse("echo \"hi", &p, err) < 0);

    if (fails > 0) dump_parse("debug-dummy");
    printf("test_parser: %s (%d failures)\n", fails == 0 ? "PASS" : "FAIL", fails);
    return fails == 0 ? 0 : 1;
}
