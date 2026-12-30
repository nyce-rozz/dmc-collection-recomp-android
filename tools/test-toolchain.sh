#!/usr/bin/env bash
# Verifica se o toolchain Android está instalado e funciona.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
[ -f "$here/android-env.sh" ] || { echo "FAIL: tools/android-env.sh ausente (rode setup-android-toolchain.sh)"; exit 1; }
. "$here/android-env.sh"
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
echo 'int main(void){return 0;}' > "$tmp/t.c"
"$NDK_TOOLCHAIN/bin/aarch64-linux-android${ANDROID_API}-clang" "$tmp/t.c" -o "$tmp/t"
out="$(file "$tmp/t")"
echo "$out" | grep -q 'ARM aarch64' || { echo "FAIL: não é aarch64: $out"; exit 1; }
echo "$out" | grep -q '/system/bin/linker64' || { echo "FAIL: não é binário Android: $out"; exit 1; }
[ -f "$ANDROID_HOME/platforms/android-35/android.jar" ] || { echo "FAIL: android-35 ausente"; exit 1; }
[ -x "$ANDROID_HOME/build-tools/35.0.0/aapt2" ] || { echo "FAIL: build-tools 35.0.0 ausente"; exit 1; }
echo "OK toolchain"
