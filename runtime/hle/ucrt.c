/* UCRT (api-ms-win-crt-*): strings, stdio, math, heap, conversão, tempo, utilidades, locale. GPL-3.0 */
#define _GNU_SOURCE
#include "hle_all.h"
#include "ucrt_printf.h"
#include <stdio.h>
#include <stdlib.h>
#include <strings.h>
#include <ctype.h>
#include <math.h>
#include <time.h>

#define S(p) ((char *)(uintptr_t)(p))
#define CS(p) ((const char *)(uintptr_t)(p))
#define PTR(p) ((uint64_t)(uintptr_t)(p))

/* ---- string ---- */
static void h_strlen(CPU *c) { RET(strlen(CS(ARG(0)))); }
static void h_strnlen(CPU *c) { RET(strnlen(CS(ARG(0)), ARG(1))); }
static void h_strcmp(CPU *c) { RET((uint32_t)strcmp(CS(ARG(0)), CS(ARG(1)))); }
static void h_strncmp(CPU *c) { RET((uint32_t)strncmp(CS(ARG(0)), CS(ARG(1)), ARG(2))); }
static void h__stricmp(CPU *c) { RET((uint32_t)strcasecmp(CS(ARG(0)), CS(ARG(1)))); }
static void h_strcpy(CPU *c) { RET(PTR(strcpy(S(ARG(0)), CS(ARG(1))))); }
static void h_strncpy(CPU *c) { RET(PTR(strncpy(S(ARG(0)), CS(ARG(1)), ARG(2)))); }
static void h__strdup(CPU *c) { RET(ARG(0) ? PTR(strdup(CS(ARG(0)))) : 0); }
static void h__strupr(CPU *c) { for (char *p = S(ARG(0)); *p; p++) *p = (char)toupper((unsigned char)*p); RET(ARG(0)); }

/* ---- stdio ---- */
static uint8_t g_iob[3][64];                     /* FILE* falsos para stdin/stdout/stderr */
static int32_t g_commode;
static void h___acrt_iob_func(CPU *c) { uint32_t i = (uint32_t)ARG(0); RET(i < 3 ? PTR(g_iob[i]) : 0); }
static void h___p__commode(CPU *c) { RET(PTR(&g_commode)); }
static void h__set_fmode(CPU *c) { RET(0); }

/* Copia o resultado conforme a semântica UCRT de truncamento; devolve o retorno da função.
 * Bits de options: 1 = LEGACY_VSPRINTF_NULL_TERMINATION, 2 = STANDARD_SNPRINTF_BEHAVIOR, 4 = LEGACY_WIDE_SPECIFIERS. */
static int64_t store(uint64_t options, uint64_t buf, uint64_t count, const void *src, size_t len, size_t unit)
{
    if (!buf && !count) return (int64_t)len;
    if (!buf) return -1;                          /* EINVAL */
    if (len < count) { memcpy(S(buf), src, (len + 1) * unit); return (int64_t)len; }
    if (!count) return -1;
    if (options & 2) {                            /* C99 snprintf: trunca com NUL, devolve o tamanho inteiro */
        memcpy(S(buf), src, (count - 1) * unit); memset(S(buf) + (count - 1) * unit, 0, unit);
        return (int64_t)len;
    }
    if (options & 1) { memcpy(S(buf), src, count * unit); return -1; }   /* _vsnprintf: enche, sem NUL */
    memcpy(S(buf), src, (count - 1) * unit); memset(S(buf) + (count - 1) * unit, 0, unit);
    return -1;
}

static void h___stdio_common_vsprintf(CPU *c)
{
    char *s = rt_format_guest(CS(ARG(3)), ARG(5), 0, ARG(0));
    RET((uint64_t)store(ARG(0), ARG(1), ARG(2), s, strlen(s), 1));
    free(s);
}

