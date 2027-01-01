#!/usr/bin/env python3
"""Gera a ponte COM entre o guest Win64 e o DXVK native. GPL-3.0

Lê as vtables C (`typedef struct IFooVtbl { ... } IFooVtbl;`) e os IIDs dos headers
mingw do DXVK. Para cada (interface, método) emite:
  - em com_bridge.c, um thunk `T_<I>_<M>(CPU*, ctx)` que lê os argumentos no ABI Win64,
    desembrulha/embrulha proxies, e chama o trampolim do host;
  - em com_bridge_host.cpp, o trampolim `br_host_<I>_<M>(a, f)`, que faz a chamada
    tipada em C++ (ABI nativo do host, x86-64 ou aarch64).
Um método cuja tradução não é suportada vira um thunk que dá FATAL, e sai numa linha
`UNSUPPORTED I::M (motivo)` no stdout.

Uso: gen_com_bridge.py <dir_saida>
"""
import os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
INC = os.path.join(ROOT, 'third_party', 'dxvk', 'include', 'native')
HEADERS = ['windows/unknwn.h', 'directx/dxgiformat.h', 'directx/dxgitype.h', 'directx/dxgicommon.h',
           'directx/d3dcommon.h', 'directx/dxgi.h', 'directx/dxgi1_2.h', 'directx/dxgi1_3.h',
           'directx/dxgi1_4.h', 'directx/dxgi1_5.h', 'directx/dxgi1_6.h', 'directx/d3d11.h',
           'directx/d3d11_1.h', 'directx/d3d11_2.h', 'directx/d3d11_3.h', 'directx/d3d11_4.h',
           'directx/d3d11sdklayers.h']
# Structs cujo layout diverge (WCHAR de 2 vs 4 bytes) e que têm conversor à mão (bridge_conv.cpp).
CONVERT = {'DXGI_ADAPTER_DESC', 'DXGI_ADAPTER_DESC1', 'DXGI_ADAPTER_DESC2', 'DXGI_OUTPUT_DESC'}
HOOKS = {}   # (I, M) -> função chamada depois com o HRESULT; Present em toda swapchain, ver hook_for
INT32 = {'UINT', 'INT', 'UINT8', 'UINT16', 'INT16', 'ULONG', 'LONG', 'BOOL', 'WINBOOL', 'HRESULT',
         'DWORD', 'USHORT', 'BYTE', 'UCHAR', 'WORD', 'int', 'unsigned int', 'char'}
INT64 = {'UINT64', 'INT64', 'SIZE_T', 'ULONGLONG', 'LONGLONG', 'HWND', 'HMONITOR',
         'HMODULE', 'HDC', 'UINT_PTR', 'ULONG_PTR', 'LPVOID'}
FLOATS = {'FLOAT', 'float'}
PTRS = {'LPSTR', 'LPCSTR', 'LPVOID', 'LPCVOID'}
SKIP = {('IDXGIDevice', 'CreateSurface')}   # saída em array com nome no singular
GUIDREF = {'REFIID', 'REFGUID', 'REFCLSID'}
WSTR = {'LPCWSTR', 'const WCHAR *', 'WCHAR const *', 'LPWSTR', 'WCHAR *'}


def read_all():
    text = {}
    for h in HEADERS:
        p = os.path.join(INC, h)
        if os.path.exists(p):
            text[h] = open(p, encoding='utf-8', errors='replace').read()
    return text


