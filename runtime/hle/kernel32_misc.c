/* KERNEL32: tempo, módulo, memória, texto, erros e o resto. GPL-3.0 */
#define _GNU_SOURCE
#include "hle_all.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <sys/mman.h>
#ifndef MAP_FIXED_NOREPLACE
#define MAP_FIXED_NOREPLACE 0x100000
#endif

#define EXE_PATH "C:\\DMC3\\dmc3.exe"
#define FT_UNIX_EPOCH 116444736000000000ull     /* 1970-01-01 em FILETIME (100 ns desde 1601) */

void rt_set_last_error(uint32_t e) { if (rt_self()) rt_gs_write(TEB_LAST_ERROR, e, 4); }
static void h_SetLastError(CPU *c) { rt_set_last_error((uint32_t)ARG(0)); }
static void h_GetLastError(CPU *c) { RET(rt_self() ? rt_gs_read(TEB_LAST_ERROR, 4) : 0); }

static void h_QueryPerformanceFrequency(CPU *c) { wr64(ARG(0), 10000000ull); RET(1); }
static void h_QueryPerformanceCounter(CPU *c)
{
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    wr64(ARG(0), (uint64_t)t.tv_sec * 10000000ull + (uint64_t)t.tv_nsec / 100);
    RET(1);
}

static uint64_t now_ft(void)
{
    struct timespec t; clock_gettime(CLOCK_REALTIME, &t);
    return FT_UNIX_EPOCH + (uint64_t)t.tv_sec * 10000000ull + (uint64_t)t.tv_nsec / 100;
}

/* SYSTEMTIME: 8 WORDs — ano, mês, dia da semana, dia, hora, minuto, segundo, ms */
static void ft_to_st(uint64_t ft, uint64_t st)
{
    time_t s = (time_t)((ft - FT_UNIX_EPOCH) / 10000000ull);
    struct tm tm; gmtime_r(&s, &tm);
    uint16_t w[8] = { (uint16_t)(tm.tm_year + 1900), (uint16_t)(tm.tm_mon + 1), (uint16_t)tm.tm_wday,
                      (uint16_t)tm.tm_mday, (uint16_t)tm.tm_hour, (uint16_t)tm.tm_min, (uint16_t)tm.tm_sec,
                      (uint16_t)((ft / 10000ull) % 1000) };
    memcpy((void *)(uintptr_t)st, w, 16);
}

static void h_GetSystemTimeAsFileTime(CPU *c) { wr64(ARG(0), now_ft()); }
static void h_GetSystemTime(CPU *c) { ft_to_st(now_ft(), ARG(0)); }
static void h_FileTimeToSystemTime(CPU *c)
{
    uint64_t ft = rd64(ARG(0));
    if (ft < FT_UNIX_EPOCH) { memset((void *)(uintptr_t)ARG(1), 0, 16); wr16(ARG(1), 1601); wr16(ARG(1) + 2, 1); wr16(ARG(1) + 6, 1); RET(1); return; }
    ft_to_st(ft, ARG(1)); RET(1);
}
static void h_SystemTimeToFileTime(CPU *c)
{
    uint16_t w[8]; memcpy(w, (void *)(uintptr_t)ARG(0), 16);
    struct tm tm = { .tm_year = w[0] - 1900, .tm_mon = w[1] - 1, .tm_mday = w[3],
                     .tm_hour = w[4], .tm_min = w[5], .tm_sec = w[6] };
    time_t s = timegm(&tm);
    wr64(ARG(1), FT_UNIX_EPOCH + (uint64_t)(int64_t)s * 10000000ull + (uint64_t)w[7] * 10000ull);
    RET(1);
}
static void h_FileTimeToLocalFileTime(CPU *c) { wr64(ARG(1), rd64(ARG(0))); RET(1); }  /* local = UTC */

static uint64_t image_base(void) { return rd64((uint64_t)(uintptr_t)(rt_peb() + PEB_IMAGE_BASE)); }

static void h_GetModuleHandleW(CPU *c)
{
    if (!ARG(0)) { RET(image_base()); return; }
    char *n = rt_u16_to_utf8(ARG(0), -1);
    size_t l = strlen(n);
    int self = l >= 8 && !strcasecmp(n + l - 8, "dmc3.exe");
    free(n);
    if (self) { RET(image_base()); return; }
    rt_set_last_error(126); RET(0);                               /* ERROR_MOD_NOT_FOUND */
}

static uint32_t module_name(uint64_t dst, uint32_t size, int wide)
{
    uint32_t n = (uint32_t)strlen(EXE_PATH);
    if (!size) { rt_set_last_error(122); return 0; }
    uint32_t k = n < size ? n : size - 1;
    if (wide) rt_utf8_to_u16(EXE_PATH, dst, k + 1);
    else { memcpy((void *)(uintptr_t)dst, EXE_PATH, k); wr8(dst + k, 0); }
    if (k < n) { rt_set_last_error(122); return size; }          /* ERROR_INSUFFICIENT_BUFFER */
    rt_set_last_error(0);
    return n;
}
static void h_GetModuleFileNameA(CPU *c) { RET(module_name(ARG(1), (uint32_t)ARG(2), 0)); }
static void h_GetModuleFileNameW(CPU *c) { RET(module_name(ARG(1), (uint32_t)ARG(2), 1)); }

static void h_GetStartupInfoW(CPU *c) { memset((void *)(uintptr_t)ARG(0), 0, 104); wr32(ARG(0), 104); }

