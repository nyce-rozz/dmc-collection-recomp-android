/* USER32 sobre SDL3: a janela é um SDL_Window (o HWND é o próprio ponteiro, como a WSI SDL3 do DXVK
 * espera) e os eventos do SDL viram mensagens Win32 na fila de PeekMessageW/DispatchMessageW.
 * Sobrescreve os handlers de user32_headless.c com o mesmo nome. Hand-written. GPL-3.0 */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include "hle_all.h"

#define U "USER32.dll"
enum { WM_CREATE = 0x01, WM_DESTROY = 0x02, WM_SIZE = 0x05, WM_CLOSE = 0x10, WM_QUIT = 0x12,
       WM_ACTIVATEAPP = 0x1C, WM_NCCREATE = 0x81 };
#define CW_USEDEFAULT 0x80000000u

typedef struct { uint64_t hwnd; uint32_t msg; uint64_t w, l; } Msg;
static Msg g_q[256];
static unsigned g_head, g_n;
static int g_quit_pending; static uint32_t g_quit_code;
static uint64_t g_wndproc, g_main;              /* WndProc da classe e a janela principal */
static int g_cursor;

static void q_push(uint64_t hwnd, uint32_t msg, uint64_t w, uint64_t l)
{
    if (g_n == 256) rt_fatal("user32", "message queue overflow (msg 0x%x)", msg);
    g_q[(g_head + g_n++) % 256] = (Msg){ hwnd, msg, w, l };
}

static uint64_t send(uint64_t hwnd, uint32_t msg, uint64_t w, uint64_t l)
{
    if (!g_wndproc) return 0;
    uint64_t a[4] = { hwnd, msg, w, l };
    return rt_call_guest(&rt_self()->cpu, g_wndproc, 4, a);
}

static void ensure_sdl(void)
{
    if (SDL_WasInit(SDL_INIT_VIDEO)) return;
    if (!SDL_Init(SDL_INIT_VIDEO)) rt_fatal("user32", "SDL_Init: %s", SDL_GetError());
}

static void pump(void)
{
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        uint64_t hwnd = e.type >= SDL_EVENT_WINDOW_FIRST && e.type <= SDL_EVENT_WINDOW_LAST
                        ? (uint64_t)(uintptr_t)SDL_GetWindowFromID(e.window.windowID) : g_main;
        if (!hwnd) continue;
        switch (e.type) {
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED: q_push(hwnd, WM_CLOSE, 0, 0); break;
        case SDL_EVENT_WINDOW_RESIZED:
            q_push(hwnd, WM_SIZE, 0, ((uint64_t)(uint16_t)e.window.data2 << 16) | (uint16_t)e.window.data1); break;
        case SDL_EVENT_WINDOW_MINIMIZED: q_push(hwnd, WM_SIZE, 1, 0); break;      /* SIZE_MINIMIZED */
        case SDL_EVENT_WINDOW_RESTORED: case SDL_EVENT_WINDOW_MAXIMIZED: {        /* SIZE_RESTORED / SIZE_MAXIMIZED */
            int w = 0, h = 0; SDL_GetWindowSize((SDL_Window *)(uintptr_t)hwnd, &w, &h);
            q_push(hwnd, WM_SIZE, e.type == SDL_EVENT_WINDOW_MAXIMIZED ? 2 : 0, ((uint64_t)(uint16_t)h << 16) | (uint16_t)w);
            break;
        }
        case SDL_EVENT_WINDOW_FOCUS_GAINED: q_push(hwnd, WM_ACTIVATEAPP, 1, 0); break;
        case SDL_EVENT_WINDOW_FOCUS_LOST: q_push(hwnd, WM_ACTIVATEAPP, 0, 0); break;
        default: break;                                                         /* teclado/controle: M2 */
        }
    }
}

static void h_RegisterClassExW(CPU *c) { g_wndproc = rd64(ARG(0) + 8); RET(0xC001); }
static void h_UnregisterClassW(CPU *c) { RET(1); }

