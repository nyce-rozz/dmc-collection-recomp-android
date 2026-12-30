#!/usr/bin/env python3
"""Gera os shaders DXBC (SM 4.0) do triângulo de diagnóstico, montados à mão.

Por quê: o vkd3d-compiler do Ubuntu (1.2) não compila HLSL, e o fxc só roda no
Windows. Os shaders são mínimos (ver diag/tri/shaders/tri.hlsl), então montamos os
tokens SM4 aqui, com checksum DXBC válido. GPL-3.0.
Uso: gen_dxbc.py <saida.h> [--bin DIR]
"""
import struct, sys, os

# ---- MD5 do container DXBC (variação do MD5 com padding próprio) ----
_S = [7,12,17,22]*4 + [5,9,14,20]*4 + [4,11,16,23]*4 + [6,10,15,21]*4
import math
_K = [int(abs(math.sin(i + 1)) * 2**32) & 0xffffffff for i in range(64)]

def _rotl(x, c): return ((x << c) | (x >> (32 - c))) & 0xffffffff

def _transform(state, block):
    a, b, c, d = state
    M = struct.unpack('<16I', block)
    for i in range(64):
        if i < 16: f = (b & c) | (~b & d); g = i
        elif i < 32: f = (d & b) | (~d & c); g = (5*i + 1) % 16
        elif i < 48: f = b ^ c ^ d; g = (3*i + 5) % 16
        else: f = c ^ (b | (~d & 0xffffffff)); g = (7*i) % 16
        f = (f + a + _K[i] + M[g]) & 0xffffffff
        a, d, c = d, c, b
        b = (b + _rotl(f, _S[i])) & 0xffffffff
    return [(x + y) & 0xffffffff for x, y in zip(state, (a, b, c, d))]

def dxbc_checksum(data):
    state = [0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476]
    n = len(data); full = n - n % 64
    for off in range(0, full, 64): state = _transform(state, data[off:off+64])
    left = data[full:]; nbits = (n * 8) & 0xffffffff; part2 = ((nbits >> 2) | 1) & 0xffffffff
    if len(left) >= 56:
        state = _transform(state, (left + b'\x80').ljust(64, b'\0'))
        state = _transform(state, struct.pack('<I', nbits) + b'\0'*56 + struct.pack('<I', part2))
    else:
        blk = struct.pack('<I', nbits) + left + b'\x80'
        state = _transform(state, blk.ljust(60, b'\0') + struct.pack('<I', part2))
    return struct.pack('<4I', *state)

# ---- Assinaturas ISGN/OSGN ----
def signature(fourcc, elems):
    # elems: (nome, índice, system value, registro, mask, rwmask)
    head = struct.pack('<II', len(elems), 8)
    strings = b''; recs = []
    base = 8 + 24 * len(elems)
    for name, idx, sv, reg, mask, rw in elems:
        recs.append((base + len(strings), idx, sv, 3, reg, mask, rw))  # 3 = float32
        strings += name.encode() + b'\0'
    body = head + b''.join(struct.pack('<IIIIIBBxx', *r) for r in recs) + strings
    body = body.ljust((len(body) + 3) & ~3, b'\xab')
    return fourcc, body

def shdr(version, toks):
    words = [version, 2 + len(toks)] + toks
    return b'SHDR', struct.pack('<%dI' % len(words), *words)

def container(chunks):
    hdr_len = 32 + 4 * len(chunks)
    offs = []; payload = b''
    for cc, body in chunks:
        offs.append(hdr_len + len(payload))
        payload += cc + struct.pack('<I', len(body)) + body
    total = hdr_len + len(payload)
    rest = struct.pack('<III', 1, total, len(chunks)) + struct.pack('<%dI' % len(chunks), *offs) + payload
    return b'DXBC' + dxbc_checksum(rest) + rest

# ---- Tokens SM4 ----
ONE = 0x3F800000
O0_XYZW, O0_XY, O0_ZW = 0x001020F2, 0x00102032, 0x001020C2
V0_XY, V0_XYXX, IMM4 = 0x00101032, 0x00101046, 0x00004002
MOV, RET, DCL_INPUT, DCL_OUTPUT, DCL_OUTPUT_SIV = 0x36, 0x3E, 0x5F, 0x65, 0x67
def op(code, length): return (length << 24) | code

VS = container([
    signature(b'ISGN', [('POSITION', 0, 0, 0, 0x3, 0x3)]),
    signature(b'OSGN', [('SV_Position', 0, 1, 0, 0xF, 0x0)]),
    shdr(0x00010040, [
        op(DCL_INPUT, 3), V0_XY, 0,
        op(DCL_OUTPUT_SIV, 4), O0_XYZW, 0, 1,          # 1 = D3D_NAME_POSITION
        op(MOV, 5), O0_XY, 0, V0_XYXX, 0,
        op(MOV, 8), O0_ZW, 0, IMM4, 0, 0, 0, ONE,
        op(RET, 1)]),
])
PS = container([
    signature(b'ISGN', []),
    signature(b'OSGN', [('SV_Target', 0, 0, 0, 0xF, 0x0)]),
    shdr(0x00000040, [
        op(DCL_OUTPUT, 3), O0_XYZW, 0,
        op(MOV, 8), O0_XYZW, 0, IMM4, ONE, 0, 0, ONE,  # vermelho opaco
        op(RET, 1)]),
])

def c_array(name, data):
    lines = ', '.join('0x%02x' % b for b in data)
    return 'static const unsigned char %s[%d] = { %s };\n' % (name, len(data), lines)

if __name__ == '__main__':
    out = sys.argv[1]
    with open(out, 'w') as f:
        f.write('/* Gerado por tools/gen_dxbc.py. Não editar. */\n#pragma once\n')
        f.write(c_array('TRI_VS_DXBC', VS)); f.write(c_array('TRI_PS_DXBC', PS))
    if '--bin' in sys.argv:
        d = sys.argv[sys.argv.index('--bin') + 1]; os.makedirs(d, exist_ok=True)
        open(os.path.join(d, 'tri_vs.dxbc'), 'wb').write(VS); open(os.path.join(d, 'tri_ps.dxbc'), 'wb').write(PS)
