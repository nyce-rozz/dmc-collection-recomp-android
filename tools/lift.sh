#!/usr/bin/env bash
# Traduz game/work/dmc3_unpacked.exe para C em build/lift/gen (ignorado pelo git).
# Usa uma cópia do pcrecomp (submódulo, MIT) com patches/pcrecomp/*.patch aplicados.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
exe="$root/game/work/dmc3_unpacked.exe"; src="$root/build/pcrecomp-src"; out="$root/build/lift"
[ -f "$exe" ] || { echo "sem $exe (rode tools/unpack-steamstub.sh)" >&2; exit 1; }
python3 -I -c "import capstone, pefile" 2>/dev/null || pip install -q capstone pefile
rm -rf "$src"; mkdir -p "$out"
cp -a "$root/third_party/pcrecomp" "$src"; rm -rf "$src/.git"
for p in "$root"/patches/pcrecomp/*.patch; do patch -s -p1 -d "$src" < "$p"; done
python3 -I "$src/tools/disasm/disasm64.py" "$exe" -o "$out/funcs.json" --funcs-txt "$out/funcs.txt"
rm -rf "$out/gen"
python3 -I "$src/tools/lift/generate64.py" "$exe" "$out/funcs.txt" "$out/gen" --split 400
echo "$out/gen"
