/* Objetos COM/C++ falsos: cada vfunc registra a primeira chamada e devolve 0. GPL-3.0 */
#define _GNU_SOURCE
#include "hle.h"
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>

typedef struct { const char *name; int index; int seen; } Slot;
typedef struct Vt { struct Vt *next; char *name; int n; uint64_t *vtbl; } Vt;
static Vt *g_vts;
static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;

static void vfunc(CPU *c, void *ctx)
{
    Slot *s = ctx;
    if (!__atomic_exchange_n(&s->seen, 1, __ATOMIC_RELAXED))
        fprintf(stderr, "fake: %s vfunc %d called -> 0\n", s->name, s->index);
    HLE_RET(c, 0);
}

uint64_t rt_fake_object(const char *name, int nslots)
{
    pthread_mutex_lock(&g_mu);
    Vt *v = g_vts;
    while (v && (strcmp(v->name, name) || v->n < nslots)) v = v->next;
    if (!v) {
        v = calloc(1, sizeof *v); v->name = strdup(name); v->n = nslots;
        v->vtbl = calloc((size_t)nslots, 8);
        for (int i = 0; i < nslots; i++) {
            Slot *s = calloc(1, sizeof *s); s->name = v->name; s->index = i;
            v->vtbl[i] = rt_thunk_new(vfunc, s);
        }
        v->next = g_vts; g_vts = v;
    }
    pthread_mutex_unlock(&g_mu);
    uint64_t *obj = calloc(1, 64);
    obj[0] = (uint64_t)(uintptr_t)v->vtbl;
    return (uint64_t)(uintptr_t)obj;
}
