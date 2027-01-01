/* KERNEL32: seções críticas, eventos, espera, SList. GPL-3.0 */
#define _GNU_SOURCE
#include "hle_all.h"
#include <pthread.h>
#include <stdlib.h>

/* CRITICAL_SECTION do guest (40 bytes): os 8 primeiros guardam um pthread_mutex recursivo do host. */
static pthread_mutex_t g_lazy = PTHREAD_MUTEX_INITIALIZER;

static pthread_mutex_t *cs_mutex(uint64_t cs)
{
    pthread_mutex_t *m = (pthread_mutex_t *)(uintptr_t)__atomic_load_n((uint64_t *)(uintptr_t)cs, __ATOMIC_ACQUIRE);
    if (m) return m;
    pthread_mutex_lock(&g_lazy);                 /* seção nunca inicializada: cria agora */
    m = (pthread_mutex_t *)(uintptr_t)rd64(cs);
    if (!m) {
        pthread_mutexattr_t a; pthread_mutexattr_init(&a);
        pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
        m = malloc(sizeof *m); pthread_mutex_init(m, &a); pthread_mutexattr_destroy(&a);
        __atomic_store_n((uint64_t *)(uintptr_t)cs, (uint64_t)(uintptr_t)m, __ATOMIC_RELEASE);
    }
    pthread_mutex_unlock(&g_lazy);
    return m;
}

static void h_InitializeCriticalSection(CPU *c) { memset((void *)(uintptr_t)ARG(0), 0, 40); cs_mutex(ARG(0)); }
static void h_EnterCriticalSection(CPU *c) { pthread_mutex_lock(cs_mutex(ARG(0))); }
static void h_LeaveCriticalSection(CPU *c) { pthread_mutex_unlock(cs_mutex(ARG(0))); }
static void h_DeleteCriticalSection(CPU *c)
{
    pthread_mutex_t *m = (pthread_mutex_t *)(uintptr_t)rd64(ARG(0));
    if (m) { pthread_mutex_destroy(m); free(m); }
    memset((void *)(uintptr_t)ARG(0), 0, 40);
}

static void h_CreateEventW(CPU *c)
{
    if (ARG(3)) rt_fatal("k32", "named event");
    RET(rt_handle_new(RH_EVENT, rt_waitable_new((int)(uint32_t)ARG(1), (int)(uint32_t)ARG(2))));
}

static void h_CreateEventExW(CPU *c)
{
    if (ARG(1)) rt_fatal("k32", "named event");
    uint32_t fl = (uint32_t)ARG(2);
    RET(rt_handle_new(RH_EVENT, rt_waitable_new(!!(fl & 1), !!(fl & 2))));
}

static RtWaitable *event(uint64_t h) { RtWaitable *w = rt_handle_get(h, RH_EVENT); if (!w) rt_set_last_error(6); return w; }
static void h_SetEvent(CPU *c) { RtWaitable *w = event(ARG(0)); if (w) rt_waitable_set(w); RET(!!w); }
static void h_ResetEvent(CPU *c) { RtWaitable *w = event(ARG(0)); if (w) rt_waitable_reset(w); RET(!!w); }

static void h_WaitForSingleObject(CPU *c)
{
    uint64_t h = ARG(0); uint32_t ms = (uint32_t)ARG(1);
    RtWaitable *w = rt_handle_get(h, RH_EVENT);
    RtGuestThread *t = w ? NULL : rt_handle_get(h, RH_THREAD);
    if (t) w = t->done;
    if (!w) { rt_set_last_error(6); RET(0xFFFFFFFFu); return; }      /* WAIT_FAILED */
    RET(rt_waitable_wait(w, ms) ? 0x102 : 0);                        /* WAIT_TIMEOUT / WAIT_OBJECT_0 */
}

static void h_InitializeSListHead(CPU *c) { memset((void *)(uintptr_t)ARG(0), 0, 16); }

int rt_k32_close_sync(uint64_t h)
{
    RtWaitable *w = rt_handle_get(h, RH_EVENT);
    if (w) { rt_handle_close(h); rt_waitable_free(w); return 1; }
    if (rt_handle_get(h, RH_THREAD)) { rt_handle_close(h); return 1; }  /* a thread segue; o objeto fica */
    return 0;
}

void rt_k32_register_sync(void)
{
    const char *K = "KERNEL32.dll";
    REG(K, InitializeCriticalSection); REG(K, EnterCriticalSection); REG(K, LeaveCriticalSection);
    REG(K, DeleteCriticalSection); REG(K, CreateEventW); REG(K, CreateEventExW); REG(K, SetEvent);
    REG(K, ResetEvent); REG(K, WaitForSingleObject); REG(K, InitializeSListHead);
}
