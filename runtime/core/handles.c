/* Tabela de handles do guest (múltiplos de 4, a partir de 0x100). GPL-3.0 */
#include "rt.h"
#include <pthread.h>
#include <stdlib.h>

typedef struct { RtHandleKind kind; void *obj; } H;
static H *g_h; static size_t g_n;
static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
#define H_FIRST 0x100u

static int64_t idx(uint64_t h)
{
    if (h < H_FIRST || h % 4) return -1;
    uint64_t i = (h - H_FIRST) / 4;
    return i < g_n ? (int64_t)i : -1;
}

uint64_t rt_handle_new(RtHandleKind k, void *obj)
{
    pthread_mutex_lock(&g_mu);
    size_t i = 0;
    while (i < g_n && g_h[i].kind) i++;
    if (i == g_n) {
        size_t cap = g_n ? 2 * g_n : 64;
        g_h = realloc(g_h, cap * sizeof *g_h);
        for (size_t j = g_n; j < cap; j++) g_h[j].kind = 0;
        g_n = cap;
    }
    g_h[i].kind = k; g_h[i].obj = obj;
    pthread_mutex_unlock(&g_mu);
    return H_FIRST + 4 * (uint64_t)i;
}

void *rt_handle_get(uint64_t h, RtHandleKind k)
{
    pthread_mutex_lock(&g_mu);
    int64_t i = idx(h);
    void *o = i >= 0 && g_h[i].kind == k ? g_h[i].obj : NULL;
    pthread_mutex_unlock(&g_mu);
    return o;
}

int rt_handle_close(uint64_t h)
{
    pthread_mutex_lock(&g_mu);
    int64_t i = idx(h);
    int r = i >= 0 && g_h[i].kind ? (g_h[i].kind = 0, 0) : -1;
    pthread_mutex_unlock(&g_mu);
    return r;
}
