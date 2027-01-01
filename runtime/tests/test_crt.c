#define _GNU_SOURCE
#include "hle_all.h"
#include "t.h"
#include <stdlib.h>

static uint32_t idx(const char *dll, const char *n)
{
    for (uint32_t i = 0; i < HLE_COUNT; i++)
        if (!strcasecmp(recomp_imports[i].dll, dll) && !strcmp(recomp_imports[i].name, n)) return i;
    fprintf(stderr, "no import %s!%s\n", dll, n); abort();
}
static uint64_t callv(CPU *c, const char *dll, const char *n, int nargs, const uint64_t *a)
{
    return rt_call_guest(c, HLE_SENTINEL(idx(dll, n)), nargs, a);
}
#define CALL(dll, name, ...) ({ uint64_t _a[] = { 0, ##__VA_ARGS__ }; callv(c, dll, name, (int)(sizeof _a / 8) - 1, _a + 1); })
#define P(x) ((uint64_t)(uintptr_t)(x))
#define RT "api-ms-win-crt-runtime-l1-1-0.dll"

static CPU *cpu(void) { return &(rt_self() ? rt_self() : rt_thread_init_current(1 << 20))->cpu; }

static char order[16]; static int norder;
static void L_a(CPU *c) { order[norder++] = 'a'; c->rax = 0; c->rsp += 8; }
static void L_b(CPU *c) { order[norder++] = 'b'; c->rax = 0; c->rsp += 8; }
static void L_fail(CPU *c) { order[norder++] = 'f'; c->rax = 9; c->rsp += 8; }
static void L_cmp(CPU *c) { int32_t x = (int32_t)rd32(c->rcx), y = (int32_t)rd32(c->rdx); c->rax = (uint32_t)(x < y ? -1 : x > y); c->rsp += 8; }
const recomp_entry_t recomp_dispatch_table[] = {
    { 0x140001000ull, L_a }, { 0x140001010ull, L_b }, { 0x140001020ull, L_fail }, { 0x140001030ull, L_cmp } };
const uint32_t recomp_dispatch_count = 4;

static void initterm_calls_in_order_skips_null(void)
{
    CPU *c = cpu(); uint64_t tab[] = { 0x140001010ull, 0, 0x140001000ull, 0x140001010ull };
    norder = 0;
    CALL(RT, "_initterm", P(tab), P(tab + 4));
    CHECK(norder == 3 && !memcmp(order, "bab", 3));
}

static void initterm_e_stops_on_error(void)
{
    CPU *c = cpu(); uint64_t tab[] = { 0x140001000ull, 0x140001020ull, 0x140001010ull };
    norder = 0;
    CHECK(CALL(RT, "_initterm_e", P(tab), P(tab + 3)) == 9);
    CHECK(norder == 2 && !memcmp(order, "af", 2));
}

static void argv_is_game_exe(void)
{
    CPU *c = cpu();
    CHECK(CALL(RT, "_configure_narrow_argv", 2) == 0);
    int32_t *argc = (int32_t *)(uintptr_t)CALL(RT, "__p___argc");
    char ***argv = (char ***)(uintptr_t)CALL(RT, "__p___argv");
    CHECK(*argc == 1 && !strcmp((*argv)[0], "C:\\DMC3\\dmc3.exe") && (*argv)[1] == NULL);
    CHECK(!strcmp((const char *)(uintptr_t)CALL(RT, "_get_narrow_winmain_command_line"), ""));
}

static void bstr_layout(void)
{
    CPU *c = cpu(); uint16_t w[] = { 'a', 'b', 'c', 0 };
    uint64_t b = CALL("OLEAUT32.dll", "#2", P(w));
    CHECK(b && rd32(b - 4) == 6 && !memcmp((void *)(uintptr_t)b, w, 8));
    CALL("OLEAUT32.dll", "#6", b);
}

static void fmod_create_returns_unique_handles(void)
{
    CPU *c = cpu(); uint64_t studio = 0, sys = 0, s1 = 0, s2 = 0, ud = 1;
    CHECK(CALL("fmodstudio64.dll", "FMOD_Studio_System_Create", P(&studio), 0x11000) == 0 && studio);
    CHECK(CALL("fmodstudio64.dll", "FMOD_Studio_System_GetLowLevelSystem", studio, P(&sys)) == 0 && sys);
    CHECK(CALL("fmod64.dll", "FMOD_System_CreateSound", sys, P("x.wav"), 0, 0, P(&s1)) == 0);
    CHECK(CALL("fmod64.dll", "FMOD_System_CreateStream", sys, P("y.ogg"), 0, 0, P(&s2)) == 0);
    CHECK(s1 && s2 && s1 != s2 && s1 != sys);
    CHECK(CALL("fmod64.dll", "FMOD_Sound_SetUserData", s1, 0x1234) == 0);
    CHECK(CALL("fmod64.dll", "FMOD_Sound_GetUserData", s1, P(&ud)) == 0 && ud == 0x1234);
    uint32_t st = 9;
    CHECK(CALL("fmod64.dll", "FMOD_Sound_GetOpenState", s1, P(&st), 0, 0, 0) == 0 && st == 0);
}

