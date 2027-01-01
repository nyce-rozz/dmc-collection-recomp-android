/* Ponte COM: proxies que o guest vê no lugar dos objetos do DXVK. Hand-written. GPL-3.0
 *
 * Um proxy é memória do host (identidade com o guest) no formato de um objeto COM:
 * { vtbl de thunks da interface, ponteiro do host, interface, marca }. O mesmo (host, interface)
 * dá sempre o mesmo proxy; o Release que leva o host a 0 o libera. */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rt.h"
#include "com_bridge.h"
#include "bridge.h"

typedef struct Proxy { uint64_t vtbl; void *host; const BrIface *iface; uint64_t magic; struct Proxy *next_h, *next_p; } Proxy;
#define MAGIC 0x59584f5250524231ull      /* "1BRPROXY" */
#define NB 4096u
static Proxy *g_by_host[NB], *g_by_addr[NB];
static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;

static unsigned hh(const void *host, const BrIface *i) { uintptr_t k = (uintptr_t)host ^ ((uintptr_t)i << 7); k ^= k >> 17; k *= 0x9E3779B97F4A7C15ull; return (unsigned)(k >> 40) % NB; }
static unsigned ha(uint64_t p) { uint64_t k = p >> 4; k *= 0x9E3779B97F4A7C15ull; return (unsigned)(k >> 40) % NB; }

const BrIface *br_iface_by_iid(const void *iid)
{
    for (int i = 0; i < br_nifaces; i++) if (!memcmp(br_ifaces[i].iid, iid, 16)) return &br_ifaces[i];
    return NULL;
}

const BrIface *br_iface_by_name(const char *name)
{
    for (int i = 0; i < br_nifaces; i++) if (!strcmp(br_ifaces[i].name, name)) return &br_ifaces[i];
    return NULL;
}

uint64_t br_wrap(void *host, const BrIface *i)
{
    if (!host) return 0;
    if (!i) rt_fatal("bridge", "wrap of %p without an interface", host);
    if (!i->guest_vtbl) rt_fatal("bridge", "br_init not called");
    pthread_mutex_lock(&g_mu);
    unsigned b = hh(host, i);
    for (Proxy *p = g_by_host[b]; p; p = p->next_h)
        if (p->host == host && p->iface == i) { pthread_mutex_unlock(&g_mu); return (uint64_t)(uintptr_t)p; }
    Proxy *p = aligned_alloc(16, sizeof(Proxy));
    *p = (Proxy){ (uint64_t)(uintptr_t)i->guest_vtbl, host, i, MAGIC, g_by_host[b], NULL };
    g_by_host[b] = p;
    unsigned a = ha((uint64_t)(uintptr_t)p);
    p->next_p = g_by_addr[a]; g_by_addr[a] = p;
    pthread_mutex_unlock(&g_mu);
    return (uint64_t)(uintptr_t)p;
}

static Proxy *find(uint64_t proxy)
{
    for (Proxy *p = g_by_addr[ha(proxy)]; p; p = p->next_p) if ((uint64_t)(uintptr_t)p == proxy) return p;
    return NULL;
}

void *br_unwrap(uint64_t proxy)
{
    if (!proxy) return NULL;
    pthread_mutex_lock(&g_mu);
    Proxy *p = find(proxy);
    pthread_mutex_unlock(&g_mu);
    if (!p) rt_fatal("bridge", "0x%llx is not a proxy (guest passed a non-bridge COM pointer)", (unsigned long long)proxy);
    return p->host;
}

const BrIface *br_proxy_iface(uint64_t proxy)
{
    pthread_mutex_lock(&g_mu);
    Proxy *p = find(proxy);
    pthread_mutex_unlock(&g_mu);
    return p ? p->iface : NULL;
}

void br_after_release(uint64_t proxy, uint32_t refs)
{
    if (refs) return;
    pthread_mutex_lock(&g_mu);
    Proxy *p = find(proxy);
    if (p) {
        Proxy **q = &g_by_host[hh(p->host, p->iface)];
        while (*q && *q != p) q = &(*q)->next_h;
        if (*q) *q = p->next_h;
        q = &g_by_addr[ha(proxy)];
        while (*q && *q != p) q = &(*q)->next_p;
        if (*q) *q = p->next_p;
        p->magic = 0;
        free(p);
    }
    pthread_mutex_unlock(&g_mu);
}

uint64_t br_wrap_riid(const void *riid, void *host)
{
    if (!host) return 0;
    const BrIface *i = br_iface_by_iid(riid);
    if (!i) {
        const uint8_t *g = riid;
        rt_fatal("bridge", "host returned an object for unknown IID %02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
                 g[3], g[2], g[1], g[0], g[5], g[4], g[7], g[6], g[8], g[9], g[10], g[11], g[12], g[13], g[14], g[15]);
    }
    return br_wrap(host, i);
}

float br_stack_float(CPU *c, int n)
{
    uint32_t u = rd32(c->rsp + 8 + 8ull * (uint64_t)n);
    float f; memcpy(&f, &u, 4); return f;
}

void *br_wstr_in(uint64_t s)
{
    if (!s) return NULL;
    size_t n = rt_u16len(s);
    uint32_t *w = malloc(4 * (n + 1)), k = 0;
    for (size_t i = 0; i < n; i++) {
        uint32_t u = rd16(s + 2 * i);
        if (u >= 0xD800 && u < 0xDC00 && i + 1 < n) {
            uint32_t v = rd16(s + 2 * (i + 1));
            if (v >= 0xDC00 && v < 0xE000) { u = 0x10000 + ((u - 0xD800) << 10) + (v - 0xDC00); i++; }
        }
        w[k++] = u;
    }
    w[k] = 0;
    return w;
}

/* UTF-32 (wchar_t do host) -> UTF-16 do guest, no máximo cap unidades com o NUL. */
void br_wchar_to_u16(uint64_t dst, const uint32_t *src, size_t cap)
{
    size_t o = 0;
    for (; *src && o + 1 < cap; src++) {
        uint32_t u = *src;
        if (u >= 0x10000) {
            if (o + 2 >= cap) break;
            u -= 0x10000; wr16(dst + 2 * o++, (uint16_t)(0xD800 + (u >> 10))); wr16(dst + 2 * o++, (uint16_t)(0xDC00 + (u & 0x3FF)));
        } else wr16(dst + 2 * o++, (uint16_t)u);
    }
    while (o < cap) wr16(dst + 2 * o++, 0);
}

static uint32_t g_presents;
void br_after_present(uint32_t hr)
{
    uint32_t n = __atomic_add_fetch(&g_presents, 1, __ATOMIC_RELAXED);
    if (n <= 5 || n % 600 == 0) fprintf(stderr, "bridge: IDXGISwapChain::Present #%u -> 0x%x\n", n, hr);
    const char *e = getenv("DMC3_EXIT_AFTER_PRESENTS");
    if (e && n >= (uint32_t)atoi(e)) { br_print_stats(); fflush(NULL); exit(0); }
}

void br_print_stats(void)
{
    if (!getenv("DMC3_BRIDGE_STATS")) return;
    FILE *f = fopen(getenv("DMC3_BRIDGE_STATS"), "w");
    if (!f) return;
    for (int k = 0; k < BR_NMETHODS; k++) if (br_calls[k]) fprintf(f, "%s %llu\n", br_method_names[k], (unsigned long long)br_calls[k]);
    fclose(f);
}

void br_init_once(void)
{
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    pthread_once(&once, br_init);
}
