/* Mini-framework de teste. GPL-3.0 */
#ifndef T_H
#define T_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
static int t_fail, t_pass, t_cur_failed;
#define CHECK(cond) do { if (!(cond)) { fprintf(stderr, "  %s:%d: CHECK(%s)\n", __FILE__, __LINE__, #cond); t_cur_failed = 1; } } while (0)
#define RUN(fn) do { t_cur_failed = 0; fn(); if (t_cur_failed) { t_fail++; printf("FAIL %s\n", #fn); } else { t_pass++; printf("PASS %s\n", #fn); } } while (0)
#define DONE() do { printf("%d/%d passed\n", t_pass, t_pass + t_fail); return t_fail ? 1 : 0; } while (0)
/* Roda fn num filho; devolve o status de saída e o stdout+stderr do filho em out. */
static int t_fork(void (*fn)(void), char *out, size_t cap)
{
    int p[2]; if (pipe(p)) return -1;
    pid_t pid = fork();
    if (pid == 0) { dup2(p[1], 1); dup2(p[1], 2); close(p[0]); fn(); exit(0); }
    close(p[1]); size_t n = 0; ssize_t r;
    while (n + 1 < cap && (r = read(p[0], out + n, cap - 1 - n)) > 0) n += (size_t)r;
    out[n] = 0; close(p[0]);
    int st; waitpid(pid, &st, 0);
    return WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
}
#endif
