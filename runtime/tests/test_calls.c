/* Hand-written test of dispatch, the HLE call ABI, guest calls and thunks. GPL-3.0 */
#include "hle.h"
#include "t.h"

/* Funções "traduzidas" de teste, no estilo do lifter. */
static void L_add(CPU *c) { c->rax = c->rcx + c->rdx; c->rsp += 8; }
static uint64_t seen_rsp, seen_a4, seen_a5;
static void L_probe(CPU *c) { seen_rsp = c->rsp; seen_a4 = rd64(c->rsp + 0x28); seen_a5 = rd64(c->rsp + 0x30); c->rax = 77; c->rsp += 8; }

const recomp_entry_t recomp_dispatch_table[] = { { 0x140001000ull, L_add }, { 0x140002000ull, L_probe } };
const uint32_t recomp_dispatch_count = 2;

static const hle_import_t imps[] = {
    { 0x14036A000ull, "KERNEL32.dll", "Six" },
    { 0x14036A008ull, "KERNEL32.dll", "Foo" },
    { 0x14036A010ull, "d3d11.dll", "D3D11CreateDeviceAndSwapChain" },
};

static uint64_t six[6];
static void h_six(CPU *c) { for (int i = 0; i < 6; i++) six[i] = HLE_ARG(c, i); HLE_RET(c, 0xABCD); }

static CPU *cpu(void) { RtThread *t = rt_self() ? rt_self() : rt_thread_init_current(1 << 20); return &t->cpu; }

static void dispatch_finds_lifted(void)
{
    CPU *c = cpu(); uint64_t sp = c->rsp;
    c->rcx = 40; c->rdx = 2;
    push64(c, 0x1); dispatch(c, 0x140001000ull);
    CHECK(c->rax == 42 && c->rsp == sp);
}

static void child_miss(void) { CPU *c = cpu(); c->rip = 0x140005555; dispatch(c, 0x140009999ull); }
static void dispatch_miss_is_fatal(void)
{
    char out[512];
    CHECK(t_fork(child_miss, out, sizeof out) == 3);
    CHECK(strstr(out, "FATAL dispatch miss 0x140009999") != NULL);
}

static void hle_args_and_return(void)
{
    CPU *c = cpu(); uint64_t sp = (c->rsp & ~15ull) - 0x40;
    c->rsp = sp;
    c->rcx = 1; c->rdx = 2; c->r8 = 3; c->r9 = 4;
    wr64(sp + 0x20, 5); wr64(sp + 0x28, 6);          /* o chamador põe os args 5 e 6 acima do shadow */
    push64(c, 0x140001234ull); dispatch(c, HLE_SENTINEL(0));
    for (int i = 0; i < 6; i++) CHECK(six[i] == (uint64_t)i + 1);
    CHECK(c->rax == 0xABCD);
    CHECK(c->rsp == sp);
}

static void child_unimpl(void) { CPU *c = cpu(); push64(c, 1); dispatch(c, HLE_SENTINEL(1)); }
static void unimplemented_import_is_fatal(void)
{
    char out[512];
    CHECK(t_fork(child_unimpl, out, sizeof out) == 3);
    CHECK(strstr(out, "FATAL import unimplemented KERNEL32.dll!Foo") != NULL);
}

static void call_guest_alignment_and_stack_args(void)
{
    CPU *c = cpu(); c->rsp = (c->rsp & ~15ull) - 8;   /* rsp % 16 == 8, como dentro de um handler */
    uint64_t sp = c->rsp;
    uint64_t args[6] = { 10, 20, 30, 40, 50, 60 };
    CHECK(rt_call_guest(c, 0x140002000ull, 6, args) == 77);
    CHECK(seen_rsp % 16 == 8);
    CHECK(seen_a4 == 50 && seen_a5 == 60);
    CHECK(c->rsp == sp);
    CHECK(rt_call_guest(c, 0x140001000ull, 2, args) == 30);
}

static void child_stop(void) { CPU *c = cpu(); push64(c, 1); dispatch(c, HLE_SENTINEL(2)); }
static void stop_exits_with_code(void)
{
    char out[512];
    CHECK(t_fork(child_stop, out, sizeof out) == 42);
    CHECK(strstr(out, "STOP d3d11!D3D11CreateDeviceAndSwapChain") != NULL);
}

static int thunk_hits; static void *thunk_ctx;
static void t_fn(CPU *c, void *ctx) { thunk_hits++; thunk_ctx = ctx; HLE_RET(c, HLE_ARG(c, 1) * 2); }
static void thunk_routes_with_context(void)
{
    CPU *c = cpu(); int tag; uint64_t sp = c->rsp;
    uint64_t t = rt_thunk_new(t_fn, &tag);
    CHECK(t >= RT_THUNK_BASE && t < RT_THUNK_BASE + 8ull * RT_THUNK_MAX);
    uint64_t a[2] = { 0, 21 };
    CHECK(rt_call_guest(c, t, 2, a) == 42 && thunk_hits == 1 && thunk_ctx == &tag && c->rsp == sp);
}
static void fake_object_vfuncs_return_zero(void)
{
    CPU *c = cpu();
    uint64_t o = rt_fake_object("ISteamController", 64);
    CHECK(o && rd64(o));
    uint64_t self = o;
    c->rax = 7;
    rt_call_guest(c, rd64(rd64(o) + 8 * 5), 1, &self);          /* o->vtbl[5](o) */
    CHECK(c->rax == 0);
    CHECK(rt_fake_object("ISteamController", 64) != o);
}

int main(void)
{
    rt_hle_register("kernel32.DLL", "Six", h_six);
    rt_hle_stop("d3d11.dll", "D3D11CreateDeviceAndSwapChain", 42);
    CHECK(rt_hle_resolve(imps, 3) == 1);
    RUN(dispatch_finds_lifted);
    RUN(dispatch_miss_is_fatal);
    RUN(hle_args_and_return);
    RUN(unimplemented_import_is_fatal);
    RUN(call_guest_alignment_and_stack_args);
    RUN(stop_exits_with_code);
    RUN(thunk_routes_with_context);
    RUN(fake_object_vfuncs_return_zero);
    DONE();
}
