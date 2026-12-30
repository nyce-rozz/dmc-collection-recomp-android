#!/usr/bin/env bash
# Gera build/out/DMC3-Diagnostico-arm64-v0.1.apk (natives + Gradle).
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
. "$root/tools/android-env.sh"
"$root/tools/build-android-natives.sh" >/dev/null
cd "$root/android/diag"
echo "sdk.dir=$ANDROID_HOME" > local.properties
/opt/gradle/bin/gradle --no-daemon -q assembleDebug
mkdir -p "$root/build/out"
cp app/build/outputs/apk/debug/app-debug.apk "$root/build/out/DMC3-Diagnostico-arm64-v0.1.apk"
echo "$root/build/out/DMC3-Diagnostico-arm64-v0.1.apk"
