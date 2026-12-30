#!/usr/bin/env bash
# Compila SDL3 e DXVK native (WSI SDL3) para o host Linux x86-64, em build/host/prefix.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
prefix="$root/build/host/prefix"
mkdir -p "$prefix"
if [ ! -f "$prefix/lib/libSDL3.so" ] && [ ! -f "$prefix/lib64/libSDL3.so" ]; then
  cmake -S "$root/third_party/SDL" -B "$root/build/host/sdl" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$prefix" -DCMAKE_INSTALL_LIBDIR=lib -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF >/dev/null
  cmake --build "$root/build/host/sdl" >/dev/null && cmake --install "$root/build/host/sdl" >/dev/null
fi
export PKG_CONFIG_PATH="$prefix/lib/pkgconfig"
if [ ! -d "$root/build/host/dxvk" ]; then
  meson setup "$root/build/host/dxvk" "$root/third_party/dxvk" --buildtype=release --prefix="$prefix" \
    --libdir=lib -Dbuild_id=false -Denable_d3d8=false -Denable_d3d9=false -Denable_d3d10=false \
    -Dnative_sdl3=enabled -Dnative_sdl2=disabled -Dnative_glfw=disabled >/dev/null
fi
ninja -C "$root/build/host/dxvk" install >/dev/null
ls "$prefix/lib" | grep -E 'dxvk|SDL3'
