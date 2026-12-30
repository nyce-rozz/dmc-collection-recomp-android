#!/usr/bin/env bash
# Remove o SteamStub de uma CÓPIA do dmc3.exe com o Steamless (atom0s), compilado localmente com Mono.
# O Steamless é CC BY-NC-ND 4.0: não é copiado para este repositório; o script baixa e compila na hora.
# Uso: tools/unpack-steamstub.sh   (lê game/original/dmc3.exe, grava game/work/dmc3_unpacked.exe)
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
STEAMLESS_COMMIT=cd770bf9749d3e4f438d23ac643917ad1a804257
src="$root/build/steamless-src"; out="$root/build/steamless"
command -v mcs >/dev/null || { [ "$(id -u)" = 0 ] && apt-get install -y -qq mono-devel >/dev/null; }
if [ ! -d "$src/.git" ]; then
  git clone -q https://github.com/atom0s/Steamless "$src"
fi
git -C "$src" fetch -q --depth 1 origin "$STEAMLESS_COMMIT" 2>/dev/null || true
git -C "$src" checkout -q "$STEAMLESS_COMMIT"
if [ ! -f "$out/Steamless.CLI.exe" ]; then
  mkdir -p "$out/Plugins"; shopt -s globstar
  # Steamless.API sem os dois arquivos de interface WPF (o Mono não tem WPF; a CLI não usa)
  api=$(ls "$src"/Steamless.API/**/*.cs | grep -v -e ViewModelBase -e NavigatedEventArgs -e /obj/)
  mcs -nologo -target:library -out:"$out/Steamless.API.dll" -r:System.Xml -r:System.Core $api
  mcs -nologo -target:library -unsafe -out:"$out/Plugins/Steamless.Unpacker.Variant31.x64.dll" \
    -r:"$out/Steamless.API.dll" -r:System.Core -r:System.Security $(ls "$src"/Steamless.Unpacker.Variant31.x64/**/*.cs | grep -v /obj/)
  mcs -nologo -target:exe -out:"$out/Steamless.CLI.exe" -r:"$out/Steamless.API.dll" -r:System.Core \
    $(ls "$src"/Steamless.CLI/**/*.cs | grep -v /obj/)
fi
mkdir -p "$root/game/work"
tmp="$root/game/work/dmc3.exe"
cp "$root/game/original/dmc3.exe" "$tmp"; chmod u+w "$tmp"
# Sem --recalcchecksum: usa imagehlp.dll (só Windows) e o checksum do PE não importa para o lift.
(cd "$out" && mono Steamless.CLI.exe "$tmp")
mv -f "$tmp.unpacked.exe" "$root/game/work/dmc3_unpacked.exe"; rm -f "$tmp"
python3 -I "$root/tools/pe_restore_section_names.py" "$root/game/original/dmc3.exe" "$root/game/work/dmc3_unpacked.exe"
echo "$root/game/work/dmc3_unpacked.exe"
