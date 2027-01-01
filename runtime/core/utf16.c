/* UTF-16LE (guest) <-> UTF-8 (host), com pares substitutos. GPL-3.0 */
#include "rt.h"
#include <stdlib.h>

static uint16_t at(uint64_t p, size_t i) { uint16_t v; memcpy(&v, (const void *)(uintptr_t)(p + 2 * i), 2); return v; }

size_t rt_u16len(uint64_t p) { size_t n = 0; while (at(p, n)) n++; return n; }

char *rt_u16_to_utf8(uint64_t p, int64_t len)
{
    if (!p) return NULL;
    size_t n = len < 0 ? rt_u16len(p) : (size_t)len, o = 0;
    char *s = malloc(3 * n + 1);
    for (size_t i = 0; i < n; i++) {
        uint32_t cp = at(p, i);
        if (cp >= 0xD800 && cp < 0xDC00 && i + 1 < n && at(p, i + 1) >= 0xDC00 && at(p, i + 1) < 0xE000)
            cp = 0x10000 + ((cp - 0xD800) << 10) + (at(p, ++i) - 0xDC00);
        else if (cp >= 0xD800 && cp < 0xE000) cp = 0xFFFD;
        if (cp < 0x80) s[o++] = (char)cp;
        else if (cp < 0x800) { s[o++] = (char)(0xC0 | cp >> 6); s[o++] = (char)(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) { s[o++] = (char)(0xE0 | cp >> 12); s[o++] = (char)(0x80 | ((cp >> 6) & 0x3F)); s[o++] = (char)(0x80 | (cp & 0x3F)); }
        else { s[o++] = (char)(0xF0 | cp >> 18); s[o++] = (char)(0x80 | ((cp >> 12) & 0x3F)); s[o++] = (char)(0x80 | ((cp >> 6) & 0x3F)); s[o++] = (char)(0x80 | (cp & 0x3F)); }
    }
    s[o] = 0;
    return s;
}

size_t rt_utf8_to_u16(const char *s, uint64_t dst, size_t cap)
{
    const unsigned char *u = (const unsigned char *)s;
    size_t o = 0;
    if (!cap) return 0;
    while (*u) {
        uint32_t cp; int extra;
        if (*u < 0x80) { cp = *u; extra = 0; }
        else if ((*u & 0xE0) == 0xC0) { cp = *u & 0x1F; extra = 1; }
        else if ((*u & 0xF0) == 0xE0) { cp = *u & 0x0F; extra = 2; }
        else if ((*u & 0xF8) == 0xF0) { cp = *u & 0x07; extra = 3; }
        else { cp = 0xFFFD; extra = 0; }
        u++;
        for (int k = 0; k < extra; k++) {
            if ((*u & 0xC0) != 0x80) { cp = 0xFFFD; break; }
            cp = (cp << 6) | (*u++ & 0x3F);
        }
        uint16_t w[2]; int nw = 1;
        if (cp >= 0x10000) { cp -= 0x10000; w[0] = (uint16_t)(0xD800 + (cp >> 10)); w[1] = (uint16_t)(0xDC00 + (cp & 0x3FF)); nw = 2; }
        else w[0] = (uint16_t)cp;
        if (o + (size_t)nw + 1 > cap) break;
        memcpy((void *)(uintptr_t)(dst + 2 * o), w, 2 * (size_t)nw); o += (size_t)nw;
    }
    uint16_t z = 0; memcpy((void *)(uintptr_t)(dst + 2 * o), &z, 2);
    return o;
}
