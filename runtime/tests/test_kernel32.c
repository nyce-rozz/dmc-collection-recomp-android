#define _GNU_SOURCE
#include "hle_all.h"
#include "t.h"
#include <stdlib.h>
#include <pthread.h>

static const char *names[] = {
    "CreateFileA", "ReadFile", "SetFilePointer", "GetFileSize", "CloseHandle",
    "InitializeCriticalSection", "EnterCriticalSection", "LeaveCriticalSection",
    "CreateThread", "WaitForSingleObject", "CreateEventW", "SetEvent", "ResetEvent",
    "QueryPerformanceCounter", "QueryPerformanceFrequency", "SetLastError", "GetLastError",
    "MultiByteToWideChar", "WideCharToMultiByte", "GetCurrentThreadId",
};
#define N (sizeof names / sizeof *names)
static hle_import_t imps[N];

static uint32_t idx(const char *n) { for (uint32_t i = 0; i < N; i++) if (!strcmp(names[i], n)) return i; abort(); }
static uint64_t k32c(CPU *c, const char *n, int nargs, const uint64_t *a) { return rt_call_guest(c, HLE_SENTINEL(idx(n)), nargs, a); }
#define K(name, ...) ({ uint64_t _a[] = { 0, ##__VA_ARGS__ }; k32c(c, name, (int)(sizeof _a / 8) - 1, _a + 1); })
#define P(x) ((uint64_t)(uintptr_t)(x))

static CPU *cpu(void) { return &(rt_self() ? rt_self() : rt_thread_init_current(1 << 20))->cpu; }
static char game[256];

static void file_open_read_seek_size(void)
{
    CPU *c = cpu(); char p[300];
    snprintf(p, sizeof p, "%s/Data.BIN", game);
    FILE *f = fopen(p, "wb"); fwrite("0123456789", 1, 10, f); fclose(f);
    uint64_t h = K("CreateFileA", P("C:\\DMC3\\data.bin"), 0x80000000u, 1, 0, 3, 0x80, 0);
    CHECK(h != INVALID_HANDLE_VALUE);
    uint32_t hi = 7;
    CHECK(K("GetFileSize", h, P(&hi)) == 10 && hi == 0);
    CHECK(K("SetFilePointer", h, 4, 0, 0) == 4);
    char buf[8] = {0}; uint32_t got = 0;
    CHECK(K("ReadFile", h, P(buf), 3, P(&got), 0) == 1 && got == 3 && !memcmp(buf, "456", 3));
    CHECK(K("SetFilePointer", h, (uint64_t)(uint32_t)-2, 0, 2) == 8);   /* FILE_END - 2 */
    CHECK(K("ReadFile", h, P(buf), 8, P(&got), 0) == 1 && got == 2);
    CHECK(K("CloseHandle", h) == 1);
    CHECK(K("CloseHandle", h) == 0);
}

static void file_missing_sets_error_2(void)
{
    CPU *c = cpu();
    CHECK(K("CreateFileA", P("C:\\DMC3\\nope.bin"), 0x80000000u, 1, 0, 3, 0x80, 0) == INVALID_HANDLE_VALUE);
    CHECK(K("GetLastError") == 2);
}

static uint8_t cs[40];
static long counter;
static uint64_t tebs[4];
static void L_worker(CPU *c)
{
    uint64_t id = c->rcx;
    tebs[id] = rt_gs_read(0x30, 8);
    for (int i = 0; i < 10000; i++) {
        K("EnterCriticalSection", P(cs));
        long v = counter; if (!(i % 1000)) sched_yield(); counter = v + 1;
        K("LeaveCriticalSection", P(cs));
    }
    c->rax = 100 + id; c->rsp += 8;
}
static uint32_t le_other;
static void L_lasterr(CPU *c) { K("SetLastError", 7); le_other = (uint32_t)K("GetLastError"); c->rax = 0; c->rsp += 8; }
const recomp_entry_t recomp_dispatch_table[] = { { 0x140001000ull, L_worker }, { 0x140001100ull, L_lasterr } };
const uint32_t recomp_dispatch_count = 2;

