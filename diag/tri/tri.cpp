/* tri: triângulo D3D11 via DXVK native. GPL-3.0 */
#include "tri.h"
#include "vkreport.h"
#include "tri_shaders.h"
#include <d3d11.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdarg>
#include <string>
#include <sys/stat.h>

static TriFrameCb g_cb = nullptr;
static void *g_cb_ud = nullptr;
static char g_force_missing[128] = "";
static TriPreRunCb g_prerun = nullptr;
static void *g_prerun_ud = nullptr;
static std::string g_log_dir;
static const char *APP_VERSION = "0.1";

extern "C" void tri_set_prerun_callback(TriPreRunCb cb, void *ud) { g_prerun = cb; g_prerun_ud = ud; }
extern "C" void tri_set_dxvk_log_dir(const char *dir) { g_log_dir = dir ? dir : ""; }

static std::string json_escape(const char *s) {
  std::string o;
  for (; s && *s; s++) {
    char c = *s;
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if (c == '\n') o += "\\n";
    else if ((unsigned char)c < 0x20) { char t[8]; snprintf(t, sizeof t, "\\u%04x", c); o += t; }
    else o += c;
  }
  return o;
}

extern "C" int tri_write_report(const char *path, const char *vk_json, const char *tri_result,
                                const uint8_t px[4], const char *log) {
  if (!path || !*path) return -1;
  std::string rep(vk_json ? vk_json : "");
  if (rep.empty() || rep.back() != '}') rep = "{}";
  char extra[256];
  snprintf(extra, sizeof extra, "%s\"app_version\":\"%s\",\"tri_result\":\"%s\",\"tri_pixel\":[%u,%u,%u,%u],\"log\":\"",
           rep.size() > 2 ? "," : "", APP_VERSION, tri_result, px[0], px[1], px[2], px[3]);
  rep.insert(rep.size() - 1, std::string(extra) + json_escape(log) + "\"");
  std::string tmp = std::string(path) + ".tmp";
  FILE *f = fopen(tmp.c_str(), "wb");
  if (!f) return -1;
  bool ok = fwrite(rep.data(), 1, rep.size(), f) == rep.size();
  ok = (fflush(f) == 0) && ok;
  ok = (fclose(f) == 0) && ok;
  if (!ok || rename(tmp.c_str(), path) != 0) { remove(tmp.c_str()); return -1; }
  return 0;
}

extern "C" void tri_set_frame_callback(TriFrameCb cb, void *ud) { g_cb = cb; g_cb_ud = ud; }
extern "C" void tri_set_force_missing(const char *n) { snprintf(g_force_missing, sizeof g_force_missing, "%s", n ? n : ""); }

extern "C" const char *tri_result_name(TriResult r) {
  switch (r) {
    case TRI_OK: return "TRI_OK";
    case TRI_SKIPPED_REQS: return "TRI_SKIPPED_REQS";
    case TRI_FAIL_DEVICE: return "TRI_FAIL_DEVICE";
    case TRI_FAIL_PIXEL: return "TRI_FAIL_PIXEL";
  }
  return "?";
}

static void logf(char *log, size_t len, const char *fmt, ...) {
  if (!log || !len) return;
  size_t used = strnlen(log, len);
  if (used + 1 >= len) return;
  va_list ap; va_start(ap, fmt); vsnprintf(log + used, len - used, fmt, ap); va_end(ap);
}

template <class T> static void rel(T *&p) { if (p) { p->Release(); p = nullptr; } }

namespace {
struct Gfx {
  ID3D11Device *dev = nullptr;
  ID3D11DeviceContext *ctx = nullptr;
  IDXGISwapChain *sc = nullptr;
  ID3D11RenderTargetView *rtv = nullptr;
  ID3D11VertexShader *vs = nullptr;
  ID3D11PixelShader *ps = nullptr;
  ID3D11InputLayout *il = nullptr;
  ID3D11Buffer *vb = nullptr;
  ID3D11RasterizerState *rs = nullptr;
  UINT w = 0, h = 0;
  ~Gfx() { rel(rs); rel(vb); rel(il); rel(ps); rel(vs); rel(rtv); rel(sc); rel(ctx); rel(dev); }
};
}

