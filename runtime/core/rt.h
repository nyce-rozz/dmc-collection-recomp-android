/* Runtime Win64 para o dmc3.exe traduzido. GPL-3.0 */
#ifndef RT_H
#define RT_H
#include <stdint.h>
#include <stddef.h>

_Noreturn void rt_fatal(const char *kind, const char *fmt, ...)
    __attribute__((format(printf, 2, 3)));
#define RECOMP_TODO(va, text) rt_fatal("todo", "0x%llx %s", (unsigned long long)(va), (text))

#include "recomp_dispatch.h"   /* gerado: cpu64.h, HLE_*, hle_import_t */

/* ---- guest threads and the fake TEB ---- */
#define RT_TEB_SIZE   0x2000u
#define RT_PEB_SIZE   0x1000u
#define TEB_STACK_BASE   0x08
#define TEB_STACK_LIMIT  0x10
#define TEB_SELF         0x30
#define TEB_PID          0x40
#define TEB_TID          0x48
#define TEB_TLS_POINTER  0x58
#define TEB_PEB          0x60
#define TEB_LAST_ERROR   0x68
#define PEB_IMAGE_BASE   0x10

typedef struct RtThread {
    CPU cpu;
    uint8_t *teb;
    uint64_t stack_base, stack_limit; /* base = topo (endereço alto) */
    uint32_t tid;
} RtThread;

RtThread *rt_self(void);
RtThread *rt_thread_init_current(uint64_t stack_size);
uint8_t *rt_peb(void);

uint64_t rt_gs_read(uint64_t off, int size);
void rt_gs_write(uint64_t off, uint64_t v, int size);
void rt_cpuid(CPU *c);
void rt_xgetbv(CPU *c);
void rt_fastfail(CPU *c, uint32_t code);
void rt_int3(CPU *c);

/* ---- PE loader ---- */
typedef struct {
    uint64_t base, size, entry;
    int64_t delta;
    uint64_t tls_callbacks[16];
    int n_tls_callbacks;
    uint64_t tls_index_va;              /* 0 sem TLS */
    uint64_t tls_raw_start, tls_raw_end; /* VAs já relocados */
    uint32_t tls_zero_fill;
} RtImage;

int rt_load_image(const char *path, uint64_t preferred_base, RtImage *out);
void rt_unload_image(RtImage *img);
int rt_bind_imports(const RtImage *img, const hle_import_t *imports, uint32_t count);

/* ---- handles ---- */
typedef enum { RH_FILE = 1, RH_EVENT, RH_THREAD, RH_FIND, RH_MUTEX } RtHandleKind;
#define RT_CURRENT_PROCESS ((uint64_t)-1)
#define RT_CURRENT_THREAD  ((uint64_t)-2)
uint64_t rt_handle_new(RtHandleKind k, void *obj);
void *rt_handle_get(uint64_t h, RtHandleKind k);   /* NULL se não existe ou é de outro tipo */
int rt_handle_close(uint64_t h);                    /* 0 ok, -1 handle inválido */

/* ---- UTF-16LE do guest ---- */
size_t rt_u16len(uint64_t guest_ptr);
char *rt_u16_to_utf8(uint64_t guest_ptr, int64_t len); /* len -1 = até o NUL; malloc */
size_t rt_utf8_to_u16(const char *s, uint64_t guest_dst, size_t cap_units); /* unidades, sem o NUL */

/* ---- caminhos Windows -> host ---- */
#define RT_GAME_PREFIX "C:\\DMC3"
char *rt_path_to_host(const char *win_path); /* malloc; NULL fora de C:\DMC3 */

/* ---- objetos esperáveis (eventos e threads) ---- */
typedef struct RtWaitable RtWaitable;
RtWaitable *rt_waitable_new(int manual_reset, int initial);
void rt_waitable_set(RtWaitable *w);
void rt_waitable_reset(RtWaitable *w);
int rt_waitable_wait(RtWaitable *w, uint32_t ms);   /* 0 sinalizado, 1 timeout */
void rt_waitable_free(RtWaitable *w);

/* ---- threads do guest ---- */
typedef struct {
    RtWaitable *done;       /* manual-reset, sinalizado quando a thread termina */
    uint32_t tid;
    uint64_t exit_code;
} RtGuestThread;
/* Chamado em cada thread nova do guest antes do código dela (TLS, callbacks DLL_THREAD_ATTACH). */
extern void (*rt_on_thread_start)(RtThread *t);
RtGuestThread *rt_thread_spawn(uint64_t start, uint64_t param, uint64_t stack_size);

#endif
