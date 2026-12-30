/* tri: triângulo D3D11 via DXVK native (SDL3 WSI). GPL-3.0 */
#ifndef TRI_H
#define TRI_H
#include <stddef.h>
#include <stdint.h>
#include <SDL3/SDL.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef enum { TRI_OK = 0, TRI_SKIPPED_REQS = 1, TRI_FAIL_DEVICE = 2, TRI_FAIL_PIXEL = 3 } TriResult;

const char *tri_result_name(TriResult r);

/* Chamado no início de cada frame (frame começa em 0). Usado para testes de resize. */
typedef void (*TriFrameCb)(SDL_Window *win, int frame, void *ud);
void tri_set_frame_callback(TriFrameCb cb, void *ud);

/* Só para testes: zera esse recurso nas capacidades antes da checagem. */
void tri_set_force_missing(const char *feature_name);

/* A janela precisa ter sido criada com SDL_WINDOW_VULKAN. */
TriResult tri_run(SDL_Window *win, int frames, uint8_t out_rgba[4], char *log, size_t loglen);

/* Roda vkr_collect + vkr_check_dxvk antes; se falhar, não toca no DXVK.
 * Se json != NULL, escreve o relatório vkreport (sem os campos tri_*). */
TriResult tri_run_checked(SDL_Window *win, int frames, uint8_t out_rgba[4], char *log, size_t loglen,
                          char *json, size_t jsonlen);

#ifdef __cplusplus
}
#endif
#endif
