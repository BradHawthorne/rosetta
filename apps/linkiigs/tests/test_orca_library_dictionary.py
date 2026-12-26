"""Independent MakeLib kind-8 wire fixtures; no ORCA source/binary dependency.

ORCA MakeLib 2.0 Update writes three LCONST tables and END. ORCA Linker 2.2
NextLibrarySeg reads 12-byte name/file/private/absolute-offset entries, then
extracts that segment. This is unrelated to runtime-library ENTRY ($F4).
"""
import argparse
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile


def pstr(s):
    b = s.encode('ascii'); return bytes([len(b)]) + b


def segment(name, body, length, kind=0, number=0, entry=0):
    h = bytearray(44); names = bytes(10) + pstr(name)
    struct.pack_into('<I', h, 0, 44 + len(names) + len(body))
    struct.pack_into('<I', h, 8, length)
    h[14:16] = bytes([4, 2])
    struct.pack_into('<H', h, 20, kind)
    struct.pack_into('<H', h, 34, number)
    struct.pack_into('<I', h, 36, entry)
    struct.pack_into('<HH', h, 40, 44, 44 + len(names))
    return bytes(h) + names + body


def const(b):
    return bytes([len(b)]) + b


def lconst(b):
    return b'\xf2' + struct.pack('<I', len(b)) + b


def expr(name):
    return b'\xeb\x03\x83' + pstr(name) + b'\0'


def caller(name):
    # Native 16-bit, call foreign member, store result at $0200, stop.
    init = bytes.fromhex('18 FB C2 30 A9 FF 1F 1B 22')
    tail = bytes.fromhex('8F 00 02 00 DB')
    return segment('MAIN', const(init) + expr(name) + const(tail) + b'\0',
                   len(init) + 3 + len(tail), number=1)


def library(value=0x42, entry=0, private_header=False, private_dictionary=0):
    # Offset-based lookup must not confuse the source file ID with an ordinal:
    # two wanted segments have source ID 7, and the first unused member ID 31.
    members = [segment('unused', const(b'\x22') + expr('never_defined') +
                       const(b'\x6b') + b'\0', 5),
               segment('leaf', (const(b'\xdb' * entry) if entry else b'') +
                       const(b'\x22') + expr('helper') + const(b'\x6b') + b'\0',
                       5 + entry, kind=0x4000 if private_header else 0, entry=entry),
               segment('helper', const(b'\xa9' + struct.pack('<H', value) +
                                        b'\x6b') + b'\0', 4)]
    files = struct.pack('<H', 31) + pstr('unused.a') + struct.pack('<H', 7) + pstr('leaf.a')
    names = pstr('unused') + pstr('leaf') + pstr('helper')
    name_offsets = [0, 7, 12]
    empty_table = bytes(36)
    dictionary_size = len(segment('LIBRARY', lconst(files) + lconst(empty_table) + lconst(names) + b'\0', 0, 8))
    offsets = [dictionary_size]
    for member in members[:-1]: offsets.append(offsets[-1] + len(member))
    table = b''.join(struct.pack('<IHHI', n, f, private_dictionary if n == 7 else 0, o)
                     for n, f, o in zip(name_offsets, [31, 7, 7], offsets))
    body = lconst(files) + lconst(table) + lconst(names) + b'\0'
    blob = segment('LIBRARY', body, 0, 8) + b''.join(members)
    data = 44 + 10 + len(pstr('LIBRARY'))
    return blob, {'data': data, 'table': data + 5 + len(files) + 5,
                  'names': data + 5 + len(files) + 5 + len(table) + 5,
                  'dictionary_end': dictionary_size}