static void h___stdio_common_vswprintf(CPU *c)
{
    char *f = rt_u16_to_utf8(ARG(3), -1), *s = rt_format_guest(f, ARG(5), 1, ARG(0));
    size_t n = strlen(s);
    uint16_t *w = malloc(2 * (n + 1));
    size_t units = rt_utf8_to_u16(s, PTR(w), n + 1);
    RET((uint64_t)store(ARG(0), ARG(1), ARG(2), w, units, 2));
    free(f); free(s); free(w);
}

static void h___stdio_common_vfprintf(CPU *c)
{
    uint64_t f = ARG(1);
    FILE *out = f == PTR(g_iob[2]) ? stderr : f == PTR(g_iob[1]) ? stdout : NULL;
    if (!out) rt_fatal("stdio", "vfprintf to a FILE* that is not stdout/stderr (0x%llx)", (unsigned long long)f);
    char *s = rt_format_guest(CS(ARG(2)), ARG(4), 0, ARG(0));
    fputs(s, out);
    RET(strlen(s)); free(s);
}

/* ---- math: argumentos e retorno em xmm ---- */
#define F1(name, fn) static void h_##name(CPU *c) { HLE_RET_F(c, fn(HLE_FARG(c, 0))); }
#define F2(name, fn) static void h_##name(CPU *c) { HLE_RET_F(c, fn(HLE_FARG(c, 0), HLE_FARG(c, 1))); }
#define D1(name, fn) static void h_##name(CPU *c) { HLE_RET_D(c, fn(HLE_DARG(c, 0))); }
#define D2(name, fn) static void h_##name(CPU *c) { HLE_RET_D(c, fn(HLE_DARG(c, 0), HLE_DARG(c, 1))); }
F2(powf, powf) F1(tanf, tanf) F1(sqrtf, sqrtf) F1(cosf, cosf) F1(sinf, sinf) F1(acosf, acosf) F2(atan2f, atan2f)
D1(sin, sin) D2(fmod, fmod) D2(atan2, atan2) D2(pow, pow)
static void h___setusermatherr(CPU *c) { (void)c; }
static void h__fdclass(CPU *c)
{
    switch (fpclassify(HLE_FARG(c, 0))) {                     /* valores FP_* do MSVC */
    case FP_INFINITE: RET(1); break; case FP_NAN: RET(2); break; case FP_NORMAL: RET((uint16_t)-1); break;
    case FP_SUBNORMAL: RET((uint16_t)-2); break; default: RET(0);
    }
}

/* ---- heap ---- */
static void h_malloc(CPU *c) { RET(PTR(malloc(ARG(0)))); }
static void h_free(CPU *c) { free(S(ARG(0))); }
static void h_calloc(CPU *c) { RET(PTR(calloc(ARG(0), ARG(1)))); }
static void h_realloc(CPU *c) { RET(PTR(realloc(S(ARG(0)), ARG(1)))); }
static void h__aligned_malloc(CPU *c)
{
    void *p = NULL; uint64_t al = ARG(1) < sizeof(void *) ? sizeof(void *) : ARG(1);
    RET(posix_memalign(&p, al, ARG(0) ? ARG(0) : 1) ? 0 : PTR(p));
}
static void h__aligned_free(CPU *c) { free(S(ARG(0))); }
static void h__set_new_mode(CPU *c) { RET(0); }
static void h__callnewh(CPU *c) { RET(0); }                 /* sem new handler: new lança/falha */

/* ---- convert ---- */
static void h_atoi(CPU *c) { RET((uint32_t)atoi(CS(ARG(0)))); }
static void h_atof(CPU *c) { HLE_RET_D(c, atof(CS(ARG(0)))); }
static void h_mbstowcs(CPU *c)
{
    const char *s = CS(ARG(1)); uint64_t dst = ARG(0), n = ARG(2);
    uint16_t *tmp = malloc(2 * (strlen(s) + 1));
    size_t units = rt_utf8_to_u16(s, PTR(tmp), strlen(s) + 1);
    if (dst) { size_t k = units < n ? units + 1 : n; memcpy(S(dst), tmp, 2 * k); if (units >= n) units = n; }
    free(tmp); RET(units);
}

