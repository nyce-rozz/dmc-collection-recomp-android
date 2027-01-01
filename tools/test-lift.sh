#!/usr/bin/env bash
# Roda o lift completo e confere: 0 erros, catálogo cheio, bswap/int 0x29 traduzidos, hooks de gs.
set -uo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
exe="$root/game/work/dmc3_unpacked.exe"; gen="$root/build/lift/gen"
[ -f "$exe" ] || { echo "SKIP (sem $exe; rode tools/unpack-steamstub.sh)"; exit 77; }
[ -x "$root/tools/lift.sh" ] || { echo "FAIL (sem tools/lift.sh)"; echo "0/6 passed"; exit 1; }
"$root/tools/lift.sh" > "$root/build/lift/lift.log" 2>&1 || { echo "FAIL lift.sh (ver build/lift/lift.log)"; tail -5 "$root/build/lift/lift.log"; exit 1; }
meta="$gen/recomp_meta.json"; pass=0; total=9
cnt() { cat "$gen"/*.c | grep -c "$1"; }
v() { python3 -I -c "import json,sys; print(json.load(open(sys.argv[1]))[sys.argv[2]])" "$meta" "$1"; }
[ "$(v lift_errors)" = 0 ] && { echo "PASS lift_errors_zero"; pass=$((pass+1)); } || echo "FAIL lift_errors_zero ($(v lift_errors))"
[ "$(v functions)" -ge 21000 ] && { echo "PASS catalog_full"; pass=$((pass+1)); } || echo "FAIL catalog_full ($(v functions))"
n=$(cnt 'RECOMP_TODO([^)]*"bswap'); [ "$n" = 0 ] && { echo "PASS bswap_lifted"; pass=$((pass+1)); } || echo "FAIL bswap_lifted ($n TODO)"
n=$(cnt 'RECOMP_TODO([^)]*"int 0x29'); [ "$n" = 0 ] && { echo "PASS int29_lifted"; pass=$((pass+1)); } || echo "FAIL int29_lifted ($n TODO)"
n=$(cnt 'rt_fastfail(c'); [ "$n" -ge 1 ] && { echo "PASS fastfail_emitted"; pass=$((pass+1)); } || echo "FAIL fastfail_emitted"
n=$(cnt 'rd_gs64'); [ "$n" -ge 1 ] && { echo "PASS gs_reads_present"; pass=$((pass+1)); } || echo "FAIL gs_reads_present"
grep -q "{ 0x140369FD0ull," "$gen/recomp_dispatch.c" && { echo "PASS lea_tail_thunk_catalogued"; pass=$((pass+1)); } || echo "FAIL lea_tail_thunk_catalogued (destrutor atexit 0x140369FD0: lea; jmp)"
grep -q "{ 0x140369C80ull," "$gen/recomp_dispatch.c" && { echo "PASS long_first_insns_catalogued"; pass=$((pass+1)); } || echo "FAIL long_first_insns_catalogued (0x140369C80: 3 instruções em 18 bytes)"
# switch do MSVC com limite num registrador de 8 bits (cmp al, 0x28; ja): o braço 0x14007D6D4 vira rótulo local
n=$(cnt 'case 0x14007D6D4ull: goto L_'); [ "$n" -ge 1 ] && { echo "PASS byte_bound_switch_arms"; pass=$((pass+1)); } || echo "FAIL byte_bound_switch_arms (0x14007D6D4 fora da função 0x14007D6A0)"
echo "$pass/$total passed"; [ $pass = $total ]
