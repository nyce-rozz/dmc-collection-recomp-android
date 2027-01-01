/* Registra a parte gráfica (DXVK + SDL3) por cima dos handlers headless. GPL-3.0 */
void rt_register_d3d11(void);
void rt_register_user32_sdl(void);
void rt_register_gfx(void) { rt_register_user32_sdl(); rt_register_d3d11(); }
