#!/usr/bin/env bash
# O runtime e o C traduzido compilam para Android ARM64 (sem asm x86, sem APIs só da glibc).
set -uo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
gen="$root/build/lift/gen"
[ -f "$gen/recomp_dispatch.h" ] || { echo "SKIP (sem lift; rode tools/lift.sh)"; exit 77; }
. "$root/tools/android-env.sh" 2>/dev/null || { echo "SKIP (sem NDK; rode tools/setup-android-toolchain.sh)"; exit 77; }
cc="$NDK_TOOLCHAIN/bin/aarch64-linux-android${ANDROID_API}-clang"
out="$root/build/aarch64-check"; rm -rf "$out"; mkdir -p "$out"
dx="$root/third_party/dxvk/include/native"
inc="-I$root/runtime/core -I$root/runtime/hle -I$root/runtime/gfx -I$root/build/bridge -I$root/third_party/SDL/include -I$root/build/pcrecomp-src/runtime/recomp64_cpu -I$gen"
cxxinc="-I$root/runtime/gfx -I$dx/windows -I$dx/directx -I$dx"
fail=0; n=0
last="$(ls "$gen"/recomp_funcs_*.c | tail -1)"
[ -f "$root/build/bridge/com_bridge.c" ] || python3 -I "$root/tools/gen_com_bridge.py" "$root/build/bridge" > /dev/null
for f in "$root"/runtime/core/*.c "$root"/runtime/hle/*.c "$root"/runtime/gfx/*.c "$root/build/bridge/com_bridge.c" "$gen/recomp_funcs_0000.c" "$gen/recomp_funcs_0027.c" "$last" "$gen/recomp_dispatch.c"; do
    n=$((n+1))
    extra=""; case "$f" in "$gen"/*) extra="-include rt.h -w";; esac
    if ! $cc -std=c11 -O1 -c -DRECOMP_HOST_HOOKS $inc $extra "$f" -o "$out/$(basename "$f").o" 2> "$out/$(basename "$f").err"; then
        echo "FAIL $(basename "$f")"; head -3 "$out/$(basename "$f").err"; fail=$((fail+1))
    fi
done
for f in "$root"/runtime/gfx/*.cpp "$root/build/bridge/com_bridge_host.cpp"; do
    n=$((n+1))
    if ! "${cc}++" -std=c++17 -O1 -c -w $cxxinc "$f" -o "$out/$(basename "$f").o" 2> "$out/$(basename "$f").err"; then
        echo "FAIL $(basename "$f")"; head -3 "$out/$(basename "$f").err"; fail=$((fail+1))
    fi
done
echo "$((n-fail))/$n compiled for aarch64"
[ $fail = 0 ] && echo "PASS aarch64_compile"
[ $fail = 0 ]
