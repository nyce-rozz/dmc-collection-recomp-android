/* Registro de todos os handlers HLE. GPL-3.0 */
#ifndef HLE_ALL_H
#define HLE_ALL_H
#include "hle.h"
void rt_register_kernel32(void);
void rt_register_all(void);
/* Internos do KERNEL32 */
void rt_k32_register_file(void);
void rt_k32_register_sync(void);
void rt_k32_register_thread(void);
void rt_k32_register_misc(void);
void rt_set_last_error(uint32_t e);
uint32_t rt_errno_to_win(int e);
#define ARG(n) HLE_ARG(c, n)
#define RET(v) HLE_RET(c, v)
#define REG(dll, fn) rt_hle_register(dll, #fn, h_##fn)
#define INVALID_HANDLE_VALUE 0xFFFFFFFFFFFFFFFFull
#endif
