#!/usr/bin/env bash
# Portão M1b: o dmc3.exe traduzido abre uma janela SDL3, cria o device D3D11 no DXVK (lavapipe, Xvfb)
# e chama IDXGISwapChain::Present 3 vezes, sem FATAL. GPL-3.0
set -uo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
host="$root/build/host/dmc3/dmc3_host"; game="${DMC3_GAME_DIR:-$root/build/m1a-game}"
log="$root/build/m1b-run"; mkdir -p "$log" "$game"
export VK_ICD_FILENAMES=/opt/lavapipe/lvp_icd.json DXVK_LOG_LEVEL=warn DXVK_LOG_PATH="$log"
export DMC3_EXIT_AFTER_PRESENTS=3 DMC3_BRIDGE_STATS="$log/bridge-calls.txt"
RT_TRACE=1 timeout 180 xvfb-run -a -s "-screen 0 1280x720x24" "$host" "$game" > "$log/stdout.txt" 2> "$log/stderr.txt"; code=$?
cat "$log/stdout.txt" "$log/stderr.txt" > "$log/all.txt"   # xvfb-run junta o stderr do jogo no stdout
pass=0; total=0
t() { total=$((total+1)); if eval "$2"; then echo "PASS $1"; pass=$((pass+1)); else echo "FAIL $1"; fi; }
t window_is_sdl      'grep -q "^user32: CreateWindowExW -> SDL window" "$log/all.txt"'
t d3d11_device       'grep -q "^d3d11: D3D11CreateDeviceAndSwapChain.* -> 0x0 " "$log/all.txt"'
t presents_3         '[ "$(grep -c "^bridge: IDXGISwapChain::Present #" "$log/all.txt")" -ge 3 ]'
t no_fatal           '! grep -q "^FATAL" "$log/all.txt"'
t exit_0             '[ "$code" = 0 ]'
echo "exit code $code"; echo "$pass/$total passed"
[ "$pass" = "$total" ] && echo "PASS m1b_presents"
