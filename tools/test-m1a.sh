#!/usr/bin/env bash
# Portão do M1a: o exe traduzido roda a inicialização e para na criação do device D3D11 (saída 42).
set -uo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
[ -f "$root/game/work/dmc3_unpacked.exe" ] || { echo "SKIP (sem game/work/dmc3_unpacked.exe)"; exit 77; }
host="$root/build/host/dmc3/dmc3_host"
[ -x "$host" ] || { echo "FAIL (sem $host; rode tools/build-host.sh)"; exit 1; }
game="${DMC3_GAME_DIR:-$root/build/m1a-game}"; mkdir -p "$game"
log="$root/build/m1a-run"; mkdir -p "$log"
DMC3_HEADLESS=1 RT_TRACE=1 timeout 120 "$host" "$game" > "$log/stdout.txt" 2> "$log/stderr.txt"; code=$?
pass=0; total=5
[ $code = 42 ] && { echo "PASS exit_code_42"; pass=$((pass+1)); } || echo "FAIL exit_code_42 (saiu com $code)"
grep -Eq '^STOP (d3d11!D3D11CreateDeviceAndSwapChain|dxgi!CreateDXGIFactory)$' "$log/stdout.txt" && { echo "PASS stop_line"; pass=$((pass+1)); } || echo "FAIL stop_line"
grep -q '^HLE api-ms-win-crt-runtime-l1-1-0.dll!_initterm$' "$log/stderr.txt" && { echo "PASS crt_initterm_ran"; pass=$((pass+1)); } || echo "FAIL crt_initterm_ran"
grep -q '^HLE USER32.dll!RegisterClassExW$' "$log/stderr.txt" && grep -q '^HLE USER32.dll!CreateWindowExW$' "$log/stderr.txt" && { echo "PASS window_created"; pass=$((pass+1)); } || echo "FAIL window_created"
! grep -q '^FATAL' "$log/stderr.txt" && { echo "PASS no_fatal"; pass=$((pass+1)); } || { echo "FAIL no_fatal"; grep '^FATAL' "$log/stderr.txt" | head -3; }
echo "$pass/$total passed"
[ $pass = $total ] && echo "PASS m1a_reaches_d3d11"
[ $pass = $total ]
