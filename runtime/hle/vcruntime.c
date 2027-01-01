/* VCRUNTIME140(_1) e MSVCP140. GPL-3.0
 * Exceções C++: o exe usa __CxxFrameHandler4, que o eh64 do pcrecomp (só FH3) não lê, e o lift não
 * gerou pontos de captura. No M1a, um throw é fatal e diz o tipo e o what() da exceção. */
#define _GNU_SOURCE
#include "hle_all.h"
#include <stdio.h>
#include <stdlib.h>

#define S(p) ((char *)(uintptr_t)(p))
#define CS(p) ((const char *)(uintptr_t)(p))
#define PTR(p) ((uint64_t)(uintptr_t)(p))
#define VC "VCRUNTIME140.dll"

static void h_memcpy(CPU *c) { memcpy(S(ARG(0)), CS(ARG(1)), ARG(2)); RET(ARG(0)); }
static void h_memmove(CPU *c) { memmove(S(ARG(0)), CS(ARG(1)), ARG(2)); RET(ARG(0)); }
static void h_memset(CPU *c) { memset(S(ARG(0)), (int)(uint8_t)ARG(1), ARG(2)); RET(ARG(0)); }
static void h_memcmp(CPU *c) { RET((uint32_t)memcmp(CS(ARG(0)), CS(ARG(1)), ARG(2))); }
static void h_strstr(CPU *c) { RET(PTR(strstr(CS(ARG(0)), CS(ARG(1))))); }
static void h_strrchr(CPU *c) { RET(PTR(strrchr(CS(ARG(0)), (int)(uint8_t)ARG(1)))); }

static uint64_t image_base(void) { return rd64(PTR(rt_peb() + PEB_IMAGE_BASE)); }

static void h__CxxThrowException(CPU *c)
{
    uint64_t obj = ARG(0), ti = ARG(1), base = image_base();
    const char *type = "?";
    if (ti) {
        uint64_t cta = base + rd32(ti + 12);
        if (rd32(cta)) type = CS(base + rd32(base + rd32(cta + 4) + 4) + 16);  /* 1º CatchableType -> TypeDescriptor.name */
    }
    const char *what = obj && strstr(type, "exception") ? CS(rd64(obj + 8)) : NULL;
    rt_fatal("cxx", "throw %s%s%s at 0x%llx", type, what ? " what=" : "", what ? what : "",
             (unsigned long long)rd64(c->rsp));
}

static void h___CxxFrameHandler4(CPU *c) { (void)c; rt_fatal("todo", "__CxxFrameHandler4 called"); }
static void h___C_specific_handler(CPU *c) { (void)c; rt_fatal("todo", "__C_specific_handler called"); }
static void h___std_terminate(CPU *c) { (void)c; rt_fatal("cxx", "std::terminate"); }
static void h__purecall(CPU *c) { (void)c; rt_fatal("cxx", "pure virtual call"); }

static __thread uint64_t t_cur_exc, t_cur_ctx;
static void h___current_exception(CPU *c) { RET(PTR(&t_cur_exc)); }
static void h___current_exception_context(CPU *c) { RET(PTR(&t_cur_ctx)); }

/* __std_exception_data { const char *what; bool do_free; } */
static void h___std_exception_copy(CPU *c)
{
    uint64_t from = ARG(0), to = ARG(1);
    const char *w = CS(rd64(from));
    if (rd8(from + 8) && w) { wr64(to, PTR(strdup(w))); wr8(to + 8, 1); }
    else { wr64(to, PTR(w)); wr8(to + 8, 0); }
}
static void h___std_exception_destroy(CPU *c)
{
    uint64_t d = ARG(0);
    if (rd8(d + 8)) free(S(rd64(d)));
    wr64(d, 0); wr8(d + 8, 0);
}

/* dynamic_cast via RTTI x64 (RVAs). Herança simples e múltipla não ambígua; bases virtuais via vbtable. */
static int td_same(uint64_t a, uint64_t b) { return a == b || !strcmp(CS(a + 16), CS(b + 16)); }
static void h___RTDynamicCast(CPU *c)
{
    uint64_t in = ARG(0), target = ARG(3);
    int is_ref = (int)(uint32_t)ARG(4);
    if (!in) { RET(0); return; }
    uint64_t col = rd64(rd64(in) - 8);
    uint64_t base = col - rd32(col + 20);                       /* pSelf */
    uint64_t complete = in - rd32(col + 4);
    if (rd32(col + 8)) complete -= (uint64_t)(int64_t)(int32_t)rd32(in - rd32(col + 8));
    uint64_t chd = base + rd32(col + 16);
    uint32_t n = rd32(chd + 8);
    uint64_t bca = base + rd32(chd + 12);
    for (uint32_t i = 0; i < n; i++) {
        uint64_t bcd = base + rd32(bca + 4 * i);
        if (!td_same(base + rd32(bcd), target)) continue;
        int32_t mdisp = (int32_t)rd32(bcd + 8), pdisp = (int32_t)rd32(bcd + 12), vdisp = (int32_t)rd32(bcd + 16);
        uint64_t p = complete;
        if (pdisp >= 0) p += (uint64_t)(int64_t)pdisp + (uint64_t)(int64_t)(int32_t)rd32(rd64(complete + (uint64_t)pdisp) + (uint64_t)vdisp);
        RET(p + (uint64_t)(int64_t)mdisp);
        return;
    }
    if (is_ref) rt_fatal("cxx", "bad_cast to %s", CS(target + 16));
    RET(0);
}

static void h_xout_of_range(CPU *c) { rt_fatal("cxx", "std::out_of_range: %s", CS(ARG(0))); }
static void h_xlength_error(CPU *c) { rt_fatal("cxx", "std::length_error: %s", CS(ARG(0))); }

void rt_register_vcruntime(void)
{
    REG(VC, memcpy); REG(VC, memmove); REG(VC, memset); REG(VC, memcmp); REG(VC, strstr); REG(VC, strrchr);
    REG(VC, _CxxThrowException); REG(VC, __C_specific_handler); REG(VC, __std_terminate); REG(VC, _purecall);
    REG(VC, __current_exception); REG(VC, __current_exception_context); REG(VC, __std_exception_copy);
    REG(VC, __std_exception_destroy); REG(VC, __RTDynamicCast);
    REG("VCRUNTIME140_1.dll", __CxxFrameHandler4);
    rt_hle_register("MSVCP140.dll", "?_Xout_of_range@std@@YAXPEBD@Z", h_xout_of_range);
    rt_hle_register("MSVCP140.dll", "?_Xlength_error@std@@YAXPEBD@Z", h_xlength_error);
}
