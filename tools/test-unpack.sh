#!/usr/bin/env bash
# Confere o dmc3.exe sem SteamStub: build suportada, sem .bind, entry no código, CRT do MSVC.
set -uo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
orig="$root/game/original/dmc3.exe"; out="$root/game/work/dmc3_unpacked.exe"
ORIG_SHA=425d05bf1ea6531aca7633469b0d6c45af86b7fb05260b8b7eaa9329cf0ac805
UNPACKED_SHA=9cc8ecc1e2529bf68f31a1b76fce4c7aa8b98911ca0fe5c36ff7fff919579e8a
pass=0; total=4
[ "$(sha256sum "$orig" 2>/dev/null | cut -d' ' -f1)" = "$ORIG_SHA" ] && { echo "PASS original_is_supported_build"; pass=$((pass+1)); } || echo "FAIL original_is_supported_build (hash diferente: outra versão do jogo?)"
[ "$(sha256sum "$out" 2>/dev/null | cut -d' ' -f1)" = "$UNPACKED_SHA" ] && { echo "PASS unpacked_hash_matches"; pass=$((pass+1)); } || echo "FAIL unpacked_hash_matches"
chk="$(python3 -I - "$out" <<'PY' 2>&1
import sys, pefile
pe = pefile.PE(sys.argv[1])
names = [s.Name.split(b'\0')[0] for s in pe.sections]
ep = pe.OPTIONAL_HEADER.AddressOfEntryPoint
sec = next(s for s in pe.sections if s.VirtualAddress <= ep < s.VirtualAddress + s.Misc_VirtualSize)
print('nobind' if not any(n.startswith(b'.bind') for n in names) else 'bind')
print('epcode' if sec.VirtualAddress == 0x1000 else 'epother')
print('crt' if pe.get_data(ep, 4) == bytes.fromhex('4883ec28') else 'nocrt')
PY
)"
grep -qx nobind <<<"$chk" && { echo "PASS no_bind_section"; pass=$((pass+1)); } || echo "FAIL no_bind_section"
grep -qx epcode <<<"$chk" && grep -qx crt <<<"$chk" && { echo "PASS entry_is_msvc_crt_in_text"; pass=$((pass+1)); } || echo "FAIL entry_is_msvc_crt_in_text"
echo "$pass/$total passed"; [ $pass = $total ]
