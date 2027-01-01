/* USER32 sem janela (M1a). Substituído por SDL3 no M1b. GPL-3.0 */
#define _GNU_SOURCE
#include "hle_all.h"
#include <stdio.h>
#include <unistd.h>

#define U "USER32.dll"
#define HWND_MAIN 0x10010ull
#define HMONITOR_MAIN 0x20020ull
static uint64_t g_wndproc;                 /* lpfnWndProc da classe registrada (o M1b usa) */
static int32_t g_long[32];                 /* GetWindowLongW por índice (-21..0) */
static int g_cursor, g_quit;
static uint32_t g_main_tid;

static int32_t *wl(int32_t i) { return i <= 0 && i > -32 ? &g_long[-i] : NULL; }
static void h_RegisterClassExW(CPU *c) { g_wndproc = rd64(ARG(0) + 8); RET(0xC001); }
static void h_UnregisterClassW(CPU *c) { RET(1); }
static void h_CreateWindowExW(CPU *c) { g_main_tid = rt_self() ? rt_self()->tid : 0; RET(HWND_MAIN); }
static void h_FindWindowW(CPU *c) { RET(0); }
static void h_GetWindowLongW(CPU *c) { int32_t *p = wl((int32_t)ARG(1)); RET(p ? (uint32_t)*p : 0); }
static void h_SetWindowLongW(CPU *c) { int32_t *p = wl((int32_t)ARG(1)); int32_t o = p ? *p : 0; if (p) *p = (int32_t)ARG(2); RET((uint32_t)o); }
static void h_GetForegroundWindow(CPU *c) { RET(HWND_MAIN); }
static void h_SetForegroundWindow(CPU *c) { RET(1); }
static void h_GetFocus(CPU *c) { RET(HWND_MAIN); }
static void h_SetFocus(CPU *c) { RET(HWND_MAIN); }
static void h_GetTopWindow(CPU *c) { RET(HWND_MAIN); }
static void h_GetWindow(CPU *c) { RET(0); }
static void h_IsIconic(CPU *c) { RET(0); }
static void h_IsWindowVisible(CPU *c) { RET(1); }
static void h_ShowWindow(CPU *c) { RET(0); }
static void h_UpdateWindow(CPU *c) { RET(1); }
static void h_SetWindowPos(CPU *c) { RET(1); }
static void h_ShowCursor(CPU *c) { g_cursor += (uint32_t)ARG(0) ? 1 : -1; RET((uint32_t)g_cursor); }
static void h_LoadIconW(CPU *c) { RET(0x40040); }
static void h_LoadCursorW(CPU *c) { RET(0x40050); }
static void h_MonitorFromWindow(CPU *c) { RET(HMONITOR_MAIN); }
static void h_GetMonitorInfoW(CPU *c)
{
    uint64_t mi = ARG(1);                        /* MONITORINFO: cbSize, rcMonitor, rcWork, dwFlags */
    int32_t r[4] = { 0, 0, 1920, 1080 };
    memcpy((void *)(uintptr_t)(mi + 4), r, 16); memcpy((void *)(uintptr_t)(mi + 20), r, 16);
    wr32(mi + 36, 1);                            /* MONITORINFOF_PRIMARY */
    RET(1);
}
static void h_GetWindowThreadProcessId(CPU *c) { if (ARG(1)) wr32(ARG(1), (uint32_t)getpid()); RET(g_main_tid); }
static void h_SetWindowsHookExW(CPU *c) { RET(0x30030); }
static void h_UnhookWindowsHookEx(CPU *c) { RET(1); }
static void h_CallNextHookEx(CPU *c) { RET(0); }
static void h_keybd_event(CPU *c) { (void)c; }
static void h_DefWindowProcW(CPU *c) { RET(0); }
static void h_PostQuitMessage(CPU *c) { g_quit = 1; }
static void h_PostMessageW(CPU *c) { fprintf(stderr, "user32: PostMessageW msg=0x%x dropped\n", (uint32_t)ARG(1)); RET(1); }
static void h_TranslateMessage(CPU *c) { RET(0); }
static void h_DispatchMessageW(CPU *c) { RET(0); }
static void h_PeekMessageW(CPU *c)
{
    if (!g_quit) { RET(0); return; }
    uint64_t m = ARG(0);                          /* MSG: hwnd, message, wParam, lParam, time, pt */
    memset((void *)(uintptr_t)m, 0, 48); wr32(m + 8, 0x12);   /* WM_QUIT */
    if ((uint32_t)ARG(4) & 1) g_quit = 0;         /* PM_REMOVE */
    RET(1);
}

void rt_register_user32(void)
{
    REG(U, RegisterClassExW); REG(U, UnregisterClassW); REG(U, CreateWindowExW); REG(U, FindWindowW);
    REG(U, GetWindowLongW); REG(U, SetWindowLongW); REG(U, GetForegroundWindow); REG(U, SetForegroundWindow);
    REG(U, GetFocus); REG(U, SetFocus); REG(U, GetTopWindow); REG(U, GetWindow); REG(U, IsIconic);
    REG(U, IsWindowVisible); REG(U, ShowWindow); REG(U, UpdateWindow); REG(U, SetWindowPos); REG(U, ShowCursor);
    REG(U, LoadIconW); REG(U, LoadCursorW); REG(U, MonitorFromWindow); REG(U, GetMonitorInfoW);
    REG(U, GetWindowThreadProcessId); REG(U, SetWindowsHookExW); REG(U, UnhookWindowsHookEx);
    REG(U, CallNextHookEx); REG(U, keybd_event); REG(U, DefWindowProcW); REG(U, PostQuitMessage);
    REG(U, PostMessageW); REG(U, TranslateMessage); REG(U, DispatchMessageW); REG(U, PeekMessageW);
}
