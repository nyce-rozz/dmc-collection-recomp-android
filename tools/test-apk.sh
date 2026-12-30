#!/usr/bin/env bash
# Confere o APK de diagnóstico: libs nativas, badging/permissões, nenhum arquivo do jogo.
set -uo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
. "$root/tools/android-env.sh"
apk="$root/build/out/DMC3-Diagnostico-arm64-v0.1.apk"
AAPT2="$ANDROID_HOME/build-tools/35.0.0/aapt2"
pass=0; total=3
if [ ! -f "$apk" ]; then echo "FAIL (APK ausente: $apk)"; echo "0/$total passed"; exit 1; fi
list="$(unzip -l "$apk")"
ok=1; for f in libSDL3.so libdxvk_d3d11.so libdxvk_dxgi.so libmain.so libc++_shared.so; do
  grep -q "lib/arm64-v8a/$f\$" <<<"$list" || { echo "  falta lib/arm64-v8a/$f"; ok=0; }; done
other="$(grep -oE 'lib/[^/]+/' <<<"$list" | sort -u | grep -v 'lib/arm64-v8a/')"
[ -z "$other" ] || { echo "  outras ABIs: $other"; ok=0; }
[ $ok = 1 ] && { echo "PASS apk_has_natives"; pass=$((pass+1)); } || echo "FAIL apk_has_natives"
b="$("$AAPT2" dump badging "$apk" 2>&1)"; ok=1
grep -q "package: name='io.github.dmc3hdrecomp.diag'" <<<"$b" || { echo "  package errado"; ok=0; }
grep -q "minSdkVersion:'29'" <<<"$b" || { echo "  minSdk != 29"; ok=0; }
grep -q "targetSdkVersion:'35'" <<<"$b" || { echo "  targetSdk != 35"; ok=0; }
if grep -qE "uses-permission: name='android.permission.(WRITE|READ)_EXTERNAL_STORAGE'" <<<"$b"; then echo "  pede permissão de armazenamento"; ok=0; fi
[ $ok = 1 ] && { echo "PASS apk_badging"; pass=$((pass+1)); } || echo "FAIL apk_badging"
if grep -qiE '\.(exe|afs|arc|sav)$' <<<"$list"; then echo "FAIL apk_no_game_files"; else echo "PASS apk_no_game_files"; pass=$((pass+1)); fi
echo "$pass/$total passed"; [ $pass = $total ]
