# M1b: janela SDL3 e ponte D3D11 → DXVK — plano de implementação

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** O `dmc3.exe` traduzido abre uma janela SDL3 de verdade no Linux e cria o device D3D11 e a swapchain no DXVK native (lavapipe, sob Xvfb). Ele chega ao laço de frames, e `IDXGISwapChain::Present` é chamado 3 vezes ou mais. Tudo isso sem FATAL.

**Architecture:**
- **Proxies COM.** O guest nunca toca um objeto do DXVK. Cada ponteiro de interface que sai do DXVK vira um *proxy*: memória do guest `{vtbl, host}`. Cada entrada da vtbl é um thunk da faixa `0xE6000000`, um por (interface, método).
- **O thunk.** Lê os argumentos no ABI Win64 da `CPU` (inteiros em rcx/rdx/r8/r9, floats em xmm0-3, o resto na pilha). Desembrulha os proxies que chegam, chama o método do host no ABI nativo (o compilador C resolve isso em x86-64 e em aarch64) e embrulha as interfaces que saem.
- **Código gerado.** Os thunks saem de um gerador Python que lê as vtables C dos headers mingw do DXVK. Nada é escrito à mão por método, a não ser as exceções listadas.
- **Janela.** O USER32 passa a usar o SDL3 e o HWND é o próprio `SDL_Window*`, que é o que a WSI SDL3 do DXVK espera.

**Tech Stack:**
- C11 e Python 3 (gerador).
- DXVK 2.6.2 native (WSI SDL3) e SDL3, em `build/host/prefix` via `tools/build-dxvk-host.sh`.
- lavapipe (`/opt/lavapipe/lvp_icd.json`) e Xvfb.

**Spec:** `docs/superpowers/specs/2026-12-30-dmc3-hd-android-recomp-design.md` (M1). Este plano é a segunda metade do M1. O portão final do M1, o logo da Capcom, precisa dos arquivos de dados do jogo, que este container não tem. Ver "Depois deste plano".

## Global Constraints

- Nenhum arquivo do jogo (exe, dados, saves) nem C traduzido entra no git. O código gerado da ponte vem só de headers MIT/LGPL do DXVK e vai para `build/bridge/`, fora do git.
- Nada de fallback silencioso. Um método de interface sem tradução suportada, um IID desconhecido ou um struct com layout divergente não convertido devem dar `FATAL` e exit 3.
- Tudo compila também para aarch64 (`tools/test-aarch64-compile.sh` cobre os arquivos novos).
- GPL-3.0 nos arquivos novos do projeto.

## Review Focus

1. **Struct com `WCHAR`.** No Windows `WCHAR` tem 2 bytes; no DXVK native tem 4. `IDXGIAdapter::GetDesc`, `GetDesc1` e `IDXGIOutput::GetDesc` devem entregar ao guest o layout Win64, com UTF-16. → `bridge_adapter_desc_is_win64_layout` (Task 2).
2. **Array de interfaces.** `PSSetShaderResources(0, 2, [srvA, NULL])` e `OMSetRenderTargets` recebem arrays de proxies, com NULL no meio. Cada elemento deve ser desembrulhado e o NULL mantido. → `bridge_unwraps_interface_arrays` (Task 2).
3. **Identidade e contagem de referência.** O mesmo objeto do host, pedido duas vezes (`GetImmediateContext` duas vezes), deve dar o mesmo proxy. `Release` até 0 libera o proxy, e um objeto novo no mesmo endereço recebe um proxy novo. → `bridge_proxy_identity_and_release` (Task 2).
4. **Float por valor no ABI Win64.** `ClearDepthStencilView(dsv, flags, 1.0f, 0)` tem o float na 3ª posição, em xmm3 depois de `this`. O host deve receber 1.0. → `bridge_float_arg_from_xmm` (Task 2).
5. **Mensagens de janela vindas do SDL.** Fechar a janela deve chegar à WndProc do guest como `WM_CLOSE`, e redimensionar como `WM_SIZE` com o tamanho em `lParam`, nesta ordem, pela fila de `PeekMessageW`/`DispatchMessageW`. → `user32_sdl_close_and_size_reach_wndproc` (Task 3).

---

### Task 1: Gerador da ponte COM

**Files:**
- Create: `tools/gen_com_bridge.py`, `tools/test-gen-bridge.sh`
- Output (git-ignored): `build/bridge/com_bridge.c`, `build/bridge/com_bridge.h`

