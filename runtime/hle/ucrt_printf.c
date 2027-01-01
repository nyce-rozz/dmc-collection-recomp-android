/* printf do UCRT sobre uma va_list Win64 do guest (slots de 8 bytes). GPL-3.0 */
#define _GNU_SOURCE
#include "hle_all.h"
#include "ucrt_printf.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>

typedef struct { char *s; size_t n, cap; } Buf;
static void put(Buf *b, const char *s, size_t n)
{
    if (b->n + n + 1 > b->cap) { b->cap = (b->n + n + 1) * 2; b->s = realloc(b->s, b->cap); }
    memcpy(b->s + b->n, s, n); b->n += n; b->s[b->n] = 0;
}
static void putf(Buf *b, const char *fmt, ...)
{
    char tmp[512]; va_list ap; va_start(ap, fmt);
    int n = vsnprintf(tmp, sizeof tmp, fmt, ap); va_end(ap);
    if (n < (int)sizeof tmp) { put(b, tmp, (size_t)n); return; }
    char *big = malloc((size_t)n + 1); va_start(ap, fmt); vsnprintf(big, (size_t)n + 1, fmt, ap); va_end(ap);
    put(b, big, (size_t)n); free(big);
}

char *rt_format_guest(const char *fmt, uint64_t va, int wide_fn, uint64_t options)
{
    Buf b = { 0 }; put(&b, "", 0);
    int legacy_wide = wide_fn && (options & 4);        /* _CRT_INTERNAL_PRINTF_LEGACY_WIDE_SPECIFIERS */
    for (const char *p = fmt; *p; ) {
        if (*p != '%') { const char *q = strchr(p, '%'); size_t n = q ? (size_t)(q - p) : strlen(p); put(&b, p, n); p += n; continue; }
        const char *start = p++;
        if (*p == '%') { put(&b, "%", 1); p++; continue; }
        char spec[64]; size_t sn = 0; spec[sn++] = '%';
        while (*p && strchr("-+ #0", *p) && sn < 20) spec[sn++] = *p++;
        int width = -1, prec = -1;
        if (*p == '*') { width = (int32_t)rd32(va); va += 8; p++; }
        else while (*p >= '0' && *p <= '9') { if (sn > 40) rt_fatal("printf", "width too long in \"%s\"", fmt); spec[sn++] = *p++; }
        if (*p == '.') {
            p++;
            if (*p == '*') { prec = (int32_t)rd32(va); va += 8; p++; }
            else { spec[sn++] = '.'; while (*p >= '0' && *p <= '9') { if (sn > 40) rt_fatal("printf", "precision too long in \"%s\"", fmt); spec[sn++] = *p++; } }
        }
        int len = 0;                                   /* 1 h, 2 hh, 3 l (32 bits), 4 64 bits, 5 w/ls */
        if (*p == 'h') { p++; len = 1; if (*p == 'h') { p++; len = 2; } }
        else if (*p == 'l') { p++; len = 3; if (*p == 'l') { p++; len = 4; } }
        else if (*p == 'I') { p++; if (p[0] == '6' && p[1] == '4') { p += 2; len = 4; } else if (p[0] == '3' && p[1] == '2') { p += 2; len = 3; } else len = 4; }
        else if (*p == 'z' || *p == 'j' || *p == 't') { p++; len = 4; }
        else if (*p == 'L') { p++; }
        else if (*p == 'w') { p++; len = 5; }
        char conv = *p ? *p++ : 0;
        char hs[96];
        memcpy(hs, spec, sn);
        size_t hn = sn;
        if (width >= 0) hn += (size_t)snprintf(hs + hn, sizeof hs - hn, "%d", width);
        if (prec >= 0) hn += (size_t)snprintf(hs + hn, sizeof hs - hn, ".%d", prec);
        uint64_t a = rd64(va);
        switch (conv) {
        case 'd': case 'i': {
            int64_t v = len == 4 ? (int64_t)a : len == 1 ? (int16_t)a : len == 2 ? (int8_t)a : (int32_t)a;
            hs[hn] = 'l'; hs[hn + 1] = 'l'; hs[hn + 2] = conv; hs[hn + 3] = 0;
            putf(&b, hs, (long long)v); va += 8; break; }
        case 'u': case 'o': case 'x': case 'X': {
            uint64_t v = len == 4 ? a : len == 1 ? (uint16_t)a : len == 2 ? (uint8_t)a : (uint32_t)a;
            hs[hn] = 'l'; hs[hn + 1] = 'l'; hs[hn + 2] = conv; hs[hn + 3] = 0;
            putf(&b, hs, (unsigned long long)v); va += 8; break; }
        case 'p': putf(&b, "%016llX", (unsigned long long)a); va += 8; break;
        case 'f': case 'F': case 'e': case 'E': case 'g': case 'G': case 'a': case 'A': {
            double d; memcpy(&d, &a, 8);
            hs[hn] = conv; hs[hn + 1] = 0; putf(&b, hs, d); va += 8; break; }
        case 'c': case 'C': case 's': case 'S': {
            /* h = estreito, l/w = largo; sem modificador: minúscula = "nativo" da função, maiúscula = o oposto */
            int native_wide = wide_fn && legacy_wide;
            int w = len == 1 ? 0 : (len == 3 || len == 5) ? 1 : (conv >= 'a' ? native_wide : !native_wide);
            char *s;
            if (conv == 'c' || conv == 'C') {
                uint16_t ch[2] = { (uint16_t)(w ? a : (uint8_t)a), 0 };
                char one[2] = { (char)(uint8_t)a, 0 };
                s = w ? rt_u16_to_utf8((uint64_t)(uintptr_t)ch, -1) : strdup(one);
            } else s = !a ? strdup("(null)") : w ? rt_u16_to_utf8(a, -1) : strdup((const char *)(uintptr_t)a);
            hs[hn] = 's'; hs[hn + 1] = 0; putf(&b, hs, s); free(s); va += 8; break; }
        case 'n': rt_fatal("printf", "%%n in \"%s\"", fmt);
        default: rt_fatal("printf", "unsupported conversion '%.*s' in \"%s\"", (int)(p - start), start, fmt);
        }
    }
    return b.s;
}
