/* KERNEL32: threads. GPL-3.0 */
#define _GNU_SOURCE
#include "hle_all.h"
#include <sched.h>
#include <time.h>
#include <unistd.h>

static void h_CreateThread(CPU *c)
{
    uint64_t stack = ARG(1), start = ARG(2), param = ARG(3), tidp = ARG(5);
    uint32_t flags = (uint32_t)ARG(4);
    if (flags & 4) rt_fatal("k32", "CreateThread CREATE_SUSPENDED (ResumeThread is not imported)");
    RtGuestThread *g = rt_thread_spawn(start, param, stack);
    if (tidp) wr32(tidp, g->tid);
    RET(rt_handle_new(RH_THREAD, g));
}

static void h_GetCurrentThreadId(CPU *c) { RET(rt_self() ? rt_self()->tid : 0); }
static void h_GetCurrentProcessId(CPU *c) { RET((uint32_t)getpid()); }
static void h_SwitchToThread(CPU *c) { sched_yield(); RET(1); }

static void h_Sleep(CPU *c)
{
    uint32_t ms = (uint32_t)ARG(0);
    if (!ms) { sched_yield(); return; }
    struct timespec t = { ms / 1000, (long)(ms % 1000) * 1000000L };
    while (nanosleep(&t, &t)) {}
}

void rt_k32_register_thread(void)
{
    const char *K = "KERNEL32.dll";
    REG(K, CreateThread); REG(K, GetCurrentThreadId); REG(K, GetCurrentProcessId);
    REG(K, SwitchToThread); REG(K, Sleep);
}