def storage_library(length, reserve, entry, initialized=b'', tail_reserve=0):
    """Independent logical layout: caller19, leaf LENGTH+RESSPC, helper4+reserve."""
    leaf = bytearray(segment('leaf', (const(initialized) if initialized else b'') + b'\0',
                             length, kind=1, entry=entry))
    struct.pack_into('<I', leaf, 4, reserve)
    helper = bytearray(segment('helper', const(bytes.fromhex('AA BB CC DD')) + b'\0', 4, kind=1))
    struct.pack_into('<I', helper, 4, tail_reserve)
    files = struct.pack('<H', 7) + pstr('leaf.a')
    names = pstr('leaf') + pstr('helper')
    size = len(segment('LIBRARY', lconst(files) + lconst(bytes(24)) + lconst(names) + b'\0', 0, 8))
    table = struct.pack('<IHHI', 0, 7, 0, size) + struct.pack('<IHHI', 5, 7, 0, size + len(leaf))
    blob = segment('LIBRARY', lconst(files) + lconst(table) + lconst(names) + b'\0', 0, 8) + leaf + helper
    ex = lambda n: b'\xeb\x02\x83' + pstr(n) + b'\0'
    body = (const(bytes.fromhex('18 FB C2 30 A9')) + ex('leaf') +
            const(bytes.fromhex('8F 00 02 00 A9')) + ex('helper') +
            const(bytes.fromhex('8F 02 02 00 DB')) + b'\0')
    return blob, segment('MAIN', body, 19, number=1)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--linkiigs', type=Path, required=True)
    ap.add_argument('--sim', type=Path, required=True)
    ap.add_argument('--out', type=Path)
    args = ap.parse_args()
    for tool in [args.linkiigs, args.sim]:
        if not tool.is_file(): raise SystemExit('missing required tool: ' + str(tool))
    out = args.out or Path(tempfile.mkdtemp(prefix='orca_dictionary_'))
    out.mkdir(parents=True, exist_ok=True); out = out.resolve()
    records = []; checks = []
    def check(label, ok):
        checks.append({'name': label, 'pass': bool(ok)})
        print(('PASS ' if ok else 'FAIL ') + label)
    def run(label, cmd):
        p = subprocess.run(list(map(str, cmd)), cwd=out, capture_output=True,
                           text=True, timeout=30)
        (out / (label + '.stdout')).write_text(p.stdout, encoding='utf-8')
        (out / (label + '.stderr')).write_text(p.stderr, encoding='utf-8')
        records.append({'label': label, 'command': list(map(str, cmd)), 'rc': p.returncode})
        return p
    libdir = out / 'library with spaces'; libdir.mkdir(exist_ok=True)
    blob, positions = library(); (libdir / 'ORCALib').write_bytes(blob)
    (out / 'caller.omf').write_bytes(caller('leaf'))
    (out / 'noimport.omf').write_bytes(segment('MAIN', const(b'\xdb') + b'\0', 1, number=1))
    for flags, label in [([], 'default'), (['--case-sensitive'], 'sensitive')]:
        output = label + '.omf'
        p = run(label, [args.linkiigs.resolve(), 'caller.omf', '-L', libdir,
                        '-l', 'ORCALib', *flags, '-v', '-o', output])
        check(label + ' discovers and links canonical extensionless archive', p.returncode == 0)
        check(label + ' extracts both exact-offset members only',
              "Resolved 'leaf'" in p.stdout and "Resolved 'helper'" in p.stdout
              and "Resolved 'unused'" not in p.stdout)
        for base in ['2000', '450000']:
            p = run(label + '-' + base, [args.sim.resolve(), output, base, '200:16=42'])
            check(label + ' extracted transitive call executes at $' + base, p.returncode == 0)
    p = run('wrong-value', [args.sim.resolve(), 'default.omf', '2000', '200:16=43'])
    check('wrong runtime expectation detects actual wrong value',
          p.returncode != 0 and 'MISMATCH' in p.stdout and 'got $42' in p.stdout)

    (libdir / 'entry-offset').write_bytes(library(entry=2)[0])
    p = run('entry-offset', [args.linkiigs.resolve(), 'caller.omf', '-L', libdir,
                            '-l', 'entry-offset', '-o', 'entry-offset.omf'])
    check('public segment symbol honors nonzero header ENTRY', p.returncode == 0)
    for base in ['2000', '450000']:
        p = run('entry-offset-' + base, [args.sim.resolve(), 'entry-offset.omf', base, '200:16=42'])
        check('nonzero header ENTRY executes at $' + base, p.returncode == 0)
    for label, blob_private in [('private-header', library(private_header=True)[0]),
                                ('private-dictionary-low', library(private_dictionary=1)[0]),
                                ('private-dictionary-high', library(private_dictionary=0x100)[0])]:
        (libdir / label).write_bytes(blob_private)
        p = run(label, [args.linkiigs.resolve(), 'caller.omf', '-L', libdir,
                        '-l', label, '-o', label + '.omf'])
        check(label + ' does not expose private leaf to external caller',
              p.returncode != 0 and not (out / (label + '.omf')).exists())

    # Reserved storage changes placement even without initialized bytes. These
    # literal address/header expectations are not derived from linker output.
    for label, length, reserve, entry, initialized, tail_reserve in [
        ('reserve-only', 0, 16, 8, b'', 0),
        ('length-only', 12, 0, 4, b'', 0),
        ('length-and-reserve', 8, 16, 20, b'\x11\x22\x33\x44', 7),
        ('end-label', 4, 16, 20, b'', 0),
        ('empty-label', 0, 0, 0, b'', 0),
    ]:
        storage, client = storage_library(length, reserve, entry, initialized, tail_reserve)
        (libdir / label).write_bytes(storage); (out / 'storage-caller.omf').write_bytes(client)
        body_length = 19 + length + reserve + 4
        for mode, flags in [('flat', []), ('load', ['--load-file']),
                            ('group', ['--load-file', '-lseg', 'ALL'])]:
            tag = label + '-' + mode; output = tag + '.omf'
            p = run(tag, [args.linkiigs.resolve(), *flags, 'storage-caller.omf',
                          '-L', libdir, '-l', label, '-o', output])
            data = (out / output).read_bytes() if (out / output).is_file() else b''
            # Ledger LNK-69: LENGTH counts the trailing RESSPC (ORCA/M 2.0 p. 489);
            # the GS/OS loader allocates LENGTH and does not read RESSPC.
            check(tag + ' emits LENGTH and trailing RESSPC without double counting',
                  p.returncode == 0 and len(data) >= 44 and
                  struct.unpack_from('<II', data, 4) == (tail_reserve, body_length + tail_reserve))
            for base in ['2000', '450000']:
                low = int(base, 16) & 0xffff
                p = run(tag + '-' + base, [args.sim.resolve(), output, base,
                        f'200:16={low + 19 + entry:X}', f'202:16={low + 19 + length + reserve:X}'])
                check(tag + ' preserves both member addresses at $' + base, p.returncode == 0)
        tag = label + '-binary'
        p = run(tag, [args.linkiigs.resolve(), '--format', 'binary', 'storage-caller.omf',
                      '-L', libdir, '-l', label, '-o', tag + '.bin'])
        data = (out / (tag + '.bin')).read_bytes() if (out / (tag + '.bin')).is_file() else b''
        expected = (bytes.fromhex('18 FB C2 30 A9') + struct.pack('<H', 19 + entry) +
                    bytes.fromhex('8F 00 02 00 A9') + struct.pack('<H', 19 + length + reserve) +
                    bytes.fromhex('8F 02 02 00 DB') + initialized +
                    bytes(length + reserve - len(initialized)) + bytes.fromhex('AA BB CC DD') +
                    bytes(tail_reserve))
        check(tag + ' exact image includes logical and reserved ranges once', p.returncode == 0 and data == expected)

    # Explicit placement must also account for reserved storage and reject
    # address addition overflow before writing any output.
    storage, client = storage_library(0, 16, 8)
    for label in ['reserved-overlap', 'placement-overflow']:
        b = bytearray(storage); c = bytearray(client)
        flags = ['--format', 'binary'] if label == 'reserved-overlap' else []
        if label == 'reserved-overlap':
            leaf_start = struct.unpack_from('<I', b, 0)[0]
            helper_start = leaf_start + struct.unpack_from('<I', b, leaf_start)[0]
            struct.pack_into('<I', b, leaf_start + 24, 0x100)
            struct.pack_into('<I', b, helper_start + 24, 0x108)
        else:
            struct.pack_into('<I', c, 24, 0xfffffff0)
        (out / 'storage-caller.omf').write_bytes(c)
        (libdir / label).write_bytes(b)
        p = run(label, [args.linkiigs.resolve(), 'storage-caller.omf', '-L', libdir,
                        '-l', label, *flags, '-o', label + '.omf'])
        check(label + ' fails before output creation', p.returncode != 0 and
              not (out / (label + '.omf')).exists() and
              ('overlap' if label == 'reserved-overlap' else 'overflows') in (p.stdout + p.stderr).lower())

    # Each malformed library is requested even by an import-free caller. An
    # undefined-symbol error cannot stand in for validating its dictionary.
    variants = {}
    b = bytearray(blob); b[positions['data']] = 0xf1; variants['wrong-first-record'] = bytes(b)
    b = bytearray(blob); struct.pack_into('<I', b, positions['data'] + 1, 0xffffffff); variants['oversized-lconst'] = bytes(b)
    b = bytearray(blob); struct.pack_into('<I', b, positions['table'] - 4, 35); variants['partial-entry'] = bytes(b)
    b = bytearray(blob); struct.pack_into('<I', b, positions['table'], 0xfffffffe); variants['name-outside-pool'] = bytes(b)
    b = bytearray(blob); struct.pack_into('<I', b, positions['table'], 1); variants['name-inside-string'] = bytes(b)
    b = bytearray(blob); b[positions['names'] + 2] = 0; variants['embedded-nul-name'] = bytes(b)
    b = bytearray(blob); struct.pack_into('<I', b, positions['table'] + 8, positions['dictionary_end'] + 1); variants['target-inside-segment'] = bytes(b)
    b = bytearray(blob); struct.pack_into('<I', b, positions['table'] + 8, 0); variants['target-dictionary-zero'] = bytes(b)
    b = bytearray(blob); struct.pack_into('<I', b, positions['table'] + 8, len(blob) + 4); variants['target-past-file'] = bytes(b)
    b = bytearray(blob); b[positions['names']] = 255; variants['truncated-pascal-name'] = bytes(b)
    b = bytearray(blob); struct.pack_into('<H', b, positions['table'] + 4, 99); variants['unknown-file-id'] = bytes(b)
    b = bytearray(blob); b[positions['dictionary_end'] - 1] = 0xf2; variants['missing-end'] = bytes(b)
    variants['short-file'] = b'bad archive'
    variants['trailing-byte'] = blob + b'\xff'
    variants['trailing-partial-header'] = blob + bytes(47)
    for label, offset, value in [('unsupported-numlen', 14, 3),
                                  ('unsupported-version', 15, 9),
                                  ('legacy-v1-needs-conversion', 15, 1),
                                  ('unsupported-big-endian', 32, 1)]:
        b = bytearray(blob); b[offset] = value; variants[label] = bytes(b)
    leaf = struct.unpack_from('<I', blob, positions['table'] + 12 + 8)[0]
    for label, entry in [('entry-past-segment', 0x100), ('entry-wrap', 0xffffffff)]:
        b = bytearray(blob); struct.pack_into('<I', b, leaf + 36, entry); variants[label] = bytes(b)
    b = bytearray(blob); struct.pack_into('<I', b, leaf + 4, 0xffffffff); variants['extent-overflow'] = bytes(b)
    variants['missing-dictionary'] = segment('MAIN', const(b'\xdb') + b'\0', 1, number=1)
    variants['second-dictionary'] = blob + blob[:positions['dictionary_end']]
    b = bytearray(blob); b[leaf + 54] = 255; variants['truncated-segment-name'] = bytes(b)
    b = bytearray(blob); b[leaf + 55] = 0; variants['nul-segment-name'] = bytes(b)
    b = bytearray(blob); b[13] = 10; variants['unsupported-dictionary-lablen'] = bytes(b)
    b = bytearray(blob); b[leaf + 13] = 10; variants['unsupported-unused-member-lablen'] = bytes(b)
    for label, b in variants.items():
        (libdir / label).write_bytes(b)
        result = out / (label + '.omf')
        p = run(label, [args.linkiigs.resolve(), 'noimport.omf', '-L', libdir,
                        '-l', label, '-o', result])
        check(label + ' fails with actionable dictionary diagnostic and no output',
              p.returncode != 0 and not result.exists() and
              'LIBDICT' in (p.stdout + p.stderr))
    passed = sum(c['pass'] for c in checks)
    report = {'checks': checks, 'runs': records, 'passed': passed, 'failed': len(checks) - passed}
    (out / 'result.json').write_text(json.dumps(report, indent=2), encoding='utf-8')
    print(f'{passed}/{len(checks)} checks passed; artifacts: {out}')
    return int(passed != len(checks))


if __name__ == '__main__':
    raise SystemExit(main())
