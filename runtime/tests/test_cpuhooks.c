#include "rt.h"
#include "t.h"

static void teb_self_and_stack(void)
{
    RtThread *t = rt_thread_init_current(1 << 20);
    CHECK(t == rt_self());
    CHECK(rt_gs_read(0x30, 8) == (uint64_t)(uintptr_t)t->teb);
    CHECK(rt_gs_read(0x08, 8) == t->stack_base);
    CHECK(t->stack_base - rt_gs_read(0x10, 8) == (1u << 20));
    CHECK(rt_gs_read(0x60, 8) == (uint64_t)(uintptr_t)rt_peb());
    rt_gs_write(0x68, 0x1234, 4);
    CHECK(rt_gs_read(0x68, 4) == 0x1234);
    CHECK(t->cpu.rsp % 16 == 8);
}

static void cpuid_leaf(CPU *c, uint32_t leaf) { memset(c, 0, sizeof *c); c->rax = leaf; rt_cpuid(c); }

static void cpuid_profile_denies_avx_sse4(void)
{
    CPU c;
    cpuid_leaf(&c, 0);
    CHECK(c.rax >= 1);
    CHECK(c.rbx == 0x756e6547 && c.rdx == 0x49656e69 && c.rcx == 0x6c65746e); /* GenuineIntel */
    cpuid_leaf(&c, 1);
    CHECK(c.rcx & 1);                                                  /* SSE3 */
    int bad[] = { 9, 19, 20, 23, 27, 28 };                             /* SSSE3 4.1 4.2 POPCNT OSXSAVE AVX */
    for (unsigned i = 0; i < sizeof bad / sizeof *bad; i++) CHECK(!(c.rcx & (1u << bad[i])));
    CHECK(c.rdx & (1u << 26));                                         /* SSE2 */
    cpuid_leaf(&c, 7);
    CHECK(c.rax == 0 && c.rbx == 0 && c.rcx == 0 && c.rdx == 0);
    cpuid_leaf(&c, 0x80000001);
    CHECK(!(c.rcx & (1u << 5)));                                       /* LZCNT */
    c.rax = c.rdx = 0xdead; c.rcx = 0; rt_xgetbv(&c);
    CHECK(c.rax == 0 && c.rdx == 0);
}

static void child_fastfail(void) { CPU c; memset(&c, 0, sizeof c); c.rip = 0x140001000; rt_fastfail(&c, 7); }

static void fastfail_exits_3(void)
{
    char out[512];
    CHECK(t_fork(child_fastfail, out, sizeof out) == 3);
    CHECK(strstr(out, "FATAL fastfail code 7") != NULL);
}

int main(void)
{
    RUN(teb_self_and_stack);
    RUN(cpuid_profile_denies_avx_sse4);
    RUN(fastfail_exits_3);
    DONE();
}
