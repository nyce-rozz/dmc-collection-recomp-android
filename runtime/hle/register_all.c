/* Registra todos os handlers HLE. GPL-3.0 */
#include "hle_all.h"
void rt_register_ucrt(void);
void rt_register_vcruntime(void);
void rt_register_user32(void);
void rt_register_middleware(void);
#pragma weak rt_register_gfx
void rt_register_gfx(void);
void rt_register_all(void)
{
    rt_register_kernel32(); rt_register_ucrt(); rt_register_vcruntime();
    rt_register_user32(); rt_register_middleware();
    if (rt_register_gfx) rt_register_gfx();   /* só no host com DXVK/SDL3 (rt_gfx) */
}