**Interfaces:**
- Produces:
  - `typedef struct BrIface { const char *name; const uint8_t iid[16]; int nmethods; uint64_t *guest_vtbl; } BrIface;`
  - `extern BrIface br_ifaces[]; extern const int br_nifaces;`
  - `const BrIface *br_iface_by_iid(const void *iid);`
  - `const BrIface *br_iface_by_name(const char *name);`
  - `void br_init(void);`: cria os thunks de todas as vtables.
  - Os thunks chamam `br_wrap(void *host, const BrIface *)`, `br_unwrap(uint64_t guest)`, `br_wrap_out(uint64_t guest_pp, void *host, const BrIface *)` e `br_wrap_riid(uint64_t guest_pp, const void *riid, void *host)`, todos da Task 2.

- [ ] **Step 1: Teste do gerador.** `tools/test-gen-bridge.sh` roda o gerador sobre `d3d11.h d3d11_1.h dxgi.h dxgi1_2.h` e verifica:
  - `ID3D11Device` tem 43 métodos, `ID3D11DeviceContext` tem 115 e `IDXGISwapChain` tem 18.
  - O IID de `ID3D11Device` é `db6f6ddb-ac77-4e88-8253-819df9bbf140`.
  - O C gerado compila com `cc -c` contra os headers do DXVK.
  - `grep` no código gerado acha `xmm[3]` em `ClearDepthStencilView`.
  - Nenhuma linha `UNSUPPORTED` aparece para as interfaces acima. Um método não suportado vira um thunk que dá `rt_fatal("bridge", "<Iface>::<Method> unsupported")`, e o gerador lista esses métodos numa linha `UNSUPPORTED`.

  Run: `tools/test-gen-bridge.sh`. Expected: FAIL (gerador não existe).
- [ ] **Step 2: Implementar o gerador.** Ele faz o parse de `typedef struct <I>Vtbl { ... } <I>Vtbl;` e de `DEFINE_GUID(IID_<I>, ...)`.

  Classificação dos parâmetros, pelo tipo declarado:

  | Parâmetro | O que o thunk faz |
  |---|---|
  | `I *` e `I *const` | unwrap |
  | `I **`, sem `const` | out: wrap depois da chamada |
  | `I *const *` junto de um contador `UINT NumX` anterior | array: cópia local desembrulhada |
  | `REFIID riid` seguido de `void **` | out por riid |
  | `FLOAT` ou `float` | xmm |
  | ponteiros para dados | passam direto (memória identidade) |
  | inteiros e enums | truncados ao tamanho |

  - **Structs listados em `CONVERT`:** `DXGI_ADAPTER_DESC`, `DXGI_ADAPTER_DESC1`, `DXGI_ADAPTER_DESC2`, `DXGI_OUTPUT_DESC`. Chamam `br_conv_<struct>_out(guest_ptr, host_struct*)` da Task 2.
  - **Retornos suportados:** `HRESULT`, `ULONG`, `UINT`, `BOOL`, `void`, ponteiro, `FLOAT` (em xmm0) e os enums.
  - **Struct por valor:** é `UNSUPPORTED`.
  - **Posição dos argumentos:** `this` é o arg 0 (rcx) e o arg `i` usa `HLE_ARG(c,i)` ou `HLE_FARG(c,i)` se `i<4`. Um float na pilha lê os 32 bits baixos do slot.
- [ ] **Step 3: Rodar o teste.** Run: `tools/test-gen-bridge.sh`. Expected: `PASS gen_bridge`.
- [ ] **Step 4: Commit** "tools: generator for the D3D11/DXGI COM bridge".

### Task 2: Runtime da ponte (proxies, conversões, entrada no DXVK)

**Files:**
- Create: `runtime/gfx/bridge.c`, `runtime/gfx/bridge.h`, `runtime/gfx/d3d11_entry.c`, `runtime/tests/test_bridge.c`
- Modify: `runtime/CMakeLists.txt`: nova lib `rt_gfx` com `gfx/*.c` e `build/bridge/com_bridge.c`, ligada a `dxvk_d3d11`, `dxvk_dxgi` e `SDL3` de `build/host/prefix`, se existir. O teste `bridge` usa objetos host falsos, sem DXVK.

