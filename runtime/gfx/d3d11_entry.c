/* d3d11.dll e dxgi.dll: entradas que chamam o DXVK native e embrulham o que sai. Hand-written. GPL-3.0 */
#include <stdio.h>
#include <stdlib.h>
#include "hle_all.h"
#include "bridge.h"

int32_t D3D11CreateDeviceAndSwapChain(void *adapter, int driver_type, void *software, uint32_t flags,
                                      const int *levels, uint32_t nlevels, uint32_t sdk, const void *desc,
                                      void **swap, void **device, int *level, void **context);
int32_t CreateDXGIFactory(const void *riid, void **factory);

/* O DXGI_SWAP_CHAIN_DESC tem o mesmo layout no Win64 e no host (sem WCHAR, mesmo alinhamento), e o
 * OutputWindow já é o SDL_Window* (user32_sdl.c); passa direto. */
static void h_D3D11CreateDeviceAndSwapChain(CPU *c)
{
    void *o_swap = 0, *o_dev = 0, *o_ctx = 0;
    uint64_t g_swap = ARG(8), g_dev = ARG(9), g_level = ARG(10), g_ctx = ARG(11);
    int32_t hr = D3D11CreateDeviceAndSwapChain(br_unwrap(ARG(0)), (int)(uint32_t)ARG(1), (void *)(uintptr_t)ARG(2),
                                               (uint32_t)ARG(3), (const int *)(uintptr_t)ARG(4), (uint32_t)ARG(5),
                                               (uint32_t)ARG(6), (const void *)(uintptr_t)ARG(7),
                                               g_swap ? &o_swap : NULL, g_dev ? &o_dev : NULL,
                                               (int *)(uintptr_t)g_level, g_ctx ? &o_ctx : NULL);
    if (g_swap) wr64(g_swap, br_wrap(o_swap, br_iface_by_name("IDXGISwapChain")));
    if (g_dev) wr64(g_dev, br_wrap(o_dev, br_iface_by_name("ID3D11Device")));
    if (g_ctx) wr64(g_ctx, br_wrap(o_ctx, br_iface_by_name("ID3D11DeviceContext")));
    fprintf(stderr, "d3d11: D3D11CreateDeviceAndSwapChain(driver %u, flags 0x%x, %u levels) -> 0x%x level 0x%x\n",
            (uint32_t)ARG(1), (uint32_t)ARG(3), (uint32_t)ARG(5), (uint32_t)hr, g_level ? rd32(g_level) : 0);
    RET((uint32_t)hr);
}

static void h_CreateDXGIFactory(CPU *c)
{
    void *o = 0;
    uint64_t riid = ARG(0), pp = ARG(1);
    int32_t hr = CreateDXGIFactory((const void *)(uintptr_t)riid, pp ? &o : NULL);
    if (pp) wr64(pp, br_wrap_riid((const void *)(uintptr_t)riid, o));
    fprintf(stderr, "dxgi: CreateDXGIFactory -> 0x%x\n", (uint32_t)hr);
    RET((uint32_t)hr);
}

void rt_register_d3d11(void)
{
    setenv("DXVK_WSI_DRIVER", "SDL3", 0);          /* a WSI do DXVK native é escolhida por variável */
    br_init_once();
    rt_hle_register("d3d11.dll", "D3D11CreateDeviceAndSwapChain", h_D3D11CreateDeviceAndSwapChain);
    rt_hle_register("dxgi.dll", "CreateDXGIFactory", h_CreateDXGIFactory);
}
