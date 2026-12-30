#!/usr/bin/env bash
# Confere as .so Android: arquitetura, dependências permitidas, nenhum símbolo glibc.
set -uo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
dir="$root/build/android/jniLibs/arm64-v8a"
. "$root/tools/android-env.sh"
RE="$NDK_TOOLCHAIN/bin/llvm-readelf"; NM="$NDK_TOOLCHAIN/bin/llvm-nm"
expect="libSDL3.so libdxvk_d3d11.so libdxvk_dxgi.so libmain.so libc++_shared.so"
allowed="libc.so libm.so libdl.so liblog.so libandroid.so libvulkan.so libc++_shared.so libSDL3.so libdxvk_d3d11.so libdxvk_dxgi.so libOpenSLES.so libaaudio.so libGLESv2.so libEGL.so libGLESv1_CM.so"
pass=0; total=4
ok=1; for f in $expect; do
  [ -f "$dir/$f" ] || { echo "  ausente: $f"; ok=0; continue; }
  "$RE" -h "$dir/$f" | grep -q 'Machine:.*AArch64' || { echo "  não é AArch64: $f"; ok=0; }
done
[ $ok = 1 ] && { echo "PASS android_libs_are_aarch64"; pass=$((pass+1)); } || echo "FAIL android_libs_are_aarch64"
ok=1; [ -d "$dir" ] || ok=0
for f in "$dir"/*.so; do [ -f "$f" ] || continue
  for n in $("$RE" -d "$f" | sed -n 's/.*Shared library: \[\(.*\)\]/\1/p'); do
    grep -qw -- "$n" <<<"$allowed" || { echo "  $(basename "$f") depende de $n (não permitido)"; ok=0; }
  done
done
[ $ok = 1 ] && { echo "PASS android_libs_needed_whitelist"; pass=$((pass+1)); } || echo "FAIL android_libs_needed_whitelist"
ok=1; [ -d "$dir" ] || ok=0
for f in "$dir"/*.so; do [ -f "$f" ] || continue
  if "$NM" -D --undefined-only "$f" | grep -q '@GLIBC_'; then echo "  símbolo glibc em $(basename "$f")"; ok=0; fi
done
[ $ok = 1 ] && { echo "PASS android_libs_no_glibc_symbols"; pass=$((pass+1)); } || echo "FAIL android_libs_no_glibc_symbols"
# O DXVK abre o SDL3 via dlopen: no Android o nome é libSDL3.so (sem .so.0)
if [ -d "$dir" ] && cat "$dir"/libdxvk_*.so 2>/dev/null | strings -a | grep -x 'libSDL3.so' >/dev/null; then echo "PASS android_dxvk_loads_sdl3_by_android_name"; pass=$((pass+1));
else echo "FAIL android_dxvk_loads_sdl3_by_android_name"; fi
echo "$pass/$total passed"; [ $pass = $total ]
