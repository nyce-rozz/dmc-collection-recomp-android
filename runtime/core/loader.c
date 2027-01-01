/* Mapeia o PE no endereço preferido (ou reloca), preenche a IAT com sentinelas HLE. GPL-3.0
 * O código nunca é executado (é C traduzido), então tudo fica RW, sem PROT_EXEC. */
#define _GNU_SOURCE
#include "rt.h"
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#ifndef MAP_FIXED_NOREPLACE
#define MAP_FIXED_NOREPLACE 0x100000
#endif

int64_t g_image_delta;

static int bad(const char *path, const char *why)
{
    fprintf(stderr, "loader: %s: %s\n", path, why);
    return -1;
}

static uint32_t u32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint16_t u16(const uint8_t *p) { uint16_t v; memcpy(&v, p, 2); return v; }
static uint64_t u64(const uint8_t *p) { uint64_t v; memcpy(&v, p, 8); return v; }

/* Cabeçalho opcional PE32+: offsets relativos ao início dele. */
#define OPT_ENTRY      16
#define OPT_IMAGEBASE  24
#define OPT_SIZEIMAGE  56
#define OPT_SIZEHDRS   60
#define OPT_NDIRS      108
#define OPT_DIRS       112
enum { DIR_IMPORT = 1, DIR_RELOC = 5, DIR_TLS = 9 };

static uint8_t *image_opt(uint64_t base)
{
    uint8_t *m = (uint8_t *)(uintptr_t)base;
    return m + u32(m + 0x3C) + 24;
}

static int dir(uint64_t base, int i, uint32_t *rva, uint32_t *size)
{
    uint8_t *opt = image_opt(base);
    if ((uint32_t)i >= u32(opt + OPT_NDIRS)) return 0;
    *rva = u32(opt + OPT_DIRS + 8 * i); *size = u32(opt + OPT_DIRS + 8 * i + 4);
    return *rva != 0;
}

int rt_load_image(const char *path, uint64_t preferred_base, RtImage *out)
{
    memset(out, 0, sizeof *out);
    FILE *f = fopen(path, "rb");
    if (!f) return bad(path, "cannot open");
    fseek(f, 0, SEEK_END); long fsz = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *file = malloc((size_t)fsz);
    if (!file || fread(file, 1, (size_t)fsz, f) != (size_t)fsz) { fclose(f); free(file); return bad(path, "read failed"); }
    fclose(f);
    if (fsz < 0x200 || file[0] != 'M' || file[1] != 'Z') { free(file); return bad(path, "not MZ"); }
    uint32_t pe = u32(file + 0x3C);
    if (pe + 24 + 240 > (uint32_t)fsz || memcmp(file + pe, "PE\0\0", 4)) { free(file); return bad(path, "not PE"); }
    uint16_t nsec = u16(file + pe + 6), optsz = u16(file + pe + 20);
    const uint8_t *opt = file + pe + 24;
    if (u16(opt) != 0x20B) { free(file); return bad(path, "not PE32+"); }
    uint64_t pref = u64(opt + OPT_IMAGEBASE);
    uint32_t size = u32(opt + OPT_SIZEIMAGE), hdrs = u32(opt + OPT_SIZEHDRS), entry = u32(opt + OPT_ENTRY);
    if (!preferred_base) preferred_base = pref;

    void *m = mmap((void *)(uintptr_t)preferred_base, size, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (m != MAP_FAILED && (uint64_t)(uintptr_t)m != preferred_base) { munmap(m, size); m = MAP_FAILED; }
    if (m == MAP_FAILED)
        m = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (m == MAP_FAILED) { free(file); return bad(path, "mmap failed"); }
    uint8_t *img = m;
    memcpy(img, file, hdrs < (uint32_t)fsz ? hdrs : (size_t)fsz);
    const uint8_t *sec = opt + optsz;
    for (int i = 0; i < nsec; i++, sec += 40) {
        uint32_t vsz = u32(sec + 8), rva = u32(sec + 12), raw = u32(sec + 16), ptr = u32(sec + 20);
        uint32_t n = raw < vsz || !vsz ? raw : vsz;
        if ((uint64_t)rva + (vsz > raw ? vsz : raw) > size || (uint64_t)ptr + n > (uint64_t)fsz) {
            munmap(m, size); free(file); return bad(path, "section out of bounds");
        }
        memcpy(img + rva, file + ptr, n);             /* o resto (BSS) já é zero */
    }
    free(file);

    out->base = (uint64_t)(uintptr_t)img;
    out->size = size;
    out->delta = (int64_t)(out->base - pref);
    out->entry = out->base + entry;

    uint32_t rrva, rsz;
    if (out->delta && dir(out->base, DIR_RELOC, &rrva, &rsz)) {
        uint8_t *p = img + rrva, *end = p + rsz;
        while (p + 8 <= end) {
            uint32_t page = u32(p), bsz = u32(p + 4);
            if (bsz < 8) break;
            for (uint32_t k = 8; k + 2 <= bsz; k += 2) {
                uint16_t e = u16(p + k);
                int type = e >> 12; uint32_t off = page + (e & 0xFFF);
                if (type == 0) continue;
                if (type != 10 || off + 8 > size) { munmap(m, size); return bad(path, "unsupported relocation"); }
                uint64_t v = u64(img + off) + (uint64_t)out->delta;
                memcpy(img + off, &v, 8);
            }
            p += bsz;
        }
    } else if (out->delta) { munmap(m, size); return bad(path, "base taken and no relocations"); }

    uint32_t trva, tsz;
    if (dir(out->base, DIR_TLS, &trva, &tsz)) {
        const uint8_t *t = img + trva;
        out->tls_raw_start = u64(t); out->tls_raw_end = u64(t + 8);
        out->tls_index_va = u64(t + 16);
        out->tls_zero_fill = u32(t + 32);
        uint64_t cbs = u64(t + 24);
        for (; cbs; cbs += 8) {
            uint64_t cb = *(uint64_t *)(uintptr_t)cbs;
            if (!cb) break;
            if (out->n_tls_callbacks == 16) rt_fatal("loader", "%s: more than 16 TLS callbacks", path);
            out->tls_callbacks[out->n_tls_callbacks++] = cb;
        }
    }
    g_image_delta = out->delta;
    *(uint64_t *)(rt_peb() + PEB_IMAGE_BASE) = out->base;
    return 0;
}

void rt_unload_image(RtImage *img)
{
    if (img->base) munmap((void *)(uintptr_t)img->base, img->size);
    memset(img, 0, sizeof *img);
}

int rt_bind_imports(const RtImage *img, const hle_import_t *imports, uint32_t count)
{
    uint32_t irva, isz;
    if (!dir(img->base, DIR_IMPORT, &irva, &isz)) return 0;
    uint8_t *m = (uint8_t *)(uintptr_t)img->base;
    for (const uint8_t *d = m + irva; u32(d + 12); d += 20) {
        uint32_t iat = u32(d + 16);
        for (uint64_t slot = img->base + iat; *(uint64_t *)(uintptr_t)slot; slot += 8) {
            uint32_t i = 0;
            while (i < count && imports[i].slot + (uint64_t)img->delta != slot) i++;
            if (i == count) {
                fprintf(stderr, "loader: IAT slot 0x%llx (%s) not in the import table\n",
                        (unsigned long long)(slot - (uint64_t)img->delta), (const char *)(m + u32(d + 12)));
                return -1;
            }
            *(uint64_t *)(uintptr_t)slot = HLE_SENTINEL(i);
        }
    }
    return 0;
}
