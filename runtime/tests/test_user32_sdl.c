/* Hand-written tests of USER32 on SDL3: the window is an SDL_Window and SDL events reach the guest WndProc. GPL-3.0 */
#include "hle_all.h"
#include "t.h"
#include <SDL3/SDL.h>

static CPU *cpu(void) { return &(rt_self() ? rt_self() : rt_thread_init_current(1 << 20))->cpu; }
static uint32_t idx(const char *dll, const char *n)
{
    for (uint32_t i = 0; i < HLE_COUNT; i++)
        if (!strcasecmp(recomp_imports[i].dll, dll) && !strcmp(recomp_imports[i].name, n)) return i;
    fprintf(stderr, "no import %s!%s\n", dll, n); abort();
}
#define U(name, ...) ({ uint64_t _a[] = { 0, ##__VA_ARGS__ }; rt_call_guest(cpu(), HLE_SENTINEL(idx("USER32.dll", name)), (int)(sizeof _a / 8) - 1, _a + 1); })
#define P(x) ((uint64_t)(uintptr_t)(x))

static struct { uint32_t msg; uint64_t w, l; } g_log[64];
static int g_n;
static uint64_t g_create_param;
/* WndProc do "guest": um thunk que grava (msg, wParam, lParam) e devolve 1 para WM_NCCREATE, 0 no resto. */
static void wndproc(CPU *c, void *ctx)
{
    (void)ctx;
    if (g_n < 64) { g_log[g_n].msg = (uint32_t)HLE_ARG(c, 1); g_log[g_n].w = HLE_ARG(c, 2); g_log[g_n].l = HLE_ARG(c, 3); g_n++; }
    if ((uint32_t)HLE_ARG(c, 1) == 0x01) g_create_param = rd64(HLE_ARG(c, 3));   /* CREATESTRUCTW.lpCreateParams */
    c->rax = (uint32_t)HLE_ARG(c, 1) == 0x81 ? 1 : 0;
}
static int seen(uint32_t msg) { for (int i = 0; i < g_n; i++) if (g_log[i].msg == msg) return i; return -1; }

static uint64_t make_window(void)
{
    static uint64_t hwnd;
    if (hwnd) return hwnd;
    uint8_t wc[80] = { 0 }; uint64_t wp = rt_thunk_new(wndproc, NULL);
    memcpy(wc, &(uint32_t){ 80 }, 4); memcpy(wc + 8, &wp, 8);      /* WNDCLASSEXW: cbSize, lpfnWndProc @8 */
    static const uint16_t cls[] = { 'D', 'M', 'C', '3', 0 }, title[] = { 'D', 'M', 'C', ' ', '3', 0 };
    memcpy(wc + 64, &(uint64_t){ P(cls) }, 8);                      /* lpszClassName @64 */
    CHECK(U("RegisterClassExW", P(wc)) != 0);
    hwnd = U("CreateWindowExW", 0, P(cls), P(title), 0x10CF0000u, 0x80000000u, 0x80000000u, 640, 480, 0, 0, 0, 0x1234);
    return hwnd;
}

static void user32_sdl_hwnd_is_sdl_window(void)
{
    uint64_t hwnd = make_window();
    CHECK(hwnd && SDL_GetWindowID((SDL_Window *)(uintptr_t)hwnd) != 0);
    int w = 0, h = 0; SDL_GetWindowSize((SDL_Window *)(uintptr_t)hwnd, &w, &h);
    CHECK(w == 640 && h == 480);
    int nc = seen(0x81), cr = seen(0x01);                           /* WM_NCCREATE antes de WM_CREATE */
    CHECK(nc >= 0 && cr > nc && g_create_param == 0x1234);
}

