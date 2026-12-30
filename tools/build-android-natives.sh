#!/usr/bin/env bash
# Compila as libs nativas do APK de diagnóstico para Android arm64-v8a.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
. "$root/tools/android-env.sh"
B="$root/build/android"; prefix="$B/prefix"; out="$B/jniLibs/arm64-v8a"
mkdir -p "$prefix" "$out"
TC="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake"
CMK=(-G Ninja -DCMAKE_TOOLCHAIN_FILE="$TC" -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=$ANDROID_API
     -DANDROID_STL=c++_shared -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix" -DCMAKE_INSTALL_LIBDIR=lib
     -DCMAKE_FIND_ROOT_PATH="$prefix")

# 1) SDL3
if [ ! -f "$prefix/lib/libSDL3.so" ]; then
  cmake -S "$root/third_party/SDL" -B "$B/sdl" "${CMK[@]}" -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF >/dev/null
  cmake --build "$B/sdl" >/dev/null && cmake --install "$B/sdl" >/dev/null
fi

# 2) DXVK native (patches para bionic em patches/dxvk, se houver)
cross="$B/android-aarch64.meson-cross"
sed -e "s|@TC@|$NDK_TOOLCHAIN|g" -e "s|@API@|$ANDROID_API|g" -e "s|@PREFIX@|$prefix|g" \
  "$root/tools/android-aarch64.meson-cross" > "$cross"
src="$B/dxvk-src"
if [ ! -d "$src" ]; then
  cp -a "$root/third_party/dxvk" "$src"
  for p in "$root"/patches/dxvk/*.patch; do [ -f "$p" ] && patch -d "$src" -p1 < "$p"; done
fi
if [ ! -d "$B/dxvk" ]; then
  PKG_CONFIG_LIBDIR="$prefix/lib/pkgconfig" meson setup "$B/dxvk" "$src" --cross-file "$cross" \
    --buildtype=release --prefix="$prefix" --libdir=lib -Dbuild_id=false \
    -Denable_d3d8=false -Denable_d3d9=false -Denable_d3d10=false \
    -Dnative_sdl3=enabled -Dnative_sdl2=disabled -Dnative_glfw=disabled
fi
ninja -C "$B/dxvk" install >/dev/null

# 3) vkreport + tri + libmain
cmake -S "$root/diag/android-natives" -B "$B/natives" "${CMK[@]}" -DDXVK_PREFIX="$prefix" >/dev/null
cmake --build "$B/natives" >/dev/null

# 4) Coleta as .so (sem symlinks versionados) e remove símbolos de debug
STRIP="$NDK_TOOLCHAIN/bin/llvm-strip"
cp -L "$prefix/lib/libSDL3.so" "$out/"
for l in dxvk_d3d11 dxvk_dxgi; do cp -L "$prefix/lib/lib$l.so" "$out/lib$l.so"; done
cp "$B/natives/libmain.so" "$out/"
cp "$NDK_TOOLCHAIN/sysroot/usr/lib/aarch64-linux-android/libc++_shared.so" "$out/"
for f in "$out"/*.so; do "$STRIP" --strip-unneeded "$f"; done
ls -la "$out"
