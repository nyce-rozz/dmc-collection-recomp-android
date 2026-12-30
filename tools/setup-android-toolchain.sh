#!/usr/bin/env bash
# Instala (idempotente) o SDK/NDK Android e as ferramentas de host do projeto.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
SDK="${ANDROID_HOME:-$HOME/android-sdk}"
NDK_VER="28.0.13004108"
CMDLINE_ZIP="commandlinetools-linux-13114758_latest.zip"

if [ "$(id -u)" = 0 ] && command -v apt-get >/dev/null; then
  pkgs=(meson glslang-tools vkd3d-compiler xvfb file unzip)
  missing=(); for p in "${pkgs[@]}"; do dpkg -s "$p" >/dev/null 2>&1 || missing+=("$p"); done
  if [ ${#missing[@]} -gt 0 ]; then apt-get update -qq && apt-get install -y -qq "${missing[@]}"; fi
fi

if [ ! -x "$SDK/cmdline-tools/latest/bin/sdkmanager" ]; then
  mkdir -p "$SDK/cmdline-tools"; tmp="$(mktemp -d)"
  curl -fsSL "https://dl.google.com/android/repository/$CMDLINE_ZIP" -o "$tmp/c.zip"
  unzip -q "$tmp/c.zip" -d "$tmp" && rm -rf "$SDK/cmdline-tools/latest" && mv "$tmp/cmdline-tools" "$SDK/cmdline-tools/latest"
  rm -rf "$tmp"
fi
SM="$SDK/cmdline-tools/latest/bin/sdkmanager"
yes | "$SM" --sdk_root="$SDK" --licenses >/dev/null || true
"$SM" --sdk_root="$SDK" --install "ndk;$NDK_VER" "platforms;android-35" "build-tools;35.0.0" "platform-tools" >/dev/null

cat > "$here/android-env.sh" <<ENV
export ANDROID_HOME="$SDK"
export ANDROID_SDK_ROOT="$SDK"
export ANDROID_NDK_HOME="$SDK/ndk/$NDK_VER"
export NDK_TOOLCHAIN="\$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64"
export ANDROID_API=29
ENV
echo "android-env.sh escrito"