static bool make_rtv(Gfx &g) {
  ID3D11Texture2D *bb = nullptr;
  if (FAILED(g.sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void **)&bb))) return false;
  D3D11_TEXTURE2D_DESC d; bb->GetDesc(&d); g.w = d.Width; g.h = d.Height;
  HRESULT hr = g.dev->CreateRenderTargetView(bb, nullptr, &g.rtv);
  bb->Release();
  return SUCCEEDED(hr);
}

static bool read_center(Gfx &g, uint8_t out[4]) {
  ID3D11Texture2D *bb = nullptr, *st = nullptr;
  if (FAILED(g.sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void **)&bb))) return false;
  D3D11_TEXTURE2D_DESC d; bb->GetDesc(&d);
  d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; d.MiscFlags = 0;
  bool ok = false;
  if (SUCCEEDED(g.dev->CreateTexture2D(&d, nullptr, &st))) {
    g.ctx->CopyResource(st, bb);
    D3D11_MAPPED_SUBRESOURCE m;
    if (SUCCEEDED(g.ctx->Map(st, 0, D3D11_MAP_READ, 0, &m))) {
      const uint8_t *p = (const uint8_t *)m.pData + (d.Height / 2) * m.RowPitch + (d.Width / 2) * 4;
      memcpy(out, p, 4);
      g.ctx->Unmap(st, 0);
      ok = true;
    }
    st->Release();
  }
  bb->Release();
  return ok;
}

