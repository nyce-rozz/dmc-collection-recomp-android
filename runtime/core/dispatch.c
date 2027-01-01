/* dispatch(): endereço do guest -> função traduzida, handler HLE ou erro fatal. GPL-3.0 */
#include "hle.h"

#pragma weak recomp_dispatch_table
#pragma weak recomp_dispatch_count

__attribute__((weak)) int rt_dispatch_host(CPU *c, uint64_t va) { (void)c; (void)va; return 0; }

static void (*lookup(uint64_t va))(CPU *)
{
    if (!&recomp_dispatch_count) return NULL;
    uint64_t key = va - (uint64_t)g_image_delta;
    uint32_t lo = 0, hi = recomp_dispatch_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        uint64_t v = recomp_dispatch_table[mid].va;
        if (v == key) return recomp_dispatch_table[mid].fn;
        if (v < key) lo = mid + 1; else hi = mid;
    }
    return NULL;
}

void dispatch(CPU *c, uint64_t va)
{
    void (*fn)(CPU *) = lookup(va);
    if (fn) { fn(c); return; }
    if (va >= HLE_BASE && va < HLE_BASE + (uint64_t)HLE_COUNT * HLE_STRIDE && (va - HLE_BASE) % HLE_STRIDE == 0) {
        rt_hle_call(c, (uint32_t)((va - HLE_BASE) / HLE_STRIDE));
        return;
    }
    if (rt_dispatch_host(c, va)) return;
    rt_fatal("dispatch", "miss 0x%llx from rip 0x%llx", (unsigned long long)va, (unsigned long long)c->rip);
}

void dispatch_jmp(CPU *c, uint64_t va) { dispatch(c, va); }

uint64_t rt_call_guest(CPU *c, uint64_t fn, int nargs, const uint64_t *args)
{
    uint64_t saved = c->rsp;
    int nstack = nargs > 4 ? nargs - 4 : 0;
    c->rsp = (saved - 8 * (uint64_t)nstack - 0x20) & ~15ull;
    for (int i = 4; i < nargs; i++) wr64(c->rsp + 0x20 + 8 * (uint64_t)(i - 4), args[i]);
    if (nargs > 0) c->rcx = args[0];
    if (nargs > 1) c->rdx = args[1];
    if (nargs > 2) c->r8 = args[2];
    if (nargs > 3) c->r9 = args[3];
    uint64_t frame = c->rsp;
    push64(c, RT_RETURN_MARKER);
    dispatch(c, fn);
    if (c->rsp != frame)
        rt_fatal("abi", "guest call 0x%llx returned with rsp 0x%llx, expected 0x%llx",
                 (unsigned long long)fn, (unsigned long long)c->rsp, (unsigned long long)frame);
    c->rsp = saved;
    return c->rax;
}
