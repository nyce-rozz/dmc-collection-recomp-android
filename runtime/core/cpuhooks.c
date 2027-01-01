/* cpuid/xgetbv com um perfil fixo (x86-64 básico: só SSE/SSE2/SSE3), e as saídas fatais.
 * Por quê: o lifter não traduz AVX, SSE4.x nem LZCNT; com essa resposta a CRT nunca os usa. GPL-3.0 */
#include "rt.h"

static void set4(CPU *c, uint32_t a, uint32_t b, uint32_t cc, uint32_t d)
{
    SET32(c->rax, a); SET32(c->rbx, b); SET32(c->rcx, cc); SET32(c->rdx, d);
}

void rt_cpuid(CPU *c)
{
    switch ((uint32_t)c->rax) {
    case 0:          set4(c, 1, 0x756e6547, 0x6c65746e, 0x49656e69); break; /* "GenuineIntel" */
    case 1:          set4(c, 0x000306C3, 0x00010800, 0x00000001, 0x078BFBFF); break;
    case 0x80000000: set4(c, 0x80000001, 0, 0, 0); break;
    case 0x80000001: set4(c, 0, 0, 0, 0x20100800); break;
    default:         set4(c, 0, 0, 0, 0); break;
    }
}

void rt_xgetbv(CPU *c) { SET32(c->rax, 0); SET32(c->rdx, 0); }

void rt_fastfail(CPU *c, uint32_t code)
{
    rt_fatal("fastfail", "code %u at 0x%llx", code, (unsigned long long)c->rip);
}

void rt_int3(CPU *c) { rt_fatal("int3", "at 0x%llx", (unsigned long long)c->rip); }
