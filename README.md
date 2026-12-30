# dmc-collection-recomp-android

Recompilação estática do Devil May Cry 3 (Devil May Cry HD Collection, PC/Steam) para Android ARM64, com Direct3D 11 traduzido para Vulkan via DXVK native. Projeto de P&D, licença GPL-3.0.

**Nenhum arquivo do jogo está incluído.** Você precisa da sua própria cópia da Steam.

## Estado

- **M0 (atual):** APK de diagnóstico que testa se o driver Vulkan do aparelho atende o DXVK 2.6.2 e desenha um triângulo D3D11. Instruções em [`docs/m0-diagnostico.md`](docs/m0-diagnostico.md).
- Próximo: lift do `dmc3.exe` e primeiro frame no Linux.

Design: [`docs/superpowers/specs/`](docs/superpowers/specs/) · Planos: [`docs/superpowers/plans/`](docs/superpowers/plans/)

## Como compilar (Linux x86-64)

```sh
git clone --recursive https://github.com/nyce-rozz/dmc-collection-recomp-android.git
cd dmc-collection-recomp-android
tools/setup-android-toolchain.sh   # SDK/NDK Android + meson, glslang, xvfb
tools/build-dxvk-host.sh           # SDL3 + DXVK native no host (testes)
tools/build-apk.sh                 # gera build/out/DMC3-Diagnostico-arm64-v0.1.apk
```

Testes: `diag/vkreport` (ctest), `diag/tri/test_tri.sh`, `tools/test-android-libs.sh`, `tools/test-apk.sh`.