static void h_CreateWindowExW(CPU *c)
{
    ensure_sdl();
    uint64_t title = ARG(2), param = ARG(11);
    uint32_t style = (uint32_t)ARG(3);
    int32_t x = (int32_t)ARG(4), y = (int32_t)ARG(5), w = (int32_t)ARG(6), h = (int32_t)ARG(7);
    if ((uint32_t)w == CW_USEDEFAULT || w <= 0) w = 1280;
    if ((uint32_t)h == CW_USEDEFAULT || h <= 0) h = 720;
    char *t = title ? rt_u16_to_utf8(title, -1) : NULL;
    SDL_Window *win = SDL_CreateWindow(t ? t : "", w, h, SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN);
    free(t);
    if (!win) rt_fatal("user32", "SDL_CreateWindow: %s", SDL_GetError());
    uint64_t hwnd = (uint64_t)(uintptr_t)win;
    if (!g_main) g_main = hwnd;
    fprintf(stderr, "user32: CreateWindowExW -> SDL window %p (%dx%d)\n", (void *)win, w, h);
    /* CREATESTRUCTW (Win64): lpCreateParams, hInstance, hMenu, hwndParent, cy, cx, y, x, style, name, class, exstyle */
    uint8_t *cs = calloc(1, 80);
    memcpy(cs, &param, 8); memcpy(cs + 8, &(uint64_t){ ARG(10) }, 8); memcpy(cs + 16, &(uint64_t){ ARG(9) }, 8);
    memcpy(cs + 24, &(uint64_t){ ARG(8) }, 8);
    int32_t geo[4] = { h, w, y, x }; memcpy(cs + 32, geo, 16); memcpy(cs + 48, &style, 4);
    memcpy(cs + 56, &title, 8); memcpy(cs + 64, &(uint64_t){ ARG(1) }, 8); memcpy(cs + 72, &(uint32_t){ (uint32_t)ARG(0) }, 4);
    uint64_t ok = send(hwnd, WM_NCCREATE, 0, (uint64_t)(uintptr_t)cs);
    if (g_wndproc && !ok) { free(cs); SDL_DestroyWindow(win); if (g_main == hwnd) g_main = 0; RET(0); return; }
    if ((int64_t)send(hwnd, WM_CREATE, 0, (uint64_t)(uintptr_t)cs) == -1) { free(cs); SDL_DestroyWindow(win); if (g_main == hwnd) g_main = 0; RET(0); return; }
    free(cs);
    if (style & 0x10000000u) SDL_ShowWindow(win);                                /* WS_VISIBLE */
    RET(hwnd);
}

static void h_DefWindowProcW(CPU *c)
{
    uint32_t msg = (uint32_t)ARG(1);
    if (msg == WM_NCCREATE) { RET(1); return; }
    if (msg == WM_CLOSE) {                                  /* DestroyWindow: WM_DESTROY vai direto para a WndProc */
        uint64_t hwnd = ARG(0);
        send(hwnd, WM_DESTROY, 0, 0);
        SDL_HideWindow((SDL_Window *)(uintptr_t)hwnd);
    }
    RET(0);
}

static void h_PeekMessageW(CPU *c)
{
    uint64_t m = ARG(0); uint32_t lo = (uint32_t)ARG(2), hi = (uint32_t)ARG(3), flags = (uint32_t)ARG(4);
    if (SDL_WasInit(SDL_INIT_VIDEO)) pump();
    for (unsigned k = 0; k < g_n; k++) {
        Msg *q = &g_q[(g_head + k) % 256];
        if ((lo || hi) && (q->msg < lo || q->msg > hi)) continue;
        memset((void *)(uintptr_t)m, 0, 48);
        wr64(m, q->hwnd); wr32(m + 8, q->msg); wr64(m + 16, q->w); wr64(m + 24, q->l);
        wr32(m + 32, (uint32_t)SDL_GetTicks());
        if (flags & 1) {                                     /* PM_REMOVE: tira da fila mantendo a ordem */
            for (unsigned j = k; j + 1 < g_n; j++) g_q[(g_head + j) % 256] = g_q[(g_head + j + 1) % 256];
            g_n--;
        }
        RET(1); return;
    }
    if (g_quit_pending && (!(lo || hi) || (WM_QUIT >= lo && WM_QUIT <= hi))) {
        memset((void *)(uintptr_t)m, 0, 48); wr32(m + 8, WM_QUIT); wr64(m + 16, g_quit_code);
        if (flags & 1) g_quit_pending = 0;
        RET(1); return;
    }
    RET(0);
}

static void h_DispatchMessageW(CPU *c)
{
    uint64_t m = ARG(0);
    RET(send(rd64(m), rd32(m + 8), rd64(m + 16), rd64(m + 24)));
}
static void h_TranslateMessage(CPU *c) { RET(0); }
static void h_PostMessageW(CPU *c) { q_push(ARG(0), (uint32_t)ARG(1), ARG(2), ARG(3)); RET(1); }
static void h_PostQuitMessage(CPU *c) { g_quit_pending = 1; g_quit_code = (uint32_t)ARG(0); }

