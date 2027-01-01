/* Eventos Win32 (manual/auto reset) sobre pthread. GPL-3.0 */
#include "rt.h"
#include <pthread.h>
#include <stdlib.h>
#include <time.h>
#include <errno.h>

struct RtWaitable { pthread_mutex_t m; pthread_cond_t cv; int signaled, manual; };

RtWaitable *rt_waitable_new(int manual_reset, int initial)
{
    RtWaitable *w = calloc(1, sizeof *w);
    pthread_mutex_init(&w->m, NULL);
    pthread_condattr_t a; pthread_condattr_init(&a);
    pthread_condattr_setclock(&a, CLOCK_MONOTONIC);
    pthread_cond_init(&w->cv, &a);
    pthread_condattr_destroy(&a);
    w->manual = manual_reset; w->signaled = initial;
    return w;
}

void rt_waitable_set(RtWaitable *w)
{
    pthread_mutex_lock(&w->m); w->signaled = 1;
    if (w->manual) pthread_cond_broadcast(&w->cv); else pthread_cond_signal(&w->cv);
    pthread_mutex_unlock(&w->m);
}

void rt_waitable_reset(RtWaitable *w) { pthread_mutex_lock(&w->m); w->signaled = 0; pthread_mutex_unlock(&w->m); }

int rt_waitable_wait(RtWaitable *w, uint32_t ms)
{
    struct timespec until;
    clock_gettime(CLOCK_MONOTONIC, &until);
    until.tv_sec += ms / 1000; until.tv_nsec += (long)(ms % 1000) * 1000000L;
    if (until.tv_nsec >= 1000000000L) { until.tv_sec++; until.tv_nsec -= 1000000000L; }
    int r = 0;
    pthread_mutex_lock(&w->m);
    while (!w->signaled) {
        if (ms == 0) { r = 1; break; }
        if (ms == 0xFFFFFFFFu) pthread_cond_wait(&w->cv, &w->m);
        else if (pthread_cond_timedwait(&w->cv, &w->m, &until) == ETIMEDOUT && !w->signaled) { r = 1; break; }
    }
    if (!r && !w->manual) w->signaled = 0;
    pthread_mutex_unlock(&w->m);
    return r;
}

void rt_waitable_free(RtWaitable *w)
{
    if (!w) return;
    pthread_cond_destroy(&w->cv); pthread_mutex_destroy(&w->m); free(w);
}