def parse(texts):
    ifaces, iids, enums, alias, divergent = {}, {}, set(), {}, set()
    global parents, declared
    order = []
    for t in texts.values():
        for m in re.finditer(r'DEFINE_GUID\(IID_(\w+),\s*([^)]*)\)', t):
            vals = [int(v.strip(), 16) for v in m.group(2).split(',')]
            b = list(vals[0].to_bytes(4, 'little')) + list(vals[1].to_bytes(2, 'little')) + \
                list(vals[2].to_bytes(2, 'little')) + vals[3:11]
            iids[m.group(1)] = b
        for m in re.finditer(r'__CRT_UUID_DECL\((\w+),\s*([^)]*)\)', t):
            if m.group(1) in iids: continue
            vals = [int(v.strip(), 16) for v in m.group(2).split(',')]
            iids[m.group(1)] = list(vals[0].to_bytes(4, 'little')) + list(vals[1].to_bytes(2, 'little')) + \
                list(vals[2].to_bytes(2, 'little')) + vals[3:11]
        enums |= set(re.findall(r'typedef\s+enum\s+\w*\s*\{[^}]*\}\s*(\w+)\s*;', t, re.S))
        for a, b in re.findall(r'typedef\s+(\w+)\s+(\w+)\s*;', t):
            alias[b] = a
        for body, name in re.findall(r'typedef\s+struct\s+\w*\s*\{([^}]*)\}\s*(\w+)\s*;', t, re.S):
            if re.search(r'\bWCHAR\b', body): divergent.add(name)
        for a, b in re.findall(r'\n(\w+)\s*:\s*public\s+(\w+)\s*\n', t):
            parents.setdefault(a, b)
        declared.update(re.findall(r'typedef struct (\w+)Vtbl\s*\{', t))
        for m in re.finditer(r'typedef struct (\w+)Vtbl\s*\{(.*?)\}\s*\1Vtbl;', t, re.S):
            name, body = m.group(1), m.group(2)
            if name in ifaces: continue
            meths = []
            for mm in re.finditer(r'([\w\s\*]+?)\s*\(STDMETHODCALLTYPE \*(\w+)\)\((.*?)\);', body, re.S):
                ret = ' '.join(mm.group(1).split())
                params = [' '.join(p.split()) for p in split_params(mm.group(3))]
                meths.append((ret, mm.group(2), params))
            ifaces[name] = meths
            order.append(name)
    for d in sorted(declared - set(ifaces)): print(f'MISSED {d}Vtbl')
    return ifaces, order, iids, enums, alias, divergent


parents, declared = {}, set()


def split_params(s):
    out, depth, cur = [], 0, ''
    for ch in s:
        if ch in '([': depth += 1
        if ch in ')]': depth -= 1
        if ch == ',' and depth == 0:
            out.append(cur); cur = ''
        else:
            cur += ch
    if cur.strip(): out.append(cur)
    return out


def split_decl(p):
    """'const FLOAT ColorRGBA[4]' -> ('const FLOAT *', 'ColorRGBA')."""
    arr = re.search(r'\[[^\]]*\]\s*$', p)
    if arr: p = p[:arr.start()].rstrip()
    m = re.match(r'(.*?)(\w+)$', p)
    typ, name = m.group(1).strip(), m.group(2)
    typ = re.sub(r'\s*\*\s*', ' *', typ).replace('* *', '**').strip()
    if arr: typ += ' *'
    return ' '.join(typ.split()), name


def base_of(typ):
    t = typ.replace('const', '').replace('*', ' ').split()
    return t[-1] if t else ''


def resolve(t, alias):
    seen = 0
    while t in alias and seen < 10:
        t = alias[t]; seen += 1
    return t


class Unsupported(Exception):
    pass


def classify(typ, name, ifaces, enums, alias, divergent):
    stars = typ.count('*')
    b = base_of(typ)
    if typ in WSTR or (b == 'WCHAR' and stars == 1):
        if 'const' in typ or typ.startswith('LPC'): return ('wstr',)
        raise Unsupported('WCHAR out buffer')
    if b in ifaces or b == 'IUnknown':
        if stars == 1: return ('iface_in', b)
        if stars == 2:
            if re.search(r'\*\s*const\s*\*', typ) or typ.startswith('const') and '*const' in typ.replace(' ', ''):
                return ('iface_in_array', b)
            return ('iface_out', b)
        raise Unsupported('interface ***')
    if b == 'void' and stars == 2: return ('void_out',)
    if stars >= 1:
        if resolve(b, alias) in divergent or b in divergent:
            if b in CONVERT and 'const' not in typ and stars == 1: return ('convert_out', b)
            raise Unsupported('divergent struct ' + b)
        return ('ptr',)
    if typ in GUIDREF: return ('guid',)
    if stars == 0 and (b == 'HANDLE' or resolve(b, alias) == 'HANDLE'):
        raise Unsupported('HANDLE by value: guest kernel32 handles are not DXVK handles')
    if typ in PTRS or resolve(b, alias) in PTRS: return ('ptr',)
    r = resolve(b, alias)
    if r in FLOATS or b in FLOATS: return ('float',)
    if r in INT32 or b in INT32 or r in enums or b in enums: return ('i32',)
    if r in INT64 or b in INT64: return ('i64',)
    raise Unsupported('by-value type ' + typ)


