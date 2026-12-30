#!/usr/bin/env bash
# Testes do triângulo D3D11 via DXVK native, em Xvfb + lavapipe.
set -uo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
bin="$root/build/host/tri/tri_host"
export VK_ICD_FILENAMES=/opt/lavapipe/lvp_icd.json
export LD_LIBRARY_PATH="$root/build/host/prefix/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export DXVK_LOG_LEVEL=warn
pass=0; total=0
run() { xvfb-run -a -s "-screen 0 1280x720x24" "$bin" "$@" 2>&1; }
t() { # nome, código esperado, linha esperada, args...
  local name=$1 code=$2 line=$3; shift 3; total=$((total+1))
  [ -x "$bin" ] || { echo "FAIL $name (sem binário $bin)"; return; }
  out="$(run "$@")"; rc=$?
  if [ "$rc" = "$code" ] && grep -qxF "$line" <<<"$out"; then echo "PASS $name"; pass=$((pass+1));
  else echo "FAIL $name (rc=$rc)"; echo "$out" | tail -8 | sed 's/^/    /'; fi
}
t tri_draws_red 0 "PIXEL 255,0,0,255" --frames 3
t tri_survives_resize 0 "PIXEL 255,0,0,255" --frames 30 --resize-at 10
t tri_skips_when_check_fails 1 "RESULT TRI_SKIPPED_REQS" --frames 3 --force-missing nullDescriptor
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
tf() { # nome, cond (shell), args...
  local name=$1 cond=$2; shift 2; total=$((total+1))
  out="$(run "$@")"; rc=$?
  if eval "$cond"; then echo "PASS $name"; pass=$((pass+1)); else echo "FAIL $name (rc=$rc)"; echo "$out" | tail -6 | sed 's/^/    /'; fi
}
tf tri_report_final 'grep -q "\"tri_result\":\"TRI_OK\"" "$tmp/a.json" && grep -q "\"tri_pixel\":\[255,0,0,255\]" "$tmp/a.json" && grep -q "\"dxvk_pass\":true" "$tmp/a.json"' --frames 3 --report "$tmp/a.json"
tf tri_report_survives_crash '[ "$rc" != 0 ] && grep -q "\"tri_result\":\"PENDING\"" "$tmp/b.json" && grep -q "\"device_name\":" "$tmp/b.json"' --frames 3 --report "$tmp/b.json" --crash-after-prerun
tf tri_writes_dxvk_log '[ -s "$tmp/logs/tri_host_d3d11.log" ]' --frames 3 --log-dir "$tmp/logs"
echo "$pass/$total passed"
[ "$pass" = "$total" ]