static void h_VirtualAlloc(CPU *c)
{
    uint64_t addr = ARG(0), size = ARG(1); uint32_t type = (uint32_t)ARG(2);
    if (addr && !(type & 0x2000)) { RET(addr); return; }          /* só MEM_COMMIT em área já reservada (tudo é RW) */
    void *p = mmap((void *)(uintptr_t)addr, size, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS | (addr ? MAP_FIXED_NOREPLACE : 0), -1, 0);
    if (p == MAP_FAILED || (addr && (uint64_t)(uintptr_t)p != addr)) { rt_set_last_error(8); RET(0); return; }
    RET((uint64_t)(uintptr_t)p);
}

static void h_LocalFree(CPU *c) { RET(0); }   /* LocalAlloc não é importado: nada nosso para liberar */

static int is_utf8_cp(uint32_t cp) { return cp == 0 || cp == 1 || cp == 3 || cp == 65001; }

/* Converte exatamente `len` unidades (NULs internos inclusive), como o Windows. */
static void h_MultiByteToWideChar(CPU *c)
{
    uint32_t cp = (uint32_t)ARG(0); const char *src = (const char *)(uintptr_t)ARG(2);
    int32_t len = (int32_t)(uint32_t)ARG(3); uint64_t dst = ARG(4); int32_t cap = (int32_t)(uint32_t)ARG(5);
    if (!is_utf8_cp(cp)) rt_fatal("k32", "MultiByteToWideChar code page %u", cp);
    size_t n = len < 0 ? strlen(src) + 1 : (size_t)len, units = 0, i = 0;
    uint16_t *w = malloc(2 * (n + 1));
    while (i < n) {                               /* um trecho sem NUL por vez, e cada NUL vira um 0 */
        if (!src[i]) { w[units++] = 0; i++; continue; }
        size_t k = i; while (k < n && src[k]) k++;
        char *piece = strndup(src + i, k - i);
        units += rt_utf8_to_u16(piece, (uint64_t)(uintptr_t)(w + units), k - i + 1);
        free(piece); i = k;
    }
    if (!cap) { free(w); RET(units); return; }
    if ((size_t)cap < units) { free(w); rt_set_last_error(122); RET(0); return; }
    memcpy((void *)(uintptr_t)dst, w, 2 * units);
    free(w); RET(units);
}

static void h_WideCharToMultiByte(CPU *c)
{
    uint32_t cp = (uint32_t)ARG(0); uint64_t src = ARG(2);
    int32_t len = (int32_t)(uint32_t)ARG(3); uint64_t dst = ARG(4); int32_t cap = (int32_t)(uint32_t)ARG(5);
    if (!is_utf8_cp(cp)) rt_fatal("k32", "WideCharToMultiByte code page %u", cp);
    size_t n = len < 0 ? rt_u16len(src) + 1 : (size_t)len, out = 0, i = 0;
    char *s = malloc(3 * n + 1);
    while (i < n) {
        if (!rd16(src + 2 * i)) { s[out++] = 0; i++; continue; }
        size_t k = i; while (k < n && rd16(src + 2 * k)) k++;
        char *piece = rt_u16_to_utf8(src + 2 * i, (int64_t)(k - i));
        size_t pl = strlen(piece); memcpy(s + out, piece, pl); out += pl;
        free(piece); i = k;
    }
    if (ARG(7)) wr32(ARG(7), 0);
    if (!cap) { free(s); RET(out); return; }
    if ((size_t)cap < out) { free(s); rt_set_last_error(122); RET(0); return; }
    memcpy((void *)(uintptr_t)dst, s, out);
    free(s); RET(out);
}

static void h_VerifyVersionInfoW(CPU *c) { RET(1); }
static void h_VerSetConditionMask(CPU *c) { RET(ARG(0)); }
static void h_SetUnhandledExceptionFilter(CPU *c) { RET(0); }

static void h_OutputDebugStringW(CPU *c)
{
    char *s = rt_u16_to_utf8(ARG(0), -1);
    fprintf(stderr, "[guest] %s%s", s ? s : "", s && *s && s[strlen(s) - 1] == '\n' ? "" : "\n");
    free(s);
}

static void h_CreateProcessW(CPU *c)
{
    char *app = rt_u16_to_utf8(ARG(0), -1), *cmd = rt_u16_to_utf8(ARG(1), -1);
    fprintf(stderr, "k32: CreateProcessW refused: app=%s cmd=%s\n", app ? app : "(null)", cmd ? cmd : "(null)");
    free(app); free(cmd);
    rt_set_last_error(2); RET(0);
}

void rt_k32_register_misc(void)
{
    const char *K = "KERNEL32.dll";
    REG(K, SetLastError); REG(K, GetLastError); REG(K, QueryPerformanceFrequency);
    REG(K, QueryPerformanceCounter); REG(K, GetSystemTimeAsFileTime); REG(K, GetSystemTime);
    REG(K, FileTimeToSystemTime); REG(K, SystemTimeToFileTime); REG(K, FileTimeToLocalFileTime);
    REG(K, GetModuleHandleW); REG(K, GetModuleFileNameA); REG(K, GetModuleFileNameW);
    REG(K, GetStartupInfoW); REG(K, VirtualAlloc); REG(K, LocalFree); REG(K, MultiByteToWideChar);
    REG(K, WideCharToMultiByte); REG(K, VerifyVersionInfoW); REG(K, VerSetConditionMask);
    REG(K, SetUnhandledExceptionFilter); REG(K, OutputDebugStringW); REG(K, CreateProcessW);
}

void rt_register_kernel32(void)
{
    rt_k32_register_file(); rt_k32_register_sync(); rt_k32_register_thread(); rt_k32_register_misc();
}