def ret_kind(ret, ifaces, enums, alias):
    if ret == 'void': return 'void'
    if '*' in ret:
        if base_of(ret) in ifaces: raise Unsupported('interface return')
        return 'u64'
    r = resolve(ret, alias)
    if ret == 'HANDLE' or r == 'HANDLE': raise Unsupported('HANDLE return: not a guest kernel32 handle')
    if r in FLOATS or ret in FLOATS: return 'float'
    if r in INT32 or ret in INT32 or r in enums or ret in enums: return 'u32'
    if r in INT64 or ret in INT64: return 'u64'
    raise Unsupported('return type ' + ret)


IDX = {}


def IREF(name):
    return f'&br_ifaces[{IDX[name]}]' if name in IDX else f'br_iface_by_name("{name}")'


def gen_method(I, ret, M, params, ifaces, enums, alias, divergent, mid):
    if (I, M) in SKIP: raise Unsupported('interface array out with a singular name')
    decl = [split_decl(p) for p in params]
    if '__ret' in [n for _, n in decl]: raise Unsupported('struct return')
    rk = ret_kind(ret, ifaces, enums, alias)
    kinds = [('this',)] + [classify(t, n, ifaces, enums, alias, divergent) for t, n in decl[1:]]
    names = [n for _, n in decl]
    nums = [i for i, n in enumerate(names) if re.match(r'p?Num[A-Z]', n)]

    def count_for(i):
        before = [j for j in nums if j < i]
        after = [j for j in nums if j > i]
        if before: return before[-1]
        if after: return after[0]
        return None

    N = len(params)
    c = [f'static void T_{I}_{M}(CPU *c, void *ctx)', '{', '    (void)ctx;',
         f'    uint64_t raw[{N}], a[{N}]; float f[{N}];', f'    br_calls[{mid}]++;']
    for i in range(N):
        if kinds[i][0] == 'float':
            c.append(f'    f[{i}] = {"c->xmm[%d].f32[0]" % i if i < 4 else "br_stack_float(c, %d)" % i}; raw[{i}] = 0;')
        else:
            c.append(f'    raw[{i}] = HLE_ARG(c, {i});')
        c.append(f'    a[{i}] = raw[{i}];' if kinds[i][0] != 'float' else f'    a[{i}] = 0;')
    c.append('    a[0] = (uint64_t)(uintptr_t)br_unwrap(raw[0]);')
    post = []
    cpp_args = []
    for i in range(1, N):
        k = kinds[i]; t, n = decl[i]
        if k[0] == 'iface_in':
            c.append(f'    a[{i}] = (uint64_t)(uintptr_t)br_unwrap(raw[{i}]);')
        elif k[0] == 'iface_out':
            if nums and n.endswith('s'):
                j = count_for(i)
                cnt = f'(uint32_t)raw[{j}]' if not names[j].startswith('p') else f'(raw[{j}] ? rd32(raw[{j}]) : 0)'
                c += [f'    uint32_t n{i} = {cnt};', f'    if (n{i} > 128) rt_fatal("bridge", "{I}::{M} count %u", n{i});',
                      f'    void *o{i}[128] = {{0}};', f'    a[{i}] = raw[{i}] ? (uint64_t)(uintptr_t)o{i} : 0;']
                post.append(f'    if (raw[{i}]) for (uint32_t k = 0; k < n{i}; k++) wr64(raw[{i}] + 8 * k, br_wrap(o{i}[k], {IREF(k[1])}));')
            else:
                c += [f'    void *o{i} = 0;', f'    a[{i}] = raw[{i}] ? (uint64_t)(uintptr_t)&o{i} : 0;']
                post.append(f'    if (raw[{i}]) wr64(raw[{i}], br_wrap(o{i}, {IREF(k[1])}));')
        elif k[0] == 'iface_in_array':
            j = count_for(i)
            if j is None: raise Unsupported('interface array without a count')
            cnt = f'(uint32_t)raw[{j}]' if not names[j].startswith('p') else f'(raw[{j}] ? rd32(raw[{j}]) : 0)'
            c += [f'    uint32_t n{i} = {cnt};', f'    void *v{i}[128];',
                  f'    if (n{i} == 0xFFFFFFFFu) a[{i}] = 0;   /* D3D11_KEEP_*: o array é ignorado */',
                  f'    else if (n{i} > 128) rt_fatal("bridge", "{I}::{M} count %u", n{i});',
                  f'    else if (raw[{i}]) {{ for (uint32_t k = 0; k < n{i}; k++) v{i}[k] = br_unwrap(rd64(raw[{i}] + 8 * k)); a[{i}] = (uint64_t)(uintptr_t)v{i}; }}']
        elif k[0] == 'void_out':
            if i == 0 or kinds[i - 1][0] != 'guid': raise Unsupported('void** without a REFIID')
            c += [f'    void *o{i} = 0;', f'    a[{i}] = raw[{i}] ? (uint64_t)(uintptr_t)&o{i} : 0;']
            post.append(f'    if (raw[{i}]) wr64(raw[{i}], br_wrap_riid((const void *)(uintptr_t)raw[{i-1}], o{i}));')
        elif k[0] == 'i32':
            c.append(f'    a[{i}] = (uint32_t)raw[{i}];')
        elif k[0] == 'wstr':
            c.append(f'    a[{i}] = (uint64_t)(uintptr_t)br_wstr_in(raw[{i}]);')
            post.append(f'    free((void *)(uintptr_t)a[{i}]);')
        # ptr, i64, guid, float, convert_out: passam como estão
        cpp_args.append(cpp_arg(i, k, t))
    if M == 'Release' and len(params) == 1:
        # Sob o lock da ponte: um objeto novo no mesmo endereço não pode receber o proxy que este Release libera.
        c.append(f'    br_lock(); uint64_t r = br_host_{I}_{M}(a, f); br_after_release_locked(raw[0], (uint32_t)r); br_unlock();')
    else:
        c.append(f'    uint64_t r = br_host_{I}_{M}(a, f);')
    if rk == 'u32':
        c.append('    r = (uint32_t)r;')
    c += post
    if I.startswith('IDXGISwapChain') and M in ('Present', 'Present1'): c.append('    br_after_present((uint32_t)r);')
    if rk == 'float':
        c.append('    float rf; uint32_t ru = (uint32_t)r; memcpy(&rf, &ru, 4); HLE_RET_F(c, rf);')
    else:
        c.append('    c->rax = r;')
    c.append('}')
    # trampolim C++
    call = f'reinterpret_cast<{I} *>(a[0])->{M}({", ".join(a_ for a_, _ in cpp_args)})'
    pre = [p for _, pl in cpp_args for p in pl[0]]
    after = [p for _, pl in cpp_args for p in pl[1]]
    h = [f'extern "C" uint64_t br_host_{I}_{M}(const uint64_t *a, const float *f)', '{', '    (void)a; (void)f;']
    h += pre
    if rk == 'void':
        h += [f'    {call};'] + after + ['    return 0;']
    elif rk == 'float':
        h += [f'    float r = {call};'] + after + ['    uint32_t u; memcpy(&u, &r, 4); return u;']
    else:
        h += [f'    auto r = {call};'] + after + ['    return (uint64_t)r;']
    h.append('}')
    return '\n'.join(c), '\n'.join(h)