static void steam_interfaces_are_fake_objects(void)
{
    CPU *c = cpu();
    uint64_t o = CALL("steam_api64.dll", "SteamInternal_FindOrCreateUserInterface", 1, P("SteamController008"));
    CHECK(o && rd64(o) && rd64(rd64(o)));                        /* objeto -> vtable -> vfunc 0 */
    uint64_t self = o; c->rax = 9;
    rt_call_guest(c, rd64(rd64(o) + 8 * 3), 1, &self);
    CHECK(c->rax == 0);
}

static void steam_user_is_logged_on(void)
{
    CPU *c = cpu();
    uint64_t u = CALL("steam_api64.dll", "SteamInternal_FindOrCreateUserInterface", 1, P("SteamUser023"));
    uint64_t self = u;
    CHECK(rt_call_guest(c, rd64(rd64(u) + 8 * 1), 1, &self) == 1);   /* BLoggedOn */
    uint64_t sc = CALL("steam_api64.dll", "SteamInternal_FindOrCreateUserInterface", 1, P("SteamController008"));
    self = sc;
    CHECK(rt_call_guest(c, rd64(rd64(sc)), 1, &self) == 1);          /* ISteamController::Init */
    uint64_t ap = CALL("steam_api64.dll", "SteamInternal_FindOrCreateUserInterface", 1, P("STEAMAPPS_INTERFACE_VERSION009"));
    self = ap;
    uint64_t lang = rt_call_guest(c, rd64(rd64(ap) + 8 * 4), 1, &self);  /* GetCurrentGameLanguage */
    CHECK(lang && !strcmp((const char *)(uintptr_t)lang, "english"));
    uint64_t langs = rt_call_guest(c, rd64(rd64(ap) + 8 * 5), 1, &self);
    CHECK(langs && strstr((const char *)(uintptr_t)langs, "english"));
    CHECK(rt_call_guest(c, rd64(rd64(ap)), 1, &self) == 1);           /* BIsSubscribed */
    uint64_t ut = CALL("steam_api64.dll", "SteamInternal_FindOrCreateUserInterface", 1, P("SteamUtils010"));
    self = ut;
    uint64_t cc = rt_call_guest(c, rd64(rd64(ut) + 8 * 4), 1, &self);    /* GetIPCountry */
    CHECK(cc && strlen((const char *)(uintptr_t)cc) == 2);
    CHECK(rt_call_guest(c, rd64(rd64(ut) + 8 * 8), 1, &self) == 631510); /* GetAppID */
    uint64_t ui = rt_call_guest(c, rd64(rd64(ut) + 8 * 22), 1, &self);   /* GetSteamUILanguage */
    CHECK(ui && !strcmp((const char *)(uintptr_t)ui, "english"));
}

static void mf_source_reader_unsupported(void)
{
    CPU *c = cpu(); uint64_t r = 0xdead;
    CHECK(CALL("MFPlat.DLL", "MFStartup", 0x20070, 0) == 0);
    CHECK((uint32_t)CALL("MFReadWrite.dll", "MFCreateSourceReaderFromURL", P(u"movie.wmv"), 0, P(&r)) == 0xC00D36C4u);
    CHECK(r == 0);
}

static void shgetfolderpath_save(void)
{
    CPU *c = cpu(); uint16_t out[260];
    CHECK(CALL("SHELL32.dll", "SHGetFolderPathW", 0, 0x1C, 0, 0, P(out)) == 0);
    char *s = rt_u16_to_utf8(P(out), -1);
    CHECK(s && !strcmp(s, "C:\\DMC3\\save"));
    free(s);
}

static void vsprintf_formats_guest_va_list(void)
{
    CPU *c = cpu(); char out[128]; double d = 2.5; uint64_t dv; memcpy(&dv, &d, 8);
    uint64_t va[] = { (uint64_t)(uint32_t)-7, P("dante"), 0x1234567890ull, dv, 'Z', 0x140001000ull };
    int64_t n = (int64_t)CALL("api-ms-win-crt-stdio-l1-1-0.dll", "__stdio_common_vsprintf", 0, P(out), 128,
                              P("%d|%-6s|%I64x|%.2f|%c|%p|%%"), 0, P(va));
    CHECK(!strcmp(out, "-7|dante |1234567890|2.50|Z|0000000140001000|%"));
    CHECK(n == (int64_t)strlen(out));
    /* truncamento: STANDARD_SNPRINTF (bit 1 = 2) devolve o tamanho inteiro; LEGACY_VSPRINTF_NULL_TERMINATION
       (bit 0 = 1) enche o buffer sem NUL e devolve -1; sem nenhum, -1 com NUL */
    CHECK(CALL("api-ms-win-crt-stdio-l1-1-0.dll", "__stdio_common_vsprintf", 2, P(out), 4, P("%s"), 0, P(va + 1)) == 5 && !strcmp(out, "dan"));
    memset(out, 'x', 8); out[8] = 0;
    CHECK((int32_t)CALL("api-ms-win-crt-stdio-l1-1-0.dll", "__stdio_common_vsprintf", 1, P(out), 4, P("%s"), 0, P(va + 1)) == -1 && !memcmp(out, "dantx", 5));
    CHECK((int32_t)CALL("api-ms-win-crt-stdio-l1-1-0.dll", "__stdio_common_vsprintf", 0, P(out), 4, P("%s"), 0, P(va + 1)) == -1 && !strcmp(out, "dan"));
    uint16_t w[64]; uint64_t wa[] = { P(u"vergil"), 3 };
    CALL("api-ms-win-crt-stdio-l1-1-0.dll", "__stdio_common_vswprintf", 4, P(w), 64, P(u"%s=%d"), 0, P(wa));
    char *ws = rt_u16_to_utf8(P(w), -1);
    CHECK(ws && !strcmp(ws, "vergil=3"));
    free(ws);
}

