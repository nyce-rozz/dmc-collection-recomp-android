#!/usr/bin/env bash
# Traduz o exe (se preciso) e compila build/host/dmc3/dmc3_host.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
[ -f "$root/build/lift/gen/recomp_dispatch.c" ] || "$root/tools/lift.sh"
[ -f "$root/build/host/prefix/lib/libSDL3.so" ] && [ -f "$root/build/host/prefix/lib/libdxvk_d3d11.so" ] || "$root/tools/build-dxvk-host.sh"
cmake -S "$root/host" -B "$root/build/host/dmc3" -G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=RelWithDebInfo >/dev/null
cmake --build "$root/build/host/dmc3" --target dmc3_host
echo "$root/build/host/dmc3/dmc3_host"