**Interfaces:**
- Consumes: Task 1 (`br_ifaces`, `br_init`), `rt_thunk_new`, `rt_call_guest`, `HLE_*`.
- Produces:
  - `uint64_t br_wrap(void *host, const BrIface *i)`: NULL dá 0. O mesmo `(host, i)` dá o mesmo proxy. O proxy tem 16 bytes alinhados, `{guest_vtbl, host}`.
  - `void *br_unwrap(uint64_t proxy)`: 0 dá NULL. Um ponteiro que não é proxy dá FATAL `bridge not a proxy`.
  - `Release` (vfunc 2) chama o host e, se o retorno é 0, tira o proxy do mapa e o libera.
  - Handlers `d3d11.dll!D3D11CreateDeviceAndSwapChain` e `dxgi.dll!CreateDXGIFactory`. Chamam o DXVK e substituem os `rt_hle_stop` do M1a. Registrados por `rt_register_gfx()`, chamada por `rt_register_all` se existir (símbolo fraco).

- [ ] **Step 1: Testes que falham**, em `test_bridge.c`. Um "host" falso em C implementa `ID3D11DeviceContext` e `IDXGIAdapter` com vtables C que gravam os argumentos recebidos. As chamadas saem do guest via `rt_call_guest` sobre a vtbl do proxy.
  - `bridge_float_arg_from_xmm`: `ClearDepthStencilView(dsv, 1, 1.0f, 7)` chega ao host com `Depth == 1.0f`, `Stencil == 7` e o `dsv` desembrulhado.
  - `bridge_unwraps_interface_arrays`: `PSSetShaderResources(0, 2, {pA, 0})` chega ao host como `{hostA, NULL}`.
  - `bridge_proxy_identity_and_release`: `br_wrap(h, I)` duas vezes dá o mesmo valor. Depois de um `Release` que devolve 0, `br_wrap(h, I)` dá um proxy novo.
  - `bridge_adapter_desc_is_win64_layout`: o host preenche `Description = L"lavapipe"` e `VendorId = 0x10005`. No buffer do guest, offset 0 tem UTF-16 `"lavapipe"`, offset 256 tem `VendorId` e o tamanho total do struct é 0x130.
  - `bridge_out_by_riid_wraps`: `QueryInterface(IID_IDXGIAdapter)` escreve um proxy cujo `br_unwrap` dá o objeto do host. Um IID desconhecido devolve `E_NOINTERFACE` e escreve 0. Isto é o comportamento COM, não um fallback.
  - `bridge_unknown_pointer_is_fatal`: `br_unwrap(0x1234)` sai com 3 e `FATAL bridge`.

  Run: `cmake --build build/host/rt && build/host/rt/test_bridge`. Expected: FAIL (não compila ou falha).
- [ ] **Step 2: Implementar `bridge.c`.**
  - Mapa `(host, iface)` → proxy sob mutex.
  - Verificação de proxy: a vtbl lida no proxy deve ser uma das `br_ifaces[].guest_vtbl`.
  - Conversores `DXGI_ADAPTER_DESC*` e `DXGI_OUTPUT_DESC`, com o layout Win64 escrito à mão e UTF-16 via `utf16.c`.
- [ ] **Step 3: Rodar os testes.** Run: `build/host/rt/test_bridge`. Expected: `6/6 passed`. `ctest` continua 100%.
- [ ] **Step 4: Implementar `d3d11_entry.c`.** `D3D11CreateDeviceAndSwapChain` tem 12 argumentos.
  - `pAdapter` é desembrulhado.
  - O `DXGI_SWAP_CHAIN_DESC` do guest é copiado. `OutputWindow` já é `SDL_Window*` (Task 3).
  - A chamada vai ao DXVK, e as saídas `ppSwapChain`, `ppDevice` e `ppImmediateContext` são embrulhadas com `IDXGISwapChain`, `ID3D11Device` e `ID3D11DeviceContext`.
  - `CreateDXGIFactory(riid, pp)` embrulha por riid.
  - Cada chamada loga `d3d11: ... -> hr`.
- [ ] **Step 5: Commit** "runtime: COM bridge from the Win64 guest to DXVK native".

### Task 3: USER32 sobre SDL3

**Files:**
- Create: `runtime/gfx/user32_sdl.c`, `runtime/tests/test_user32_sdl.c`
- Modify: `runtime/CMakeLists.txt` (o teste com `SDL_VIDEO_DRIVER=offscreen`).

