/* Entrada do APK de diagnóstico (SDL_main). GPL-3.0
 * 1) checa o Vulkan contra os requisitos do DXVK; 2) desenha o triângulo D3D11 (se passar);
 * 3) grava relatorio.json no diretório externo do app; 4) mostra o resultado na tela;
 *    um toque chama DiagActivity.shareReport() para compartilhar o relatório. */
#include "tri.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <jni.h>
#include <android/log.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#define TAG "dmc3diag"

static std::string g_report_path;

/* logcat corta linhas em ~4 KB: manda o JSON em pedaços */
static void log_json(const char *json) {
  size_t n = strlen(json);
  for (size_t i = 0; i < n; i += 900)
    __android_log_print(ANDROID_LOG_INFO, TAG, "json[%zu]: %.*s", i / 900, (int)(n - i < 900 ? n - i : 900), json + i);
}

/* Antes de tocar no DXVK: se o driver derrubar o processo, o relatório PENDING fica no disco. */
static void on_prerun(const char *json, void *) {
  static const uint8_t zero[4] = {0, 0, 0, 0};
  log_json(json);
  if (!g_report_path.empty()) tri_write_report(g_report_path.c_str(), json, "PENDING", zero, "");
}

static void share_report(const std::string &path) {
  JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
  jobject act = (jobject)SDL_GetAndroidActivity();
  if (!env || !act) return;
  jclass cls = env->GetObjectClass(act);
  jmethodID m = env->GetMethodID(cls, "shareReport", "(Ljava/lang/String;)V");
  if (m) { jstring js = env->NewStringUTF(path.c_str()); env->CallVoidMethod(act, m, js); env->DeleteLocalRef(js); }
  if (env->ExceptionCheck()) env->ExceptionClear();
  env->DeleteLocalRef(cls); env->DeleteLocalRef(act);
}

static void split_lines(const std::string &s, std::vector<std::string> &out, size_t width) {
  size_t start = 0;
  while (start <= s.size()) {
    size_t nl = s.find('\n', start);
    std::string line = s.substr(start, nl == std::string::npos ? std::string::npos : nl - start);
    while (line.size() > width) { out.push_back(line.substr(0, width)); line = line.substr(width); }
    if (!line.empty()) out.push_back(line);
    if (nl == std::string::npos) break;
    start = nl + 1;
  }
}

int main(int, char **) {
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) { __android_log_print(ANDROID_LOG_ERROR, TAG, "SDL_Init: %s", SDL_GetError()); return 1; }
  SDL_Window *win = SDL_CreateWindow("DMC3 Diagnóstico", 0, 0, SDL_WINDOW_VULKAN | SDL_WINDOW_FULLSCREEN | SDL_WINDOW_RESIZABLE);
  if (!win) { __android_log_print(ANDROID_LOG_ERROR, TAG, "SDL_CreateWindow: %s", SDL_GetError()); return 1; }

  const char *dir = SDL_GetAndroidExternalStoragePath();
  std::string path;
  if (dir) {
    path = std::string(dir) + "/relatorio.json";
    g_report_path = path;
    tri_set_dxvk_log_dir(dir); /* dmc3diag: DXVK grava *_d3d11.log / *_dxgi.log aqui */
  }
  tri_set_prerun_callback(on_prerun, nullptr);

  static char json[65536]; json[0] = 0;
  char log[8192] = "";
  uint8_t px[4] = {0, 0, 0, 0};
  TriResult r = tri_run_checked(win, 120, px, log, sizeof log, json, sizeof json);
  __android_log_print(ANDROID_LOG_INFO, TAG, "resultado %s pixel %u,%u,%u,%u\n%s", tri_result_name(r), px[0], px[1], px[2], px[3], log);

  if (r == TRI_SKIPPED_REQS) log_json(json); /* sem prerun neste caminho */
  if (!path.empty() && tri_write_report(path.c_str(), json, tri_result_name(r), px, log) != 0) path.clear();

  /* Tela de resultado: renderer próprio do SDL, depois que o DXVK já liberou a janela */
  SDL_Renderer *ren = SDL_CreateRenderer(win, nullptr);
  bool ok = r == TRI_OK;
  std::string body = std::string(ok ? "DXVK OK - triangulo vermelho desenhado\n" :
                                 r == TRI_SKIPPED_REQS ? "DXVK NAO SUPORTADO neste driver\n" : "DXVK FALHOU ao desenhar\n");
  body += std::string("Resultado: ") + tri_result_name(r) + "\n\n" + log + "\n";
  body += path.empty() ? "Nao foi possivel gravar o relatorio.\n" : "Relatorio: " + path + "\n";
  body += "Toque na tela para compartilhar o relatorio.\n";

  bool running = true;
  while (running) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_EVENT_QUIT) running = false;
      else if ((e.type == SDL_EVENT_FINGER_UP || e.type == SDL_EVENT_MOUSE_BUTTON_UP) && !path.empty()) share_report(path);
      else if (e.type == SDL_EVENT_KEY_UP && e.key.key == SDLK_AC_BACK) running = false;
    }
    if (ren) {
      int w = 0, h = 0; SDL_GetCurrentRenderOutputSize(ren, &w, &h);
      float scale = w >= 1600 ? 3.0f : 2.0f;
      SDL_SetRenderScale(ren, scale, scale);
      SDL_SetRenderDrawColor(ren, 0, 0, 0, 255); SDL_RenderClear(ren);
      std::vector<std::string> lines; split_lines(body, lines, (size_t)(w / scale / 8) - 2);
      float y = 16;
      for (size_t i = 0; i < lines.size(); i++, y += 12) {
        if (i == 0) SDL_SetRenderDrawColor(ren, ok ? 60 : 255, ok ? 220 : 70, 60, 255);
        else SDL_SetRenderDrawColor(ren, 230, 230, 230, 255);
        SDL_RenderDebugText(ren, 8, y, lines[i].c_str());
      }
      SDL_RenderPresent(ren);
    }
    SDL_Delay(16);
  }
  if (ren) SDL_DestroyRenderer(ren);
  SDL_DestroyWindow(win);
  SDL_Quit();
  return 0;
}
