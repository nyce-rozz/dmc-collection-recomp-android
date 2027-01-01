/* api-ms-win-crt-runtime-l1-1-0: startup da CRT, argv, atexit, saída, _beginthreadex. GPL-3.0 */
#define _GNU_SOURCE
#include "hle_all.h"
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <unistd.h>

#define RT "api-ms-win-crt-runtime-l1-1-0.dll"
static char g_exe[] = "C:\\DMC3\\dmc3.exe", g_cmdline[] = "";
static char *g_argv[] = { g_exe, NULL };
static int32_t g_argc = 1;
static char **g_argvp = g_argv;

static void h__initterm(CPU *c)
{
    for (uint64_t p = ARG(0), end = ARG(1); p < end; p += 8) {
        uint64_t fn = rd64(p);
        if (fn) rt_call_guest(c, fn, 0, NULL);
    }
}

static void h__initterm_e(CPU *c)
{
    for (uint64_t p = ARG(0), end = ARG(1); p < end; p += 8) {
        uint64_t fn = rd64(p);
        if (!fn) continue;
        uint32_t r = (uint32_t)rt_call_guest(c, fn, 0, NULL);
        if (r) { RET(r); return; }
    }
    RET(0);
}

static void h__configure_narrow_argv(CPU *c) { RET(0); }
static void h__initialize_narrow_environment(CPU *c) { RET(0); }
static void h___p___argc(CPU *c) { RET((uint64_t)(uintptr_t)&g_argc); }
static void h___p___argv(CPU *c) { RET((uint64_t)(uintptr_t)&g_argvp); }
static void h__get_narrow_winmain_command_line(CPU *c) { RET((uint64_t)(uintptr_t)g_cmdline); }
static void h__set_app_type(CPU *c) { (void)c; }
static void h__seh_filter_exe(CPU *c) { RET(0); }          /* EXCEPTION_CONTINUE_SEARCH */

/* atexit: funções do guest, rodadas em ordem inversa por exit()/_cexit(). */
static uint64_t g_atexit[256]; static int g_natexit;
static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static int push_atexit(uint64_t fn)
{
    pthread_mutex_lock(&g_mu);
    int ok = g_natexit < 256;
    if (ok) g_atexit[g_natexit++] = fn;
    pthread_mutex_unlock(&g_mu);
    return ok ? 0 : -1;
}
static void run_atexit(CPU *c)
{
    for (;;) {
        pthread_mutex_lock(&g_mu);
        uint64_t fn = g_natexit ? g_atexit[--g_natexit] : 0;
        pthread_mutex_unlock(&g_mu);
        if (!fn) break;
        rt_call_guest(c, fn, 0, NULL);
    }
}
static void h__initialize_onexit_table(CPU *c) { memset((void *)(uintptr_t)ARG(0), 0, 24); RET(0); }
static void h__register_onexit_function(CPU *c) { RET((uint32_t)push_atexit(ARG(1))); }
static void h__crt_atexit(CPU *c) { RET((uint32_t)push_atexit(ARG(0))); }
static void h__register_thread_local_exe_atexit_callback(CPU *c) { (void)c; }

static void h_exit(CPU *c)
{
    int code = (int32_t)(uint32_t)ARG(0);
    run_atexit(c);
    fflush(NULL);
    exit(code);
}
static void h__exit(CPU *c) { fflush(NULL); _exit((int32_t)(uint32_t)ARG(0)); }
static void h__cexit(CPU *c) { run_atexit(c); }
static void h__c_exit(CPU *c) { (void)c; }
static void h_terminate(CPU *c) { (void)c; rt_fatal("cxx", "terminate() called"); }

static void h__beginthreadex(CPU *c)
{
    uint64_t stack = (uint32_t)ARG(1), start = ARG(2), arg = ARG(3), tidp = ARG(5);
    if ((uint32_t)ARG(4) & 4) rt_fatal("crt", "_beginthreadex CREATE_SUSPENDED (ResumeThread is not imported)");
    RtGuestThread *g = rt_thread_spawn(start, arg, stack);
    if (tidp) wr32(tidp, g->tid);
    RET(rt_handle_new(RH_THREAD, g));
}

void rt_register_ucrt_runtime(void)
{
    REG(RT, _initterm); REG(RT, _initterm_e); REG(RT, _configure_narrow_argv);
    REG(RT, _initialize_narrow_environment); REG(RT, __p___argc); REG(RT, __p___argv);
    REG(RT, _get_narrow_winmain_command_line); REG(RT, _set_app_type); REG(RT, _seh_filter_exe);
    REG(RT, _initialize_onexit_table); REG(RT, _register_onexit_function); REG(RT, _crt_atexit);
    REG(RT, _register_thread_local_exe_atexit_callback); REG(RT, exit); REG(RT, _exit);
    REG(RT, _cexit); REG(RT, _c_exit); REG(RT, terminate); REG(RT, _beginthreadex);
}