**Interfaces:**
- Consumes: `rt_call_guest`, `rt_hle_register`. Substitui os handlers de `user32_headless.c` com o mesmo nome; a última registração vence.
- Produces:
  - `CreateWindowExW`: devolve `SDL_Window*` (flags `SDL_WINDOW_VULKAN`), com o título convertido de UTF-16 e tamanho `nWidth×nHeight` (o padrão é 1280×720 se `CW_USEDEFAULT`).
  - `PeekMessageW` e `DispatchMessageW`:
    - Esvaziam `SDL_PollEvent` numa fila de `MSG` Win64 (48 bytes: hwnd, message, wParam, lParam, time, pt, lPrivate).
    - A tradução é `SDL_EVENT_WINDOW_CLOSE_REQUESTED` → `WM_CLOSE`, `SDL_EVENT_WINDOW_RESIZED` → `WM_SIZE` (`lParam = h<<16|w`), foco → `WM_ACTIVATEAPP` e `SDL_EVENT_QUIT` → `WM_QUIT` (se `PostQuitMessage`).
    - `DispatchMessageW` chama a WndProc do guest com 4 argumentos.
  - `DefWindowProcW(WM_CLOSE)` chama `DestroyWindow`, que aqui vira o envio de `WM_DESTROY` à WndProc.
  - `GetMonitorInfoW` e `MonitorFromWindow` usam `SDL_GetDisplayForWindow` e os limites da tela.
  - `ShowCursor` usa `SDL_ShowCursor` e `SDL_HideCursor`.

- [ ] **Step 1: Testes que falham.** `user32_sdl_close_and_size_reach_wndproc`: registra uma WndProc do guest (uma sentinela de teste que grava as mensagens) e cria a janela. Depois injeta com `SDL_PushEvent` um `WINDOW_RESIZED 800×600` e um `CLOSE_REQUESTED`, e faz o laço `PeekMessageW`/`DispatchMessageW`. A WndProc deve receber `WM_SIZE` com `lParam == 600<<16|800`, e depois `WM_CLOSE`. `user32_sdl_hwnd_is_sdl_window`: `SDL_GetWindowID((SDL_Window*)hwnd) != 0`. Run: `build/host/rt/test_user32_sdl`. Expected: FAIL.
- [ ] **Step 2: Implementar `user32_sdl.c`.**
- [ ] **Step 3: Rodar os testes.** Run: `SDL_VIDEO_DRIVER=offscreen build/host/rt/test_user32_sdl`. Expected: `2/2 passed`.
- [ ] **Step 4: Commit** "runtime: USER32 window and message loop on SDL3".

### Task 4: Host integrado e portão M1b

**Files:**
- Modify: `host/CMakeLists.txt` (liga `rt_gfx`, rpath para `build/host/prefix/lib`), `tools/build-host.sh` (gera a ponte e constrói o DXVK se faltar), `tools/test-aarch64-compile.sh` (inclui `runtime/gfx/*.c` e `com_bridge.c`)
- Create: `tools/test-m1b.sh`, `docs/m1b-status.md`

- [ ] **Step 1: O portão**, `tools/test-m1b.sh`. Roda `xvfb-run -a -s "-screen 0 1280x720x24"` com `VK_ICD_FILENAMES=/opt/lavapipe/lvp_icd.json`, `RT_TRACE=1`, timeout de 120 s e `DMC3_EXIT_AFTER_PRESENTS=3`. O bridge chama `exit(0)` depois do 3º Present com essa variável. As checagens:
  - `d3d11_device_created`: a linha `d3d11: D3D11CreateDeviceAndSwapChain -> 0x0`.
  - `window_is_sdl`: a linha `user32: CreateWindowExW -> SDL window`.
  - `presents_3`: 3 linhas `IDXGISwapChain::Present`.
  - `no_fatal`.
  - `exit_0`.

  Run: `tools/test-m1b.sh`. Expected: FAIL (no começo).
- [ ] **Step 2: Laço de correção.** Cada FATAL ganha primeiro um teste unitário que o reproduz, depois a correção, e um commit `fix(<área>)`. Igual ao M1a.
- [ ] **Step 3: Rodar o portão.** Run: `tools/test-m1b.sh`. Expected: `PASS m1b_presents`. Também `ctest` 100%, `tools/test-import-coverage.sh` e `tools/test-aarch64-compile.sh` PASS.
- [ ] **Step 4: Commit** "host: window and D3D11 on DXVK, game reaches Present (M1b)". `docs/m1b-status.md` registra as interfaces e métodos chamados, com contagem, e o que o jogo faz sem os dados.

## Depois deste plano

O portão do M1 na spec é o logo da Capcom, e ele precisa da pasta de dados do jogo (`data/dmc3/...`). O container não tem esses arquivos, e eles não podem ir para o git. O caminho é o usuário ligar o PC pelo Remote Control (desktop app → Settings → Claude Code → Remote Control, com a pasta do jogo), ou rodar `dmc3_host` no próprio Linux/PC dele.
