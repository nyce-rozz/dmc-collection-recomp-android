/* Registra a parte gráfica (DXVK + SDL3) por cima dos handlers headless. GPL-3.0 */
void rt_register_d3d11(void);
void rt_register_user32_sdl(void);
#include <stdlib.h>
/* DMC3_HEADLESS=1 mantém o caminho do M1a (USER32 falso, parada em CreateDXGIFactory). */
void rt_register_gfx(void) { if (getenv("DMC3_HEADLESS")) return; rt_register_user32_sdl(); rt_register_d3d11(); }
