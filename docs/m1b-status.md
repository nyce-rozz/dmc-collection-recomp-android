# M1b — estado: janela SDL3, D3D11 no DXVK, o jogo chega ao laço de frames
Resultado de `tools/test-m1b.sh` (Linux x86-64, Xvfb + lavapipe, **sem os arquivos de dados do jogo**): **5/5, `PASS m1b_presents`**.
O dmc3.exe traduzido cria a janela (um `SDL_Window` de verdade), a fábrica DXGI, o device D3D11 e a swapchain no DXVK native 2.6.2 (feature level 11_0, `0xb000`). Ele entra no laço de frames e chama `IDXGISwapChain::Present` três vezes, todas com `S_OK`. O portão sai com código 0 depois do 3º Present (`DMC3_EXIT_AFTER_PRESENTS=3`).
## Chamadas pela ponte COM, até o 3º Present
46 métodos distintos, em 8 interfaces.
| Interface | Chamadas |
|---|---|
| `ID3D11Device` | 2274 |
| `ID3D11DeviceContext` | 147 |
| `ID3D11PixelShader` | 38 |
| `ID3D11VertexShader` | 29 |
| `IDXGISwapChain` | 6 |
| `IDXGIFactory` | 4 |
| `IDXGIOutput` | 3 |
| `IDXGIAdapter` | 2 |

| Método | Chamadas |
|---|---|
| `ID3D11Device::CreateTexture2D` | 1061 |
| `ID3D11Device::CreateShaderResourceView` | 1061 |
| `ID3D11Device::CreatePixelShader` | 39 |
| `ID3D11PixelShader::SetPrivateData` | 38 |
| `ID3D11Device::CreateVertexShader` | 30 |
| `ID3D11VertexShader::SetPrivateData` | 29 |
| `ID3D11Device::CreateRenderTargetView` | 28 |
| `ID3D11Device::CreateBuffer` | 24 |
| `ID3D11Device::CreateInputLayout` | 17 |
| `ID3D11DeviceContext::PSSetShaderResources` | 16 |
| `ID3D11DeviceContext::OMSetRenderTargets` | 16 |
| `ID3D11DeviceContext::RSSetViewports` | 16 |
| `ID3D11DeviceContext::ClearRenderTargetView` | 12 |
| `ID3D11DeviceContext::Map` | 10 |
| `ID3D11DeviceContext::Unmap` | 10 |
| `ID3D11DeviceContext::PSSetSamplers` | 8 |
| `ID3D11DeviceContext::Draw` | 8 |
| `ID3D11DeviceContext::IASetVertexBuffers` | 8 |
| `ID3D11DeviceContext::IASetPrimitiveTopology` | 8 |
| `ID3D11DeviceContext::OMSetBlendState` | 8 |
| `ID3D11DeviceContext::CopyResource` | 8 |
| `ID3D11DeviceContext::PSSetShader` | 7 |
| `ID3D11Device::CreateDepthStencilView` | 4 |
| `IDXGISwapChain::Present` | 3 |
| `ID3D11DeviceContext::ClearDepthStencilView` | 3 |
| `ID3D11Device::CreateBlendState` | 3 |
| `ID3D11Device::CreateSamplerState` | 3 |
| `IDXGIOutput::GetDisplayModeList` | 2 |
| `IDXGIFactory::Release` | 2 |
| `ID3D11DeviceContext::VSSetShader` | 2 |
| `ID3D11DeviceContext::IASetInputLayout` | 2 |
| `ID3D11Device::CreateDepthStencilState` | 2 |
| `ID3D11Device::CreateRasterizerState` | 2 |
| `IDXGIOutput::Release` | 1 |
| `IDXGIAdapter::Release` | 1 |
| `IDXGIAdapter::EnumOutputs` | 1 |
| `IDXGISwapChain::GetParent` | 1 |
| `IDXGISwapChain::GetBuffer` | 1 |
| `IDXGISwapChain::SetFullscreenState` | 1 |
| `IDXGIFactory::EnumAdapters` | 1 |
| `IDXGIFactory::MakeWindowAssociation` | 1 |
| `ID3D11DeviceContext::QueryInterface` | 1 |
| `ID3D11DeviceContext::VSSetConstantBuffers` | 1 |
| `ID3D11DeviceContext::PSSetConstantBuffers` | 1 |
| `ID3D11DeviceContext::OMSetDepthStencilState` | 1 |
| `ID3D11DeviceContext::RSSetState` | 1 |

## O que o jogo diz sem os dados

```
[guest] SteamAPI_Init() SUCESS
[guest] Steam user is logged in
[guest] File Not Exist!
[guest] Write failed!
[guest] Save failed!
```

Sem `data/dmc3/...` os frames não têm o que desenhar. O logo da Capcom, que é o portão final do M1 na spec, precisa da pasta do jogo.

## Corrigido no caminho

- **Lifter (patch 0005):** o canonicalizador de registradores do pcrecomp não juntava `al` com `eax`/`rax`. Um `switch` sobre um `char` (`movsx rax, byte; cmp al, N; ja`) perdia o limite e a tabela inteira. O primeiro braço alcançado virava "dispatch miss" em 0x14007D6D4.
- **WSI:** o runtime define `DXVK_WSI_DRIVER=SDL3`, sem depender do ambiente.

## Avisos do DXVK (não fatais)

- `D3D11DXGIDevice::QueryInterface: Unknown interface query`: o jogo pede uma interface que o DXVK não tem, e recebe `E_NOINTERFACE`. É o comportamento COM normal.
- `Found monitors not associated with any adapter`: é o Xvfb.

## O que o M2 herda

- O teclado e o controle não passam pela fila de mensagens (o XInput continua devolvendo "sem controle").
- 23 métodos COM são `UNSUPPORTED` e dão FATAL se chamados (ver `tools/gen_com_bridge.py`). Nenhum foi chamado até aqui.