static void user32_sdl_close_and_size_reach_wndproc(void)
{
    uint64_t hwnd = make_window();
    SDL_WindowID id = SDL_GetWindowID((SDL_Window *)(uintptr_t)hwnd);
    g_n = 0;
    SDL_Event e = { 0 };
    e.type = SDL_EVENT_WINDOW_RESIZED; e.window.windowID = id; e.window.data1 = 800; e.window.data2 = 600; SDL_PushEvent(&e);
    e.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED; SDL_PushEvent(&e);
    uint8_t msg[48];
    for (int k = 0; k < 20 && U("PeekMessageW", P(msg), 0, 0, 0, 1); k++) { U("TranslateMessage", P(msg)); U("DispatchMessageW", P(msg)); }
    int sz = seen(0x05), cl = seen(0x10);
    CHECK(sz >= 0 && g_log[sz].l == ((600u << 16) | 800u));
    CHECK(cl > sz);
    CHECK(rd64(P(msg)) == hwnd);                                     /* MSG.hwnd */
}

static void user32_sdl_quit_after_queue(void)
{
    uint8_t msg[48];
    U("PostMessageW", make_window(), 0x400, 7, 9);                  /* WM_USER */
    U("PostQuitMessage", 0);
    CHECK(U("PeekMessageW", P(msg), 0, 0, 0, 1) == 1 && rd32(P(msg) + 8) == 0x400 && rd64(P(msg) + 16) == 7);
    CHECK(U("PeekMessageW", P(msg), 0, 0, 0, 1) == 1 && rd32(P(msg) + 8) == 0x12);   /* WM_QUIT por último */
    CHECK(U("PeekMessageW", P(msg), 0, 0, 0, 1) == 0);
}

static void gfx_selects_sdl3_wsi(void)
{
    const char *v = getenv("DXVK_WSI_DRIVER");
    CHECK(v && !strcmp(v, "SDL3"));
}

static void user32_sdl_hmonitor_matches_dxgi(void)
{
    uint64_t hwnd = make_window();
    CHECK(U("MonitorFromWindow", hwnd, 0) == SDL_GetDisplayForWindow((SDL_Window *)(uintptr_t)hwnd));   /* DXVK usa o SDL_DisplayID cru */
    uint8_t mi[40] = { 40 };
    uint64_t hm = U("MonitorFromWindow", hwnd, 0);
    CHECK(U("GetMonitorInfoW", hm, P(mi)) == 1);
}

static void user32_sdl_restore_after_minimize(void)
{
    uint64_t hwnd = make_window();
    SDL_WindowID id = SDL_GetWindowID((SDL_Window *)(uintptr_t)hwnd);
    g_n = 0;
    SDL_Event e = { 0 }; e.window.windowID = id;
    e.type = SDL_EVENT_WINDOW_MINIMIZED; SDL_PushEvent(&e);
    e.type = SDL_EVENT_WINDOW_RESTORED; SDL_PushEvent(&e);
    uint8_t msg[48];
    for (int k = 0; k < 20 && U("PeekMessageW", P(msg), 0, 0, 0, 1); k++) U("DispatchMessageW", P(msg));
    int a = -1, b = -1;
    for (int i = 0; i < g_n; i++) if (g_log[i].msg == 0x05) { if (a < 0) a = i; else b = i; }
    CHECK(a >= 0 && g_log[a].w == 1);                              /* SIZE_MINIMIZED */
    CHECK(b > a && g_log[b].w == 0 && g_log[b].l != 0);            /* SIZE_RESTORED com o tamanho */
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    setenv("SDL_VIDEO_DRIVER", "offscreen", 0);
    rt_register_all();
    rt_hle_resolve_all();
    RUN(gfx_selects_sdl3_wsi);
    RUN(user32_sdl_hwnd_is_sdl_window);
    RUN(user32_sdl_close_and_size_reach_wndproc);
    RUN(user32_sdl_quit_after_queue);
    RUN(user32_sdl_hmonitor_matches_dxgi);
    RUN(user32_sdl_restore_after_minimize);
    DONE();
}
