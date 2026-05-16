/*
 * exec.c — fork/exec the pipeline.
 *
 * For each command in the pipeline we fork a child. The N-th child's stdout
 * is wired to the (N+1)-th child's stdin via pipe(). Redirections are applied
 * AFTER pipe wiring so a `>` overrides a piped stdout.
 *
 * One subtlety: a single-command pipeline that's a builtin must run in the
 * parent process (so `cd` works). Pipelines with >1 commands run each stage
 * in a child even for builtins — `echo foo | grep f` forks an echo child.
 */

#define _POSIX_C_SOURCE 200809L
#define _GNU_SOURCE 1

#include "../include/kirsh.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static int open_redir(const char *path, int flags, mode_t mode)
{
    int fd = open(path, flags, mode);
    if (fd < 0) { fprintf(stderr, "kirsh: %s: %s\n", path, strerror(errno)); return -1; }
    return fd;
}

static void apply_redirs(const kirsh_cmd_t *c)
{
    if (c->in_file) {
        int fd = open_redir(c->in_file, O_RDONLY, 0);
        if (fd < 0) _exit(127);
        if (dup2(fd, 0) < 0) _exit(127);
        close(fd);
    }
    if (c->out_file) {
        int flags = O_WRONLY | O_CREAT | (c->out_append ? O_APPEND : O_TRUNC);
        int fd = open_redir(c->out_file, flags, 0644);
        if (fd < 0) _exit(127);
        if (dup2(fd, 1) < 0) _exit(127);
        close(fd);
    }
    if (c->err_file) {
        int fd = open_redir(c->err_file, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd < 0) _exit(127);
        if (dup2(fd, 2) < 0) _exit(127);
        close(fd);
    }
}

int kirsh_exec(const kirsh_pipeline_t *p)
{
    if (p->n == 0) return 0;

    /* Single-command pipeline: if it's a builtin, run it in the parent so
     * shell-state-changing builtins (cd, export, ...) work. Honor
     * redirections by dup'ing the targets onto 0/1/2 around the call. */
    if (p->n == 1) {
        const kirsh_cmd_t *c = &p->cmds[0];
        static const char *BI[] = {
            "cd","pwd","echo","export","unset","env","help","exit","history",NULL
        };
        int is_bi = 0;
        for (int i = 0; c->argv[0] && BI[i]; i++)
            if (strcmp(c->argv[0], BI[i]) == 0) { is_bi = 1; break; }
        if (is_bi) {
            int saved_in = -1, saved_out = -1, saved_err = -1;
            int ok = 1;
            if (c->in_file) {
                int fd = open_redir(c->in_file, O_RDONLY, 0);
                if (fd < 0) ok = 0;
                else { saved_in = dup(0); dup2(fd, 0); close(fd); }
            }
            if (ok && c->out_file) {
                int flags = O_WRONLY | O_CREAT | (c->out_append ? O_APPEND : O_TRUNC);
                int fd = open_redir(c->out_file, flags, 0644);
                if (fd < 0) ok = 0;
                else { fflush(stdout); saved_out = dup(1); dup2(fd, 1); close(fd); }
            }
            if (ok && c->err_file) {
                int fd = open_redir(c->err_file, O_WRONLY | O_CREAT | O_TRUNC, 0644);
                if (fd < 0) ok = 0;
                else { fflush(stderr); saved_err = dup(2); dup2(fd, 2); close(fd); }
            }
            int rc = 1;
            if (ok) {
                kirsh_try_builtin(c->argc, (char **)c->argv, &rc);
                fflush(stdout); fflush(stderr);
            }
            if (saved_in  >= 0) { dup2(saved_in,  0); close(saved_in);  }
            if (saved_out >= 0) { dup2(saved_out, 1); close(saved_out); }
            if (saved_err >= 0) { dup2(saved_err, 2); close(saved_err); }
            return rc;
        }
    }

    /* Build pipes between consecutive commands. */
    int pipes[KIRSH_MAX_PIPELINE - 1][2];
    int npipes = p->n - 1;
    for (int i = 0; i < npipes; i++) {
        if (pipe(pipes[i]) < 0) { perror("pipe"); return -1; }
    }

    pid_t pids[KIRSH_MAX_PIPELINE];
    int   spawned = 0;

    for (int i = 0; i < p->n; i++) {
        const kirsh_cmd_t *c = &p->cmds[i];
        pid_t pid = fork();
        if (pid < 0) { perror("fork"); break; }
        if (pid == 0) {
            /* child: restore default signal handling */
            signal(SIGINT, SIG_DFL);
            signal(SIGPIPE, SIG_DFL);

            /* wire stdin from previous pipe */
            if (i > 0) {
                if (dup2(pipes[i - 1][0], 0) < 0) _exit(127);
            }
            /* wire stdout to next pipe */
            if (i < p->n - 1) {
                if (dup2(pipes[i][1], 1) < 0) _exit(127);
            }
            /* close all pipe fds in child */
            for (int k = 0; k < npipes; k++) { close(pipes[k][0]); close(pipes[k][1]); }

            apply_redirs(c);

            /* run builtin in child if pipeline > 1 (output is the builtin's job) */
            int rc;
            if (kirsh_try_builtin(c->argc, (char **)c->argv, &rc)) {
                fflush(stdout);
                _exit(rc);
            }
            execvp(c->argv[0], c->argv);
            fprintf(stderr, "kirsh: %s: %s\n", c->argv[0], strerror(errno));
            _exit(127);
        }
        pids[spawned++] = pid;
    }
    /* parent: close all pipe fds */
    for (int k = 0; k < npipes; k++) { close(pipes[k][0]); close(pipes[k][1]); }

    /* wait for all */
    int last_rc = 0;
    for (int i = 0; i < spawned; i++) {
        int status;
        if (waitpid(pids[i], &status, 0) < 0) {
            if (errno == EINTR) { i--; continue; }
            perror("waitpid"); continue;
        }
        if (WIFEXITED(status))      last_rc = WEXITSTATUS(status);
        else if (WIFSIGNALED(status)) last_rc = 128 + WTERMSIG(status);
    }
    return last_rc;
}