static SDL_Window *W(uint64_t hwnd) { return (SDL_Window *)(uintptr_t)hwnd; }
static void h_ShowWindow(CPU *c) { if (ARG(0)) { if ((uint32_t)ARG(1)) SDL_ShowWindow(W(ARG(0))); else SDL_HideWindow(W(ARG(0))); } RET(0); }
static void h_UpdateWindow(CPU *c) { RET(1); }
static void h_SetWindowPos(CPU *c)
{
    uint64_t hwnd = ARG(0); uint32_t flags = (uint32_t)ARG(6);
    if (!hwnd) { RET(0); return; }
    if (!(flags & 0x1)) SDL_SetWindowSize(W(hwnd), (int32_t)ARG(4), (int32_t)ARG(5));       /* SWP_NOSIZE */
    if (!(flags & 0x2)) SDL_SetWindowPosition(W(hwnd), (int32_t)ARG(2), (int32_t)ARG(3));   /* SWP_NOMOVE */
    if (flags & 0x40) SDL_ShowWindow(W(hwnd));                                              /* SWP_SHOWWINDOW */
    RET(1);
}
static void h_GetForegroundWindow(CPU *c) { RET(g_main); }
static void h_SetForegroundWindow(CPU *c) { if (ARG(0)) SDL_RaiseWindow(W(ARG(0))); RET(1); }
static void h_GetFocus(CPU *c) { RET(g_main); }
static void h_SetFocus(CPU *c) { RET(g_main); }
static void h_GetTopWindow(CPU *c) { RET(g_main); }
static void h_IsIconic(CPU *c) { RET(ARG(0) && (SDL_GetWindowFlags(W(ARG(0))) & SDL_WINDOW_MINIMIZED) ? 1 : 0); }
static void h_IsWindowVisible(CPU *c) { RET(ARG(0) && !(SDL_GetWindowFlags(W(ARG(0))) & SDL_WINDOW_HIDDEN) ? 1 : 0); }
static void h_ShowCursor(CPU *c)
{
    g_cursor += (uint32_t)ARG(0) ? 1 : -1;
    if (SDL_WasInit(SDL_INIT_VIDEO)) { if (g_cursor >= 0) SDL_ShowCursor(); else SDL_HideCursor(); }
    RET((uint32_t)g_cursor);
}
static void h_MonitorFromWindow(CPU *c)
{
    ensure_sdl();
    SDL_DisplayID d = ARG(0) ? SDL_GetDisplayForWindow(W(ARG(0))) : SDL_GetPrimaryDisplay();
    if (!d) d = SDL_GetPrimaryDisplay();
    RET(d);                                      /* o SDL_DisplayID cru, como o toHmonitor do DXVK */
}
static void h_GetMonitorInfoW(CPU *c)
{
    ensure_sdl();
    uint64_t mi = ARG(1);                        /* MONITORINFO: cbSize, rcMonitor, rcWork, dwFlags */
    SDL_DisplayID d = (SDL_DisplayID)(uint32_t)ARG(0);
    SDL_Rect b, u;
    if (!d || !SDL_GetDisplayBounds(d, &b)) { RET(0); return; }
    if (!SDL_GetDisplayUsableBounds(d, &u)) u = b;
    int32_t r[8] = { b.x, b.y, b.x + b.w, b.y + b.h, u.x, u.y, u.x + u.w, u.y + u.h };
    memcpy((void *)(uintptr_t)(mi + 4), r, 32);
    wr32(mi + 36, d == SDL_GetPrimaryDisplay() ? 1 : 0);   /* MONITORINFOF_PRIMARY */
    RET(1);
}

#define R(n) rt_hle_register(U, #n, h_##n)
void rt_register_user32_sdl(void)
{
    R(RegisterClassExW); R(UnregisterClassW); R(CreateWindowExW); R(DefWindowProcW); R(PeekMessageW);
    R(DispatchMessageW); R(TranslateMessage); R(PostMessageW); R(PostQuitMessage); R(ShowWindow);
    R(UpdateWindow); R(SetWindowPos); R(GetForegroundWindow); R(SetForegroundWindow); R(GetFocus);
    R(SetFocus); R(GetTopWindow); R(IsIconic); R(IsWindowVisible); R(ShowCursor); R(MonitorFromWindow);
    R(GetMonitorInfoW);
}
