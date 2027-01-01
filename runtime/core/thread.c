/* Threads do guest: pthread + CPU/TEB/pilha próprios + chamada Win64 da função inicial. GPL-3.0 */
#include "hle.h"
#include <pthread.h>
#include <semaphore.h>
#include <stdlib.h>

void (*rt_on_thread_start)(RtThread *t);

typedef struct { uint64_t start, param, stack; RtGuestThread *g; sem_t ready; } Start;

static void *trampoline(void *arg)
{
    Start *s = arg;
    RtGuestThread *g = s->g;
    uint64_t start = s->start, param = s->param;
    RtThread *t = rt_thread_init_current(s->stack ? s->stack : (1u << 20));
    g->tid = t->tid;
    sem_post(&s->ready);                       /* s deixa de existir depois disto */
    if (rt_on_thread_start) rt_on_thread_start(t);
    g->exit_code = rt_call_guest(&t->cpu, start, 1, &param) & 0xFFFFFFFFu;
    rt_waitable_set(g->done);
    return NULL;
}

RtGuestThread *rt_thread_spawn(uint64_t start, uint64_t param, uint64_t stack_size)
{
    RtGuestThread *g = calloc(1, sizeof *g);
    g->done = rt_waitable_new(1, 0);
    Start s = { start, param, stack_size, g };
    sem_init(&s.ready, 0, 0);
    pthread_t th; pthread_attr_t a;
    pthread_attr_init(&a); pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    pthread_attr_setstacksize(&a, 8u << 20);  /* pilha do host (o C traduzido recursa nela); a do guest é separada */
    if (pthread_create(&th, &a, trampoline, &s)) rt_fatal("thread", "pthread_create failed");
    pthread_attr_destroy(&a);
    while (sem_wait(&s.ready)) {}
    sem_destroy(&s.ready);
    return g;
}
