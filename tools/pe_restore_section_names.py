#!/usr/bin/env python3
"""Restaura os nomes de seção de um PE a partir do original (mesmo RVA). GPL-3.0
Por quê: o Steamless rodando no Mono grava um 'U' no 6º byte dos nomes de 5 letras
(.text -> .textU), e o gerador do pcrecomp procura '.text' pelo nome.
Uso: pe_restore_section_names.py <original.exe> <alvo.exe>"""
import struct, sys

def sections(data):
    pe = struct.unpack_from('<I', data, 0x3c)[0]
    n = struct.unpack_from('<H', data, pe + 6)[0]
    opt = struct.unpack_from('<H', data, pe + 20)[0]
    off = pe + 24 + opt
    return [(off + 40 * i, data[off + 40 * i: off + 40 * i + 8], struct.unpack_from('<I', data, off + 40 * i + 12)[0]) for i in range(n)]

orig = open(sys.argv[1], 'rb').read()
tgt = bytearray(open(sys.argv[2], 'rb').read())
names = {rva: name for _, name, rva in sections(orig)}
fixed = 0
for off, name, rva in sections(bytes(tgt)):
    if rva in names and names[rva] != name:
        tgt[off:off + 8] = names[rva]; fixed += 1
open(sys.argv[2], 'wb').write(tgt)
print('nomes restaurados: %d' % fixed)