def cpp_arg(i, k, t):
    if k[0] == 'float': return (f'f[{i}]', ([], []))
    if k[0] == 'guid': return (f'*reinterpret_cast<const GUID *>(a[{i}])', ([], []))
    if k[0] == 'convert_out':
        s = k[1]
        return (f'(a[{i}] ? &t{i} : nullptr)', ([f'    {s} t{i} = {{}};'],
                [f'    if (a[{i}]) br_conv_{s}_out(a[{i}], &t{i});']))
    if k[0] == 'wstr': return (f'reinterpret_cast<{t}>(a[{i}])', ([], []))
    if k[0] in ('iface_in', 'iface_out', 'iface_in_array', 'void_out', 'ptr'):
        return (f'(({t})(uintptr_t)a[{i}])', ([], []))
    return (f'(({t})a[{i}])', ([], []))


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    ifaces, order, iids, enums, alias, divergent = parse(read_all())
    cs, hs, tables, unsupported, names = [], [], [], [], []
    mid = 0
    for I in order:
        if I in iids: IDX[I] = len(IDX)
    for I in order:
        if I not in iids: print(f'SKIP {I} (no IID)'); continue
        fns = []
        for ret, M, params in ifaces[I]:
            names.append(f'{I}::{M}')
            try:
                cfn, hfn = gen_method(I, ret, M, params, ifaces, enums, alias, divergent, mid)
                cs.append(cfn); hs.append(hfn)
            except Unsupported as e:
                unsupported.append(f'UNSUPPORTED {I}::{M} ({e})')
                cs.append(f'static void T_{I}_{M}(CPU *c, void *ctx) {{ (void)c; (void)ctx; '
                          f'rt_fatal("bridge", "{I}::{M} unsupported ({e})"); }}')
            fns.append(f'T_{I}_{M}')
            mid += 1
        iid = ','.join('0x%02x' % b for b in iids[I])
        tables.append((I, len(fns), iid, fns))
    hdr = ['/* Gerado por tools/gen_com_bridge.py a partir dos headers do DXVK. Não editar. */',
           '#pragma once', '#include <stdint.h>', '#include "hle.h"',
           'typedef struct BrIface { const char *name; int nmethods; uint8_t iid[16]; const RtThunkFn *fns; uint64_t *guest_vtbl; int parent; } BrIface;',
           'extern BrIface br_ifaces[]; extern const int br_nifaces;',
           f'#define BR_NMETHODS {mid}', 'extern uint64_t br_calls[BR_NMETHODS]; extern const char *const br_method_names[BR_NMETHODS];',
           'void br_init(void);', 'const BrIface *br_iface_by_iid(const void *iid);', 'const BrIface *br_iface_by_name(const char *name);',
           'uint64_t br_wrap(void *host, const BrIface *i);', 'void *br_unwrap(uint64_t proxy);',
           'uint64_t br_wrap_riid(const void *riid, void *host);', 'float br_stack_float(CPU *c, int n);',
           'void *br_wstr_in(uint64_t guest_utf16);', 'void br_after_present(uint32_t hr);',
           'void br_after_release_locked(uint64_t proxy, uint32_t refs);', 'void br_lock(void);', 'void br_unlock(void);']
    open(os.path.join(out, 'com_bridge.h'), 'w').write('\n'.join(hdr) + '\n')
    c = ['/* Gerado por tools/gen_com_bridge.py a partir dos headers do DXVK. Não editar. */',
         '#include <stdlib.h>', '#include <string.h>', '#include "rt.h"', '#include "com_bridge.h"', '']
    c += [f'uint64_t br_host_{n.replace("::", "_")}(const uint64_t *a, const float *f);' for n in names
          if not any(u.startswith(f'UNSUPPORTED {n} ') for u in unsupported)]
    c.append(f'uint64_t br_calls[BR_NMETHODS];')
    c.append('const char *const br_method_names[BR_NMETHODS] = {' + ', '.join(f'"{n}"' for n in names) + '};')
    c += cs
    for I, n, iid, fns in tables:
        c.append(f'static const RtThunkFn F_{I}[] = {{ {", ".join(fns)} }};')
    c.append('BrIface br_ifaces[] = {')
    for I, n, iid, fns in tables:
        par = IDX.get(parents.get(I, ''), -1)
        c.append(f'    {{ "{I}", {n}, {{{iid}}}, F_{I}, 0, {par} }},')
    c.append('};')
    c.append(f'const int br_nifaces = {len(tables)};')
    c.append('void br_init(void)\n{\n    for (int i = 0; i < br_nifaces; i++) {\n'
             '        BrIface *b = &br_ifaces[i];\n        b->guest_vtbl = malloc(8 * (size_t)b->nmethods);\n'
             '        for (int m = 0; m < b->nmethods; m++) b->guest_vtbl[m] = rt_thunk_new(b->fns[m], b);\n    }\n}')
    open(os.path.join(out, 'com_bridge.c'), 'w').write('\n'.join(c) + '\n')
    h = ['/* Gerado por tools/gen_com_bridge.py a partir dos headers do DXVK. Não editar. */',
         '#include <cstdint>', '#include <cstring>', '#include <d3d11_4.h>', '#include <dxgi1_6.h>',
         '#include <d3d11sdklayers.h>',
         *[f'extern "C" void br_conv_{s}_out(uint64_t guest, const {s} *host);' for s in sorted(CONVERT)], '']
    h += hs
    open(os.path.join(out, 'com_bridge_host.cpp'), 'w').write('\n'.join(h) + '\n')
    for u in unsupported: print(u)
    print(f'{len(tables)} interfaces, {mid} methods, {len(unsupported)} unsupported')


if __name__ == '__main__':
    main()