extern "C" TriResult tri_run(SDL_Window *win, int frames, uint8_t out[4], char *log, size_t loglen) {
  memset(out, 0, 4);
  if (!getenv("DXVK_WSI_DRIVER")) setenv("DXVK_WSI_DRIVER", "SDL3", 1);
  Gfx g;
  int pw = 0, ph = 0; SDL_GetWindowSizeInPixels(win, &pw, &ph);
  DXGI_SWAP_CHAIN_DESC sd = {};
  sd.BufferDesc.Width = pw; sd.BufferDesc.Height = ph;
  sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  sd.SampleDesc.Count = 1;
  sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  sd.BufferCount = 2;
  sd.OutputWindow = (HWND)win;
  sd.Windowed = TRUE;
  sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
  D3D_FEATURE_LEVEL fl;
  const D3D_FEATURE_LEVEL want[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1 };
  HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, want, 2,
                                             D3D11_SDK_VERSION, &sd, &g.sc, &g.dev, &fl, &g.ctx);
  if (FAILED(hr)) { logf(log, loglen, "D3D11CreateDeviceAndSwapChain falhou: 0x%08x\n", (unsigned)hr); return TRI_FAIL_DEVICE; }
  logf(log, loglen, "feature level 0x%x\n", (unsigned)fl);

  if (FAILED(g.dev->CreateVertexShader(TRI_VS_DXBC, sizeof TRI_VS_DXBC, nullptr, &g.vs)) ||
      FAILED(g.dev->CreatePixelShader(TRI_PS_DXBC, sizeof TRI_PS_DXBC, nullptr, &g.ps))) {
    logf(log, loglen, "criação dos shaders falhou\n"); return TRI_FAIL_DEVICE;
  }
  D3D11_INPUT_ELEMENT_DESC ie = { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 };
  const float verts[] = { -0.5f, -0.5f, 0.0f, 0.5f, 0.5f, -0.5f };
  D3D11_BUFFER_DESC bd = { sizeof verts, D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0 };
  D3D11_SUBRESOURCE_DATA init = { verts, 0, 0 };
  D3D11_RASTERIZER_DESC rd = {}; rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_NONE; rd.DepthClipEnable = TRUE;
  if (FAILED(g.dev->CreateInputLayout(&ie, 1, TRI_VS_DXBC, sizeof TRI_VS_DXBC, &g.il)) ||
      FAILED(g.dev->CreateBuffer(&bd, &init, &g.vb)) || FAILED(g.dev->CreateRasterizerState(&rd, &g.rs)) ||
      !make_rtv(g)) {
    logf(log, loglen, "criação de recursos falhou\n"); return TRI_FAIL_DEVICE;
  }

  bool got = false;
  for (int f = 0; f < frames; f++) {
    if (g_cb) g_cb(win, f, g_cb_ud);
    SDL_Event e; while (SDL_PollEvent(&e)) {}
    SDL_GetWindowSizeInPixels(win, &pw, &ph);
    if (pw > 0 && ph > 0 && ((UINT)pw != g.w || (UINT)ph != g.h)) {
      g.ctx->OMSetRenderTargets(0, nullptr, nullptr); rel(g.rtv);
      hr = g.sc->ResizeBuffers(0, pw, ph, DXGI_FORMAT_UNKNOWN, 0);
      if (FAILED(hr) || !make_rtv(g)) { logf(log, loglen, "ResizeBuffers falhou: 0x%08x\n", (unsigned)hr); return TRI_FAIL_DEVICE; }
      logf(log, loglen, "resize %ux%u\n", g.w, g.h);
    }
    const float black[4] = { 0, 0, 0, 1 };
    D3D11_VIEWPORT vp = { 0, 0, (float)g.w, (float)g.h, 0, 1 };
    UINT stride = 8, off = 0;
    g.ctx->ClearRenderTargetView(g.rtv, black);
    g.ctx->OMSetRenderTargets(1, &g.rtv, nullptr);
    g.ctx->RSSetViewports(1, &vp);
    g.ctx->RSSetState(g.rs);
    g.ctx->IASetInputLayout(g.il);
    g.ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    g.ctx->IASetVertexBuffers(0, 1, &g.vb, &stride, &off);
    g.ctx->VSSetShader(g.vs, nullptr, 0);
    g.ctx->PSSetShader(g.ps, nullptr, 0);
    g.ctx->Draw(3, 0);
    if (f == frames - 1) got = read_center(g, out);
    hr = g.sc->Present(1, 0);
    if (FAILED(hr)) { logf(log, loglen, "Present falhou: 0x%08x\n", (unsigned)hr); return TRI_FAIL_DEVICE; }
  }
  if (!got) { logf(log, loglen, "leitura do backbuffer falhou\n"); return TRI_FAIL_PIXEL; }
  return (out[0] == 255 && out[1] == 0 && out[2] == 0 && out[3] == 255) ? TRI_OK : TRI_FAIL_PIXEL;
}

extern "C" TriResult tri_run_checked(SDL_Window *win, int frames, uint8_t out[4], char *log, size_t loglen,
                                     char *json, size_t jsonlen) {
  memset(out, 0, 4);
  VkrCaps caps; vkr_collect(&caps);
  if (g_force_missing[0])
    for (size_t i = 0; i < caps.n_features; i++)
      if (!strcmp(caps.features[i].name, g_force_missing)) caps.features[i].supported = 0;
  VkrCheck chk = vkr_check_dxvk(&caps);
  static char local_json[65536];
  if (!json || !jsonlen) { json = local_json; jsonlen = sizeof local_json; }
  vkr_to_json(&caps, &chk, json, jsonlen);
  int pass = chk.pass;
  for (size_t i = 0; i < chk.n_missing; i++) logf(log, loglen, "falta: %s\n", chk.missing[i]);
  vkr_check_free(&chk); vkr_free(&caps);
  if (!pass) return TRI_SKIPPED_REQS;
  if (!g_log_dir.empty()) {
    mkdir(g_log_dir.c_str(), 0755);
    setenv("DXVK_LOG_PATH", g_log_dir.c_str(), 1);
  }
  if (g_prerun) g_prerun(json, g_prerun_ud);
  return tri_run(win, frames, out, log, loglen);
}