/* ---- time: clock() em ms (CLOCKS_PER_SEC = 1000 no Windows) ---- */
static struct timespec g_t0;
static void h_clock(CPU *c)
{
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    RET((uint32_t)((t.tv_sec - g_t0.tv_sec) * 1000 + (t.tv_nsec - g_t0.tv_nsec) / 1000000));
}

/* ---- utility: o comparador é código do guest ---- */
static int gcmp(CPU *c, uint64_t fn, uint64_t a, uint64_t b)
{
    uint64_t args[2] = { a, b };
    return (int32_t)(uint32_t)rt_call_guest(c, fn, 2, args);
}
static void swap(uint8_t *a, uint8_t *b, size_t n) { while (n--) { uint8_t t = *a; *a++ = *b; *b++ = t; } }
static void h_qsort(CPU *c)
{
    uint8_t *base = (uint8_t *)S(ARG(0)); uint64_t n = ARG(1), sz = ARG(2), fn = ARG(3);
    for (uint64_t gap = n / 2; gap; gap /= 2)              /* shell sort: sem recursão nem alocação */
        for (uint64_t i = gap; i < n; i++)
            for (uint64_t j = i; j >= gap && gcmp(c, fn, PTR(base + (j - gap) * sz), PTR(base + j * sz)) > 0; j -= gap)
                swap(base + (j - gap) * sz, base + j * sz, sz);
}
static void h_bsearch(CPU *c)
{
    uint64_t key = ARG(0), base = ARG(1), n = ARG(2), sz = ARG(3), fn = ARG(4), lo = 0, hi = n;
    while (lo < hi) {
        uint64_t mid = lo + (hi - lo) / 2; int r = gcmp(c, fn, key, base + mid * sz);
        if (!r) { RET(base + mid * sz); return; }
        if (r < 0) hi = mid; else lo = mid + 1;
    }
    RET(0);
}

static void h__configthreadlocale(CPU *c) { RET(2); }      /* _DISABLE_PER_THREAD_LOCALE */

void rt_register_ucrt_runtime(void);
void rt_register_ucrt(void)
{
    clock_gettime(CLOCK_MONOTONIC, &g_t0);
    const char *st = "api-ms-win-crt-string-l1-1-0.dll";
    REG(st, strlen); REG(st, strnlen); REG(st, strcmp); REG(st, strncmp); REG(st, _stricmp);
    REG(st, strcpy); REG(st, strncpy); REG(st, _strdup); REG(st, _strupr);
    const char *io = "api-ms-win-crt-stdio-l1-1-0.dll";
    REG(io, __acrt_iob_func); REG(io, __p__commode); REG(io, _set_fmode);
    REG(io, __stdio_common_vsprintf); REG(io, __stdio_common_vswprintf); REG(io, __stdio_common_vfprintf);
    const char *m = "api-ms-win-crt-math-l1-1-0.dll";
    REG(m, powf); REG(m, tanf); REG(m, sqrtf); REG(m, cosf); REG(m, sinf); REG(m, acosf); REG(m, atan2f);
    REG(m, sin); REG(m, fmod); REG(m, atan2); REG(m, pow); REG(m, __setusermatherr); REG(m, _fdclass);
    const char *hp = "api-ms-win-crt-heap-l1-1-0.dll";
    REG(hp, malloc); REG(hp, free); REG(hp, calloc); REG(hp, realloc); REG(hp, _aligned_malloc);
    REG(hp, _aligned_free); REG(hp, _set_new_mode); REG(hp, _callnewh);
    const char *cv = "api-ms-win-crt-convert-l1-1-0.dll";
    REG(cv, atoi); REG(cv, atof); REG(cv, mbstowcs);
    REG("api-ms-win-crt-time-l1-1-0.dll", clock);
    REG("api-ms-win-crt-utility-l1-1-0.dll", qsort); REG("api-ms-win-crt-utility-l1-1-0.dll", bsearch);
    REG("api-ms-win-crt-locale-l1-1-0.dll", _configthreadlocale);
    rt_register_ucrt_runtime();
}
