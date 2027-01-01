#!/usr/bin/env python3
"""Gera um PE32+ sintético mínimo para testar o loader, mais um .h com os valores esperados. GPL-3.0
.text (16 bytes), .data (BSS no fim, IAT de 2 DLLs/3 funções, TLS com 1 callback), .reloc (DIR64).
Uso: make_test_pe.py <saida.exe> <saida.h> [n_callbacks_tls]"""
import struct, sys

BASE = 0x140000000
TEXT, DATA, RELOC = 0x1000, 0x2000, 0x3000
TEXT_BYTES = bytes(range(0xA0, 0xB0))
CB_RVA = TEXT + 0x8
IMPORTS = [('ALPHA.dll', ['FuncA1', 'FuncA2']), ('beta.DLL', ['FuncB1'])]

NCB = int(sys.argv[3]) if len(sys.argv) > 3 else 1
data = bytearray(0x400)
def q(off, v): struct.pack_into('<Q', data, off, v)
def d(off, v): struct.pack_into('<I', data, off, v)
relocs = []                                  # offsets (RVA) that hold an absolute VA

q(0x000, BASE + TEXT); relocs.append(DATA + 0x000)
# imports
desc, ilt, iat, hn, names = 0x010, 0x050, 0x080, 0x0B0, 0x100
slots = []
for i, (dll, funcs) in enumerate(IMPORTS):
    d(names, 0) ; data[names:names + len(dll)] = dll.encode()
    ilt0, iat0 = ilt, iat
    for f in funcs:
        struct.pack_into('<H', data, hn, 0); data[hn + 2:hn + 2 + len(f)] = f.encode()
        q(ilt, DATA + hn); q(iat, DATA + hn)
        slots.append((DATA + iat, dll, f))
        hn += (2 + len(f) + 1 + 1) & ~1; ilt += 8; iat += 8
    ilt += 8; iat += 8                       # terminadores
    struct.pack_into('<IIIII', data, desc + 20 * i, DATA + ilt0, 0, 0, DATA + names, DATA + iat0)
    names += 0x20
# TLS: directory at 0x140, callbacks at 0x170, index at 0x180, raw data at 0x190..0x1A0
CBS = 0x170 if NCB == 1 else 0x200          # lista de callbacks (terminada em 0)
struct.pack_into('<QQQQII', data, 0x140, BASE + DATA + 0x190, BASE + DATA + 0x1A0,
                 BASE + DATA + 0x180, BASE + DATA + CBS, 0x10, 0)
relocs += [DATA + 0x140, DATA + 0x148, DATA + 0x150, DATA + 0x158]
for k in range(NCB):
    q(CBS + 8 * k, BASE + CB_RVA); relocs.append(DATA + CBS + 8 * k)
data[0x190:0x1A0] = b'TLS-TEMPLATE-16B'

blk = b''.join(struct.pack('<H', (10 << 12) | (r - DATA)) for r in relocs)
if len(blk) % 4: blk += b'\0\0'
reloc = struct.pack('<II', DATA, 8 + len(blk)) + blk

def section(name, vsize, rva, raw, ptr, ch):
    return struct.pack('<8sIIIIIIHHI', name, vsize, rva, raw, ptr, 0, 0, 0, 0, ch)

dirs = [(0, 0)] * 16
dirs[1] = (DATA + 0x010, 20 * (len(IMPORTS) + 1))
dirs[5] = (RELOC, len(reloc))
dirs[9] = (DATA + 0x140, 40)
dirs[12] = (DATA + 0x080, 0x28)
opt = struct.pack('<HBBIIIIIQIIHHHHHHIIIIHHQQQQII', 0x20B, 14, 0, 0x200, 0x400, 0, TEXT, TEXT, BASE,
                  0x1000, 0x200, 6, 0, 0, 0, 6, 0, 0, 0x4000, 0x400, 0, 3, 0x8160,
                  0x100000, 0x1000, 0x100000, 0x1000, 0, 16)
opt += b''.join(struct.pack('<II', *x) for x in dirs)
coff = struct.pack('<HHIIIHH', 0x8664, 3, 0, 0, 0, len(opt), 0x22)
hdr = bytearray(0x400)
hdr[0:2] = b'MZ'; struct.pack_into('<I', hdr, 0x3C, 0x80)
h = b'PE\0\0' + coff + opt
h += section(b'.text', len(TEXT_BYTES), TEXT, 0x200, 0x400, 0x60000020)
h += section(b'.data', 0x500, DATA, 0x400, 0x600, 0xC0000040)
h += section(b'.reloc', len(reloc), RELOC, 0x200, 0xA00, 0x42000040)
hdr[0x80:0x80 + len(h)] = h
img = bytes(hdr) + TEXT_BYTES.ljust(0x200, b'\0') + bytes(data) + reloc.ljust(0x200, b'\0')
assert len(reloc) <= 0x200
open(sys.argv[1], 'wb').write(img)

with open(sys.argv[2], 'w') as f:
    f.write('/* gerado por make_test_pe.py */\n#define TEST_PE_PATH "%s"\n' % sys.argv[1])
    f.write('#define TEST_PE_BASE 0x%Xull\n#define TEST_PE_SIZE 0x4000u\n' % BASE)
    f.write('#define TEST_PE_TEXT_RVA 0x%X\n#define TEST_PE_DATA_RVA 0x%X\n' % (TEXT, DATA))
    f.write('#define TEST_PE_RELOC_TARGET_RVA 0x%X\n#define TEST_PE_TLS_CB_RVA 0x%X\n' % (DATA, CB_RVA))
    f.write('#define TEST_PE_TLS_INDEX_RVA 0x%X\n#define TEST_PE_TLS_RAW_RVA 0x%X\n' % (DATA + 0x180, DATA + 0x190))
    f.write('static const unsigned char test_pe_text[16] = {%s};\n' % ','.join(str(b) for b in TEXT_BYTES))
    f.write('#define TEST_PE_NIMPORTS %d\n' % len(slots))
    f.write('static const hle_import_t test_pe_imports[] = {\n%s};\n' %
            ''.join('    { 0x%Xull, "%s", "%s" },\n' % (BASE + s, dll, fn) for s, dll, fn in slots))
