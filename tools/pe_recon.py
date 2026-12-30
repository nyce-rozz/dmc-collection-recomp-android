#!/usr/bin/env python3
"""Reconhecimento de um PE x64: seções, entry point, SteamStub, imports, TLS, exceções. GPL-3.0
Uso: python3 -I tools/pe_recon.py <exe> [--json saida.json]"""
import sys, json, math, hashlib, collections
import pefile

def entropy(b):
    if not b: return 0.0
    c = collections.Counter(b); n = len(b)
    return -sum(v / n * math.log2(v / n) for v in c.values())

def main():
    path = sys.argv[1]
    data = open(path, 'rb').read()
    pe = pefile.PE(data=data)
    oh = pe.OPTIONAL_HEADER
    ep = oh.AddressOfEntryPoint
    r = {'sha256': hashlib.sha256(data).hexdigest(), 'size': len(data),
         'machine': hex(pe.FILE_HEADER.Machine), 'timestamp': pe.FILE_HEADER.TimeDateStamp,
         'image_base': hex(oh.ImageBase), 'entry_rva': hex(ep), 'linker': '%d.%d' % (oh.MajorLinkerVersion, oh.MinorLinkerVersion),
         'subsystem': oh.Subsystem, 'dll_characteristics': hex(oh.DllCharacteristics), 'sections': [], 'imports': {}}
    for s in pe.sections:
        name = s.Name.split(b'\0')[0].decode(errors='replace')
        raw = s.get_data()
        r['sections'].append({'name': name, 'rva': hex(s.VirtualAddress), 'vsize': hex(s.Misc_VirtualSize),
                              'rawsize': hex(s.SizeOfRawData), 'entropy': round(entropy(raw), 3),
                              'flags': hex(s.Characteristics),
                              'has_entry': s.VirtualAddress <= ep < s.VirtualAddress + max(s.Misc_VirtualSize, s.SizeOfRawData)})
    r['steamstub_bind_section'] = any(s['name'] == '.bind' for s in r['sections'])
    for imp in getattr(pe, 'DIRECTORY_ENTRY_IMPORT', []):
        dll = imp.dll.decode()
        r['imports'][dll] = [(i.name.decode() if i.name else 'ord%d' % i.ordinal) for i in imp.imports]
    dd = oh.DATA_DIRECTORY
    names = ['EXPORT', 'IMPORT', 'RESOURCE', 'EXCEPTION', 'SECURITY', 'BASERELOC', 'DEBUG', 'ARCH', 'GLOBALPTR', 'TLS', 'LOAD_CONFIG', 'BOUND_IMPORT', 'IAT', 'DELAY_IMPORT', 'CLR']
    r['data_dirs'] = {names[i]: [hex(d.VirtualAddress), hex(d.Size)] for i, d in enumerate(dd[:15]) if d.Size}
    if hasattr(pe, 'DIRECTORY_ENTRY_EXCEPTION'): r['runtime_functions'] = len(pe.DIRECTORY_ENTRY_EXCEPTION)
    if hasattr(pe, 'DIRECTORY_ENTRY_DELAY_IMPORT'):
        r['delay_imports'] = {d.dll.decode(): len(d.imports) for d in pe.DIRECTORY_ENTRY_DELAY_IMPORT}
    if hasattr(pe, 'DIRECTORY_ENTRY_DEBUG'):
        for d in pe.DIRECTORY_ENTRY_DEBUG:
            e = getattr(d, 'entry', None)
            if e is not None and hasattr(e, 'PdbFileName'): r['pdb'] = e.PdbFileName.rstrip(b'\0').decode(errors='replace')
    if '--json' in sys.argv: json.dump(r, open(sys.argv[sys.argv.index('--json') + 1], 'w'), indent=1)
    print('sha256', r['sha256'], 'size', r['size'], 'base', r['image_base'], 'entry', r['entry_rva'], 'linker', r['linker'])
    print('pdb:', r.get('pdb'), '| runtime_functions:', r.get('runtime_functions'), '| .bind (SteamStub):', r['steamstub_bind_section'])
    for s in r['sections']: print('  %-8s rva=%-9s vsize=%-9s raw=%-9s H=%.2f %s' % (s['name'], s['rva'], s['vsize'], s['rawsize'], s['entropy'], '<- entry' if s['has_entry'] else ''))
    print('data dirs:', ', '.join('%s=%s' % (k, v[1]) for k, v in r['data_dirs'].items()))
    for dll, fns in r['imports'].items(): print('  %-28s %4d' % (dll, len(fns)))
    if r.get('delay_imports'): print('delay:', r['delay_imports'])

if __name__ == '__main__': main()