static uint64_t badva[2];
static void child_bad_conv(void) { CPU *c = cpu(); char o[32]; CALL("api-ms-win-crt-stdio-l1-1-0.dll", "__stdio_common_vsprintf", 0, P(o), 32, P("%k %d"), 0, P(badva)); }
static void child_z_conv(void) { CPU *c = cpu(); char o[32]; CALL("api-ms-win-crt-stdio-l1-1-0.dll", "__stdio_common_vsprintf", 0, P(o), 32, P("%Z"), 0, P(badva)); }
static void printf_unknown_conversion_is_fatal(void)
{
    char out[512];
    CHECK(t_fork(child_bad_conv, out, sizeof out) == 3 && strstr(out, "FATAL printf"));
    CHECK(t_fork(child_z_conv, out, sizeof out) == 3 && strstr(out, "FATAL printf"));
}

static void upper_half_garbage_ignored(void)
{
    CPU *c = cpu();
    uint32_t a = (uint32_t)CALL("USER32.dll", "ShowCursor", 0x100000000ull);      /* FALSE com lixo em cima */
    uint32_t b = (uint32_t)CALL("USER32.dll", "ShowCursor", 1);
    CHECK((int32_t)b == (int32_t)a + 1);
    CHECK(CALL("api-ms-win-crt-stdio-l1-1-0.dll", "__acrt_iob_func", 0x100000001ull) != 0);
    uint64_t h = CALL("api-ms-win-crt-runtime-l1-1-0.dll", "_beginthreadex", 0, 0xFFFFFFFF00000000ull, 0x140001000ull, 0, 0, 0);
    CHECK(h && CALL("KERNEL32.dll", "WaitForSingleObject", h, 5000) == 0);
}

static void qsort_calls_guest_comparator(void)
{
    CPU *c = cpu(); int32_t v[] = { 5, -1, 9, 0, 3, 3 }, key = 9;
    CALL("api-ms-win-crt-utility-l1-1-0.dll", "qsort", P(v), 6, 4, 0x140001030ull);
    CHECK(v[0] == -1 && v[1] == 0 && v[2] == 3 && v[3] == 3 && v[4] == 5 && v[5] == 9);
    CHECK(CALL("api-ms-win-crt-utility-l1-1-0.dll", "bsearch", P(&key), P(v), 6, 4, 0x140001030ull) == P(&v[5]));
    key = 4;
    CHECK(CALL("api-ms-win-crt-utility-l1-1-0.dll", "bsearch", P(&key), P(v), 6, 4, 0x140001030ull) == 0);
}

static void math_uses_xmm(void)
{
    CPU *c = cpu();
    memset(c->xmm, 0, sizeof c->xmm);
    c->xmm[0].f64[0] = 2.0; c->xmm[1].f64[0] = 10.0;
    CALL("api-ms-win-crt-math-l1-1-0.dll", "pow");
    CHECK(c->xmm[0].f64[0] == 1024.0);
    c->xmm[0].f32[0] = 16.0f;
    CALL("api-ms-win-crt-math-l1-1-0.dll", "sqrtf");
    CHECK(c->xmm[0].f32[0] == 4.0f);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    setenv("DMC3_SAVE_DIR", "/tmp", 1);
    rt_register_all();
    int missing = rt_hle_resolve_all();
    RUN(initterm_calls_in_order_skips_null);
    RUN(initterm_e_stops_on_error);
    RUN(argv_is_game_exe);
    RUN(bstr_layout);
    RUN(fmod_create_returns_unique_handles);
    RUN(steam_interfaces_are_fake_objects);
    RUN(steam_user_is_logged_on);
    RUN(mf_source_reader_unsupported);
    RUN(shgetfolderpath_save);
    RUN(vsprintf_formats_guest_va_list);
    RUN(printf_unknown_conversion_is_fatal);
    RUN(upper_half_garbage_ignored);
    RUN(qsort_calls_guest_comparator);
    RUN(math_uses_xmm);
    printf("unresolved imports: %d\n", missing);
    DONE();
}
