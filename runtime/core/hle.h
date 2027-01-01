/* Camada HLE: as funções importadas pelo jogo, chamadas com a convenção Win64. GPL-3.0 */
#ifndef HLE_H
#define HLE_H
#include "rt.h"

typedef void (*RtHleFn)(CPU *c);

/* Na entrada do handler, [rsp] é o endereço de retorno e o shadow space vem logo acima. */
#define HLE_ARG(c, n) ((n) == 0 ? (c)->rcx : (n) == 1 ? (c)->rdx : (n) == 2 ? (c)->r8 : \
                       (n) == 3 ? (c)->r9 : rd64((c)->rsp + 8 + 8 * (uint64_t)(n)))
#define HLE_FARG(c, n) ((c)->xmm[n].f32[0])
#define HLE_DARG(c, n) ((c)->xmm[n].f64[0])
#define HLE_RET(c, v) do { (c)->rax = (uint64_t)(v); } while (0)
#define HLE_RET_F(c, v) sse_load_ss(&(c)->xmm[0], (float)(v))
#define HLE_RET_D(c, v) sse_load_sd(&(c)->xmm[0], (double)(v))

#define RT_RETURN_MARKER 0x00000000E5E2FFF8ull

void rt_hle_register(const char *dll, const char *name, RtHleFn fn);
void rt_hle_stop(const char *dll, const char *name, int code);
/* Liga cada import a um handler; sem handler, um que chama rt_fatal("import", ...). Devolve quantos ficaram sem. */
int rt_hle_resolve(const hle_import_t *imports, uint32_t count);
int rt_hle_resolve_all(void);                 /* usa recomp_imports / HLE_COUNT gerados */
void rt_hle_call(CPU *c, uint32_t index);
const char *rt_hle_current_name(void);        /* "dll!name" do handler em execução */
int rt_hle_is_unresolved(uint32_t index);      /* 1 se o import ficou sem handler */

/* Thunks: endereços de guest (faixa RT_THUNK_BASE) que o dispatch leva a uma função do host com contexto.
 * Semântica de import: o handler não tira o endereço de retorno; o dispatch faz o "ret". */
#define RT_THUNK_BASE  0xE6000000ull
#define RT_THUNK_MAX   65536u
typedef void (*RtThunkFn)(CPU *c, void *ctx);
uint64_t rt_thunk_new(RtThunkFn fn, void *ctx);
/* Objeto COM/C++ falso: vtable de n entradas, cada uma um thunk que registra "<name> vfunc i" e devolve 0. */
uint64_t rt_fake_object(const char *name, int nslots);
/* Faz a vfunc `index` de todos os objetos falsos com esse nome devolver `value`. */
void rt_fake_set_return(const char *name, int index, uint64_t value);

/* Chama código do guest (callback) com a ABI Win64; devolve rax. */
uint64_t rt_call_guest(CPU *c, uint64_t fn, int nargs, const uint64_t *args);
/* Gancho para ponteiros de função do host (M1b). Devolve 1 se tratou. */
int rt_dispatch_host(CPU *c, uint64_t va);

#endif
