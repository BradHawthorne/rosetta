"""Ledger LNK-74: a private ORCA library entry is reached from its own file.

Independent MakeLib wire fixtures; no ORCA source or binary dependency.

ORCA Linker 2.0.3 seg.asm NextLibrarySeg numbers a library segment's file as
the dictionary's file number (+ lastFileNumber) and finds the segment by the
dictionary's file offset -- MakeLib leaves every SEGNUM 0.  symbol.asm
NeedSegment takes a private dictionary entry only for a reference from a
segment of the same file.  ORCA's SysLib reaches its private data areas ~IOCOM
and ~GSOSIO this way: ~PUT2 and SYSCHAROUT (file 1) name them in USING.  Here
a public member names a private data area of its file in a USING and loads one
of its LOCALs; a same-named private area of another file must not be taken; a
private code segment of the same file is called by name.  Every segment has
SEGNUM 0.
"""
import argparse
from pathlib import Path
import struct
import subprocess
import tempfile


def pstr(s):
    b = s.encode('ascii'); return bytes([len(b)]) + b


def segment(name, body, length, kind=0, number=0):
    h = bytearray(44); names = bytes(10) + pstr(name)
    struct.pack_into('<I', h, 0, 44 + len(names) + len(body))
    struct.pack_into('<I', h, 8, length)
    h[14:16] = bytes([4, 2])
    struct.pack_into('<H', h, 20, kind)
    struct.pack_into('<H', h, 34, number)
    struct.pack_into('<HH', h, 40, 44, 44 + len(names))
    return bytes(h) + names + body


def const(b):
    return bytes([len(b)]) + b


def lconst(b):
    return b'\xf2' + struct.pack('<I', len(b)) + b


def expr3(name):
    return b'\xeb\x03\x83' + pstr(name) + b'\0'


def using(name):
    return b'\xe4' + pstr(name)


def local(name):
    # OMF v2 LOCAL: name, length attribute (2), type 'N', private 0.
    return b'\xef' + pstr(name) + struct.pack('<H', 2) + b'N\0'


def caller(name):
    # Native 16-bit, call the library member, store A at $0200, stop.
    init = bytes.fromhex('18 FB C2 30 A9 FF 1F 1B 22')
    tail = bytes.fromhex('8F 00 02 00 DB')
    return segment('MAIN', const(init) + expr3(name) + const(tail) + b'\0',
                   len(init) + 3 + len(tail), number=1)


def area(value):
    return segment('~AREA', local('~V') + const(struct.pack('<H', value)) + b'\0', 2,
                   kind=0x4001)


def library(via_helper):
    if via_helper:
        put = segment('PUT', const(b'\x22') + expr3('~HELP') + const(b'\x6b') + b'\0', 5)
        helper = segment('~HELP', using('~AREA') + const(b'\xaf') + expr3('~V') +
                         const(b'\x6b') + b'\0', 5, kind=0x4000)
    else:
        put = segment('PUT', using('~AREA') + const(b'\xaf') + expr3('~V') +
                      const(b'\x6b') + b'\0', 5)
        helper = segment('~HELP', const(b'\x6b') + b'\0', 1, kind=0x4000)
    # Dictionary order puts the other file's ~AREA first: a lookup that ignores
    # the file takes it (value $5678) instead of PUT's own ($1234).
    members = [('~AREA', 2, 1, area(0x5678)), ('OTHER', 2, 0, segment('OTHER', const(b'\x6b') + b'\0', 1)),
               ('PUT', 1, 0, put), ('~AREA', 1, 1, area(0x1234)), ('~HELP', 1, 1, helper)]
    files = struct.pack('<H', 1) + pstr('io.a') + struct.pack('<H', 2) + pstr('other.a')
    names = b''; offs = []
    for n, *_ in members:
        offs.append(len(names)); names += pstr(n)
    size = len(segment('LIBRARY', lconst(files) + lconst(bytes(12 * len(members))) +
                       lconst(names) + b'\0', 0, 8))
    table = b''; at = size
    for (n, f, p, blob), no in zip(members, offs):
        table += struct.pack('<IHHI', no, f, p, at); at += len(blob)
    return (segment('LIBRARY', lconst(files) + lconst(table) + lconst(names) + b'\0', 0, 8) +
            b''.join(m[3] for m in members))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--linkiigs', type=Path, required=True)
    ap.add_argument('--sim', type=Path, required=True)
    ap.add_argument('--out', type=Path)
    args = ap.parse_args()
    for tool in [args.linkiigs, args.sim]:
        if not tool.is_file(): raise SystemExit('missing required tool: ' + str(tool))
    out = args.out or Path(tempfile.mkdtemp(prefix='orca_private_using_'))
    out.mkdir(parents=True, exist_ok=True); out = out.resolve()
    failures = 0

    def check(label, ok):
        nonlocal failures
        print(('PASS ' if ok else 'FAIL ') + label)
        failures += 0 if ok else 1

    def run(cmd):
        return subprocess.run(list(map(str, cmd)), cwd=out, capture_output=True,
                              text=True, timeout=30)

    (out / 'caller.omf').write_bytes(caller('PUT'))
    for label, via in [('using', False), ('helper', True)]:
        (out / ('Lib' + label)).write_bytes(library(via))
        p = run([args.linkiigs.resolve(), 'caller.omf', '-L', out, '-l', 'Lib' + label,
                 '-o', label + '.omf'])
        check(label + ': links with no unresolved name and no USING warning',
              p.returncode == 0 and 'names no data area' not in p.stderr)
        for base in ['2000', '450000']:
            p = run([args.sim.resolve(), label + '.omf', base, '200:16=1234'])
            check(label + ': loads the LOCAL of its own file\'s private area at $' + base,
                  p.returncode == 0)
    # A private entry stays private to its file: the caller (no library file)
    # cannot reach the area's local.
    (out / 'direct.omf').write_bytes(segment(
        'MAIN', const(bytes.fromhex('18 FB C2 30 AF')) + expr3('~V') +
        const(bytes.fromhex('8F 00 02 00 DB')) + b'\0', 12, number=1))
    p = run([args.linkiigs.resolve(), 'direct.omf', '-L', out, '-l', 'Libusing',
             '-o', 'direct-out.omf'])
    check('private area local is not reachable from outside its file',
          p.returncode != 0 and not (out / 'direct-out.omf').exists())
    if failures:
        raise SystemExit(f'{failures} check(s) failed')
    print('all checks passed')


if __name__ == '__main__':
    main()