static void threads_have_own_teb_and_cs_excludes(void)
{
    CPU *c = cpu();
    K("InitializeCriticalSection", P(cs));
    uint64_t h[4]; uint32_t tid[4];
    for (int i = 0; i < 4; i++) {
        h[i] = K("CreateThread", 0, 0, 0x140001000ull, (uint64_t)i, 0, P(&tid[i]));
        CHECK(h[i] && h[i] != INVALID_HANDLE_VALUE && tid[i]);
    }
    for (int i = 0; i < 4; i++) CHECK(K("WaitForSingleObject", h[i], 0xFFFFFFFFu) == 0);
    CHECK(counter == 40000);
    for (int i = 0; i < 4; i++) for (int j = i + 1; j < 4; j++) CHECK(tebs[i] && tebs[i] != tebs[j]);
    CHECK(tebs[0] != rt_gs_read(0x30, 8));
    CHECK(tid[0] != tid[1] && tid[0] != K("GetCurrentThreadId"));
    for (int i = 0; i < 4; i++) K("CloseHandle", h[i]);
}

static void event_wait_timeout_and_signal(void)
{
    CPU *c = cpu();
    uint64_t e = K("CreateEventW", 0, 0, 0, 0);            /* auto-reset, não sinalizado */
    CHECK(K("WaitForSingleObject", e, 20) == 0x102);
    K("SetEvent", e);
    CHECK(K("WaitForSingleObject", e, 0) == 0);
    CHECK(K("WaitForSingleObject", e, 0) == 0x102);          /* auto-reset consumiu */
    uint64_t m = K("CreateEventW", 0, 1, 1, 0);            /* manual, sinalizado */
    CHECK(K("WaitForSingleObject", m, 0) == 0 && K("WaitForSingleObject", m, 0) == 0);
    K("ResetEvent", m);
    CHECK(K("WaitForSingleObject", m, 0) == 0x102);
    K("CloseHandle", e); K("CloseHandle", m);
}

static void qpc_monotonic_10mhz(void)
{
    CPU *c = cpu(); int64_t f = 0, a = 0, b = 0;
    CHECK(K("QueryPerformanceFrequency", P(&f)) == 1 && f == 10000000);
    K("QueryPerformanceCounter", P(&a)); usleep(20000); K("QueryPerformanceCounter", P(&b));
    CHECK(b - a >= 150000 && b - a < 2000000);
}

static void last_error_per_thread(void)
{
    CPU *c = cpu();
    K("SetLastError", 5);
    uint64_t h = K("CreateThread", 0, 0, 0x140001100ull, 0, 0, 0);
    CHECK(K("WaitForSingleObject", h, 5000) == 0);
    CHECK(le_other == 7);
    CHECK(K("GetLastError") == 5);
    K("CloseHandle", h);
}

static void widechar_roundtrip(void)
{
    CPU *c = cpu(); uint16_t w[16]; char m[16];
    int n = (int)K("MultiByteToWideChar", 65001, 0, P("ação"), (uint64_t)-1, 0, 0);
    CHECK(n == 5);                                                       /* 4 + NUL */
    CHECK(K("MultiByteToWideChar", 65001, 0, P("ação"), (uint64_t)-1, P(w), 16) == 5 && w[1] == 0xE7 && w[4] == 0);
    CHECK(K("WideCharToMultiByte", 65001, 0, P(w), (uint64_t)-1, 0, 0, 0, 0) == 7);
    CHECK(K("WideCharToMultiByte", 65001, 0, P(w), (uint64_t)-1, P(m), 16, 0, 0) == 7 && !strcmp(m, "ação"));
    CHECK(K("WideCharToMultiByte", 0, 0, P(w), 2, P(m), 16, 0, 0) == 3);  /* "aç" sem NUL */
    /* tamanho explícito que inclui o NUL: conta e escreve o NUL */
    memset(m, 'x', 8);
    CHECK(K("WideCharToMultiByte", 65001, 0, P(u"ab"), 3, P(m), 16, 0, 0) == 3 && m[2] == 0);
    w[2] = 0x7777;
    CHECK(K("MultiByteToWideChar", 65001, 0, P("ab"), 3, P(w), 16) == 3 && w[2] == 0);
}

int main(void)
{
    strcpy(game, "/tmp/rt_k32_XXXXXX"); mkdtemp(game); setenv("DMC3_GAME_DIR", game, 1);
    for (uint32_t i = 0; i < N; i++) imps[i] = (hle_import_t){ 0x14036A000ull + 8 * i, "KERNEL32.dll", names[i] };
    rt_register_kernel32();
    CHECK(rt_hle_resolve(imps, N) == 0);
    RUN(file_open_read_seek_size);
    RUN(file_missing_sets_error_2);
    RUN(threads_have_own_teb_and_cs_excludes);
    RUN(event_wait_timeout_and_signal);
    RUN(qpc_monotonic_10mhz);
    RUN(last_error_per_thread);
    RUN(widechar_roundtrip);
    DONE();
}
