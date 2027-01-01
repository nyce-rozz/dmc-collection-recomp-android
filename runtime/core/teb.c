/* TEB/PEB falsos e pilha de guest por thread. GPL-3.0 */
#define _GNU_SOURCE
#include "rt.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/mman.h>
#include <sys/syscall.h>

static __thread RtThread *t_self;
static uint8_t *g_peb;
static pthread_once_t g_peb_once = PTHREAD_ONCE_INIT;

_Noreturn void rt_fatal(const char *kind, const char *fmt, ...)
{
    va_list ap;
    fprintf(stderr, "FATAL %s ", kind);
    va_start(ap, fmt); vfprintf(stderr, fmt, ap); va_end(ap);
    fputc('\n', stderr); fflush(stderr); fflush(stdout);
    _exit(3);
}

static void peb_alloc(void) { g_peb = calloc(1, RT_PEB_SIZE); }
uint8_t *rt_peb(void) { pthread_once(&g_peb_once, peb_alloc); return g_peb; }

RtThread *rt_self(void) { return t_self; }

RtThread *rt_thread_init_current(uint64_t stack_size)
{
    long page = sysconf(_SC_PAGESIZE);
    stack_size = (stack_size + page - 1) & ~(uint64_t)(page - 1);
    RtThread *t = calloc(1, sizeof *t);
    uint8_t *teb = calloc(1, RT_TEB_SIZE);
    uint8_t *stk = mmap(NULL, stack_size + page, PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (!t || !teb || stk == MAP_FAILED) rt_fatal("thread", "out of memory for guest stack/TEB");
    mprotect(stk, page, PROT_NONE);                     /* guarda abaixo da pilha */
    t->teb = teb;
    t->stack_limit = (uint64_t)(uintptr_t)(stk + page);
    t->stack_base = t->stack_limit + stack_size;
    t->tid = (uint32_t)syscall(SYS_gettid);
    *(uint64_t *)(teb + TEB_STACK_BASE) = t->stack_base;
    *(uint64_t *)(teb + TEB_STACK_LIMIT) = t->stack_limit;
    *(uint64_t *)(teb + TEB_SELF) = (uint64_t)(uintptr_t)teb;
    *(uint64_t *)(teb + TEB_PID) = (uint64_t)getpid();
    *(uint64_t *)(teb + TEB_TID) = t->tid;
    *(uint64_t *)(teb + TEB_PEB) = (uint64_t)(uintptr_t)rt_peb();
    t->cpu.rsp = t->stack_base - 8;
    t->cpu.mxcsr = 0x1F80;
    t_self = t;
    return t;
}

static uint8_t *teb_at(uint64_t off, int size)
{
    if (!t_self) rt_fatal("gs", "access at +0x%llx from a non-guest thread", (unsigned long long)off);
    if (off + (uint64_t)size > RT_TEB_SIZE) rt_fatal("gs", "offset +0x%llx outside the TEB", (unsigned long long)off);
    return t_self->teb + off;
}

uint64_t rt_gs_read(uint64_t off, int size)
{
    uint8_t *p = teb_at(off, size);
    if (size == 8) { uint64_t v; memcpy(&v, p, 8); return v; }
    uint32_t v; memcpy(&v, p, 4); return v;
}

void rt_gs_write(uint64_t off, uint64_t v, int size)
{
    uint8_t *p = teb_at(off, size);
    if (size == 8) memcpy(p, &v, 8); else { uint32_t w = (uint32_t)v; memcpy(p, &w, 4); }
}
