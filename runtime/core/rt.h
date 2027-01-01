/* Runtime Win64 para o dmc3.exe traduzido. GPL-3.0 */
#ifndef RT_H
#define RT_H
#include <stdint.h>
#include <stddef.h>

_Noreturn void rt_fatal(const char *kind, const char *fmt, ...)
    __attribute__((format(printf, 2, 3)));
#define RECOMP_TODO(va, text) rt_fatal("todo", "0x%llx %s", (unsigned long long)(va), (text))

#include "cpu64.h"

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

#endif
