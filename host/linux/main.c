/* dmc3_host: carrega o dmc3.exe traduzido e roda a partir do entry point da CRT. GPL-3.0
 * Uso: dmc3_host <pasta_do_jogo> [dmc3_unpacked.exe] */
#define _GNU_SOURCE
#include "hle_all.h"
#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef DMC3_DEFAULT_EXE
#define DMC3_DEFAULT_EXE "game/work/dmc3_unpacked.exe"
#endif

static RtImage g_img;

/* TLS estático do exe: um bloco por thread copiado do template, índice 0. */
static void setup_tls(RtThread *t)
{
    if (!g_img.tls_index_va) return;
    uint64_t raw = g_img.tls_raw_end - g_img.tls_raw_start;
    uint8_t *blk = calloc(1, raw + g_img.tls_zero_fill + 16);
    memcpy(blk, (void *)(uintptr_t)g_img.tls_raw_start, raw);
    uint64_t *slots = calloc(64, 8);
    slots[0] = (uint64_t)(uintptr_t)blk;
    *(uint64_t *)(t->teb + TEB_TLS_POINTER) = (uint64_t)(uintptr_t)slots;
}

static void tls_callbacks(RtThread *t, uint32_t reason)
{
    for (int i = 0; i < g_img.n_tls_callbacks; i++) {
        uint64_t a[3] = { g_img.base, reason, 0 };
        rt_call_guest(&t->cpu, g_img.tls_callbacks[i], 3, a);
    }
}

static void on_thread_start(RtThread *t) { setup_tls(t); tls_callbacks(t, 2); }   /* DLL_THREAD_ATTACH */

static void on_crash(int sig, siginfo_t *si, void *uc)
{
    (void)uc;
    RtThread *t = rt_self();
    char buf[256];
    int n = snprintf(buf, sizeof buf, "FATAL signal %d addr 0x%llx guest rip 0x%llx in %s\n", sig,
                     (unsigned long long)(uintptr_t)si->si_addr, t ? (unsigned long long)t->cpu.rip : 0ull,
                     rt_hle_current_name());
    if (write(2, buf, (size_t)n) < 0) {}
    _exit(3);
}

static void install_crash_handler(void)
{
    static uint8_t alt[64 * 1024];
    stack_t ss = { .ss_sp = alt, .ss_size = sizeof alt };
    sigaltstack(&ss, NULL);
    struct sigaction sa = { 0 };
    sa.sa_sigaction = on_crash; sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigaction(SIGSEGV, &sa, NULL); sigaction(SIGBUS, &sa, NULL);
    sigaction(SIGILL, &sa, NULL); sigaction(SIGFPE, &sa, NULL);
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "uso: %s <pasta_do_jogo> [dmc3_unpacked.exe]\n", argv[0]); return 2; }
    const char *exe = argc > 2 ? argv[2] : getenv("DMC3_EXE") ? getenv("DMC3_EXE") : DMC3_DEFAULT_EXE;
    char save[4096];
    setenv("DMC3_GAME_DIR", argv[1], 1);
    if (!getenv("DMC3_SAVE_DIR")) { snprintf(save, sizeof save, "%s/../dmc3-save", argv[1]); setenv("DMC3_SAVE_DIR", save, 1); }
    mkdir(getenv("DMC3_SAVE_DIR"), 0755);
    setvbuf(stdout, NULL, _IOLBF, 0);
    install_crash_handler();

    rt_register_all();
    int missing = rt_hle_resolve_all();
    if (missing) fprintf(stderr, "host: %d imports without a handler (they are fatal if called)\n", missing);
    if (rt_load_image(exe, 0x140000000ull, &g_img)) return 3;
    if (rt_bind_imports(&g_img, recomp_imports, HLE_COUNT)) return 3;
    fprintf(stderr, "host: %s at 0x%llx (delta %lld), entry 0x%llx, %d TLS callback(s)\n", exe,
            (unsigned long long)g_img.base, (long long)g_img.delta, (unsigned long long)g_img.entry, g_img.n_tls_callbacks);

    RtThread *t = rt_thread_init_current(1u << 20);
    if (g_img.tls_index_va) wr32(g_img.tls_index_va, 0);
    setup_tls(t);
    rt_on_thread_start = on_thread_start;
    tls_callbacks(t, 1);                                          /* DLL_PROCESS_ATTACH */
    uint64_t r = rt_call_guest(&t->cpu, g_img.entry, 0, NULL);
    fflush(NULL);
    return (int)(uint32_t)r;
}
