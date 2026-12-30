/* CLI de host do triângulo. GPL-3.0 */
#include "tri.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

static int g_resize_at = -1;
static void on_frame(SDL_Window *win, int frame, void *) {
  if (frame == 0) SDL_SetWindowSize(win, 640, 360);
  if (frame == g_resize_at) SDL_SetWindowSize(win, 1024, 576);
  SDL_SyncWindow(win);
}

static const char *g_report = nullptr;
static bool g_crash = false;
static void on_prerun(const char *json, void *) {
  static const uint8_t zero[4] = {0, 0, 0, 0};
  if (g_report) tri_write_report(g_report, json, "PENDING", zero, "");
  if (g_crash) abort(); /* simula o driver derrubando o processo dentro do DXVK */
}

int main(int argc, char **argv) {
  int frames = 3;
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "--frames") && i + 1 < argc) frames = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--resize-at") && i + 1 < argc) g_resize_at = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--force-missing") && i + 1 < argc) tri_set_force_missing(argv[++i]);
    else if (!strcmp(argv[i], "--report") && i + 1 < argc) g_report = argv[++i];
    else if (!strcmp(argv[i], "--log-dir") && i + 1 < argc) tri_set_dxvk_log_dir(argv[++i]);
    else if (!strcmp(argv[i], "--crash-after-prerun")) g_crash = true;
  }
  if (!SDL_Init(SDL_INIT_VIDEO)) { fprintf(stderr, "SDL_Init: %s\n", SDL_GetError()); return 2; }
  SDL_Window *win = SDL_CreateWindow("dmc3-diag tri", 640, 360, SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE);
  if (!win) { fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError()); return 2; }
  tri_set_frame_callback(on_frame, nullptr);
  tri_set_prerun_callback(on_prerun, nullptr);
  uint8_t px[4]; char log[4096] = ""; static char json[65536];
  TriResult r = tri_run_checked(win, frames, px, log, sizeof log, json, sizeof json);
  if (g_report) tri_write_report(g_report, json, tri_result_name(r), px, log);
  fputs(log, stderr);
  printf("PIXEL %u,%u,%u,%u\n", px[0], px[1], px[2], px[3]);
  printf("RESULT %s\n", tri_result_name(r));
  SDL_DestroyWindow(win); SDL_Quit();
  return (int)r;
}
