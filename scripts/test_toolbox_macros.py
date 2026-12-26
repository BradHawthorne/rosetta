#!/usr/bin/env python3
"""Byte-level regression test for the generated stdlib/toolbox call macros.

ROS-3 known issue 12: the hand-written macros pushed wrong arguments (no result
space, reversed or missing parameters, wrong sizes, invented calls).  They are
now generated from data/sigdb.tsv by scripts/gen_toolbox_macros.py.  This test
checks, independently of the generator:

  1. the committed files are exactly what the generator writes (--check);
  2. every macro, assembled by asmiigs with numeric arguments, emits exactly the
     sequence the Toolbox calling convention requires for its sigdb signature:
     result space, each parameter in order with its size ("#k" immediate:
     pea; operand: lda/pha, high word first for longs), ldx #call, jsl $E10000,
     and the optional destination pull -- in two argument mixes, so every
     parameter is seen both as an immediate and as a memory operand;
  3. a call with too few arguments, or an immediate destination, is an
     assembly error (the old macros silently assembled  _MMShutDown #UserID);
  4. the named known-issue-12 cases: _MMShutDown/_WindStartUp/_CloseWindow/
     _NewHandle/_NewMenu shapes, no invented _AppendMenu, no part-code equates;
  5. the users assemble: stdlib/examples/minimal_app.s, the four templates,
     validation/templates/tmplhost.s and the stdlib/rosetta.macros.asm umbrella;
  6. (ROS-4) the multi-word-result calls of data/sigdb_multi.tsv (ReadTimeHex,
     FWEntry, the Integer Math divides...) push n/2 result words and pull all
     of them into the destination, first word at dest+0;
  7. (ROS-4) every stdlib/gsos and stdlib/toolbox macro file included in one
     program assembles with no warning -- devices/volumes, files/system and
     files/forks each re-EQUated the same GS/OS call numbers, a warning in
     every program that used both halves;
  8. (ROS-4) stdlib/gsos _GetROMVersion calls the firmware ID routine through
     FWEntry (it read $FBB3, the identification byte, $06 on every IIgs).

usage: test_toolbox_macros.py --asmiigs PATH
"""
import argparse, glob, os, re, subprocess, sys, tempfile

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
WORD = {'W2', 'BOOL2'}
LONG = {'L4', 'PTR4', 'REC4'}
FAIL = []


def fail(msg):
    FAIL.append(msg)
    print('FAIL: ' + msg)


def sigdb():
    out, seen = {}, set()
    for tsv in ('sigdb.tsv', 'sigdb_multi.tsv'):
        for ln in open(os.path.join(ROOT, 'data', tsv), encoding='latin-1'):
            p = ln.rstrip('\n').split('\t')
            if len(p) < 7 or p[0] != 'TOOL' or p[4].lower() in seen:
                continue
            seen.add(p[4].lower())
            out[p[4]] = (int(p[3], 16), p[5], [] if p[6] in ('void', '') else p[6].split(','))
    return out


def multi(ret):
    """RECn with n > 4: the number of result words, else 0."""
    m = re.match(r'REC(\d+)$', ret)
    return int(m.group(1)) // 2 if m and int(m.group(1)) > 4 else 0


def w(v):
    return bytes([v & 0xFF, (v >> 8) & 0xFF])


def expect(num, ret, params, imm, dest):
    b = b''
    if ret in WORD:
        b += b'\x48'
    elif ret in LONG:
        b += b'\x48\x48'
    elif multi(ret):
        b += b'\x48' * multi(ret)
    args = []
    for k, t in enumerate(params, 1):
        if imm[k - 1]:
            if t in LONG:
                v = 0xAB0000 + 0x3000 + k
                b += b'\xF4' + w(v >> 16) + b'\xF4' + w(v)
                args.append('#$%06X' % v)
            else:
                v = 0x2000 + k
                b += b'\xF4' + w(v)
                args.append('#$%04X' % v)
        else:
            a = 0x1000 + 0x10 * k
            if t in LONG:
                b += b'\xAD' + w(a + 2) + b'\x48'
            b += b'\xAD' + w(a) + b'\x48'
            args.append('$%04X' % a)
    b += b'\xA2' + w(num) + b'\x22\x00\x00\xE1'
    if dest and ret != 'VOID':
        b += b'\x68\x8D' + w(0x4000)
        if ret in LONG:
            b += b'\x68\x8D' + w(0x4002)
        for i in range(1, multi(ret)):
            b += b'\x68\x8D' + w(0x4000 + 2 * i)
        args.append('$4000')
    return b, args


def asm(asmiigs, body, includes, want_ok=True):
    src = ''.join("        INCLUDE '%s'\n" % i for i in includes)
    src += 't       START\n        longa on\n        longi on\n' + body + '        END\n'
    with tempfile.TemporaryDirectory() as d:
        s, o = os.path.join(d, 't.s'), os.path.join(d, 't.bin')
        open(s, 'w').write(src)
        r = subprocess.run([asmiigs, '-I', ROOT, s, '-o', o, '--format', 'bin'],
                           capture_output=True, text=True)
        data = open(o, 'rb').read() if os.path.exists(o) else b''
        return r.returncode, data, r.stdout + r.stderr


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--asmiigs', required=True)
    a = ap.parse_args()
    db = sigdb()

    # 1. generated files are current
    r = subprocess.run([sys.executable, os.path.join(ROOT, 'scripts', 'gen_toolbox_macros.py'), '--check'],
                       capture_output=True, text=True)
    if r.returncode:
        fail('generator --check: ' + (r.stdout + r.stderr).strip())

    # 2. every macro, two argument mixes
    files = sorted(glob.glob(os.path.join(ROOT, 'stdlib', 'toolbox', '*.macros.asm')))
    checked = 0
    for f in files:
        rel = os.path.relpath(f, ROOT).replace(os.sep, '/')
        names = re.findall(r'^&lab\s+_(\w+)', open(f, encoding='latin-1').read(), re.M)
        for n in names:
            if n not in db:
                fail('%s: _%s is not a sigdb call (invented?)' % (rel, n))
        for mix in (0, 1):
            body, want = '', b''
            for n in names:
                if n not in db:
                    continue
                num, ret, params = db[n]
                imm = [(k + mix) % 2 == 0 for k in range(len(params))]
                b, args = expect(num, ret, params, imm, dest=(mix == 0))
                body += '        _%s %s\n' % (n, ','.join(args))
                want += b
            rc, got, log = asm(a.asmiigs, body, [rel])
            if rc or got != want:
                # locate the first differing macro for the message
                at = next((i for i in range(min(len(got), len(want))) if got[i] != want[i]), min(len(got), len(want)))
                fail('%s mix %d: rc=%d, bytes differ at offset %d (%d vs %d bytes) %s' %
                     (rel, mix, rc, at, len(got), len(want), log.strip()[:300]))
            checked += len([n for n in names if n in db])

    # 3. misuse is an error
    for body, why in (('        _NewHandle #$1000\n', 'too few arguments'),
                      ('        _MMStartUp #5\n', 'immediate destination')):
        rc, _, _ = asm(a.asmiigs, body, ['stdlib/toolbox/memory.macros.asm'])
        if rc == 0:
            fail('%s assembled (%s must be an error)' % (body.strip(), why))

    # 4. the named known-issue-12 cases
    inc = ['stdlib/toolbox/memory.macros.asm', 'stdlib/toolbox/windows.macros.asm',
           'stdlib/toolbox/menus.macros.asm']
    cases = [
        ('_MMShutDown $1000', b'\xAD\x00\x10\x48\xA2\x02\x03\x22\x00\x00\xE1'),
        ('_WindStartUp $1000', b'\xAD\x00\x10\x48\xA2\x0E\x02\x22\x00\x00\xE1'),
        ('_CloseWindow $1000', b'\xAD\x02\x10\x48\xAD\x00\x10\x48\xA2\x0E\x0B\x22\x00\x00\xE1'),
        ('_NewHandle #$600,$1000,#$C005,#0,$2000',
         b'\x48\x48\xF4\x00\x00\xF4\x00\x06\xAD\x00\x10\x48\xF4\x05\xC0\xF4\x00\x00\xF4\x00\x00'
         b'\xA2\x02\x09\x22\x00\x00\xE1\x68\x8D\x00\x20\x68\x8D\x02\x20'),
        ('_NewMenu #$1234', b'\x48\x48\xF4\x00\x00\xF4\x34\x12\xA2\x0F\x2D\x22\x00\x00\xE1'),
        ('_MMStartUp $1000', b'\x48\xA2\x02\x02\x22\x00\x00\xE1\x68\x8D\x00\x10'),
    ]
    for body, want in cases:
        rc, got, log = asm(a.asmiigs, '        %s\n' % body, inc)
        if rc or got != want:
            fail('%s -> %s, want %s %s' % (body, got.hex(), want.hex(), log.strip()[:200]))
    for body in ('        _WindStartUp\n', '        _AppendMenu #0,#0\n'):
        rc, _, _ = asm(a.asmiigs, body, inc)
        if rc == 0:
            fail('%s assembled (must be an error)' % body.strip())
    for f in files:
        if re.search(r'^wIn\w+\s+equ', open(f, encoding='latin-1').read(), re.M | re.I):
            fail('%s defines part-code equates (they belong in E16.Window)' % f)

    # 5. the users assemble
    users = ['stdlib/examples/minimal_app.s', 'templates/sys16/main.s', 'templates/nda/main.s',
             'templates/cda/main.s', 'templates/tool/main.s', 'validation/templates/tmplhost.s']
    with tempfile.TemporaryDirectory() as d:
        for u in users:
            r = subprocess.run([a.asmiigs, os.path.join(ROOT, u), '-o', os.path.join(d, 'u.omf'), '-I', ROOT],
                               capture_output=True, text=True)
            if r.returncode or re.search(r'\berror\b', r.stdout + r.stderr, re.I):
                fail('%s does not assemble cleanly: %s' % (u, (r.stdout + r.stderr).strip()[:300]))
        s = os.path.join(d, 'umb.s')
        open(s, 'w').write("        INCLUDE 'rosetta.macros.asm'\nt       START\n        rtl\n        END\n")
        r = subprocess.run([a.asmiigs, '-I', os.path.join(ROOT, 'stdlib'), s, '-o', os.path.join(d, 'umb.omf')],
                           capture_output=True, text=True)
        if r.returncode:
            fail('stdlib/rosetta.macros.asm umbrella does not assemble: ' + (r.stdout + r.stderr).strip()[:300])

    # 6. multi-word results (data/sigdb_multi.tsv), named cases
    mcases = [
        ('stdlib/toolbox/misc.macros.asm', '_ReadTimeHex $1000',
         b'\x48' * 4 + b'\xA2\x03\x0D\x22\x00\x00\xE1' +
         b'\x68\x8D\x00\x10\x68\x8D\x02\x10\x68\x8D\x04\x10\x68\x8D\x06\x10'),
        ('stdlib/toolbox/misc.macros.asm', '_FWEntry #0,#0,#0,#$FE1F,$1000',
         b'\x48' * 4 + b'\xF4\x00\x00' * 3 + b'\xF4\x1F\xFE' + b'\xA2\x03\x24\x22\x00\x00\xE1' +
         b'\x68\x8D\x00\x10\x68\x8D\x02\x10\x68\x8D\x04\x10\x68\x8D\x06\x10'),
        ('stdlib/toolbox/intmath.macros.asm', '_UDivide #50000,$2000,$1000',
         b'\x48\x48\xF4\x50\xC3\xAD\x00\x20\x48\xA2\x0B\x0B\x22\x00\x00\xE1'
         b'\x68\x8D\x00\x10\x68\x8D\x02\x10'),
    ]
    for inc1, body, want in mcases:
        rc, got, log = asm(a.asmiigs, '        %s\n' % body, [inc1])
        if rc or got != want:
            fail('%s -> %s, want %s %s' % (body, got.hex(), want.hex(), log.strip()[:200]))
    nmulti = sum(1 for v in db.values() if multi(v[1]))
    if nmulti < 7 or 'UDivide' not in db or 'SDivide' not in db:
        fail('only %d multi-word-result calls known (sigdb_multi.tsv lost entries?)' % nmulti)

    # 8. (ROS-4) _GetROMVersion calls the ID routine through FWEntry; it read
    #    $FBB3, the identification byte ($06 on every IIe/IIc/IIgs)
    rc, got, log = asm(a.asmiigs, '        _GetROMVersion\n', ['stdlib/gsos/system.macros.asm'])
    want = (b'\x48' * 4 + b'\xF4\x00\x00' * 3 + b'\xF4\x1F\xFE' + b'\xA2\x03\x24\x22\x00\x00\xE1' +
            b'\x68\xFA\xFA\xFA\x29\xFF\x00')
    if rc or got != want:
        fail('_GetROMVersion -> %s, want %s %s' % (got.hex(), want.hex(), log.strip()[:200]))

    # 7. the whole stdlib/gsos + stdlib/toolbox include set, together, warns about nothing
    allinc = sorted(os.path.relpath(f, ROOT).replace(os.sep, '/') for f in
                    glob.glob(os.path.join(ROOT, 'stdlib', 'gsos', '*.macros.asm')) + files)
    rc, _, log = asm(a.asmiigs, '        rtl\n', allinc)
    if rc or re.search(r'warning', log, re.I):
        fail('%d stdlib/gsos + stdlib/toolbox macro files together: rc=%d %s' %
             (len(allinc), rc, '; '.join(l for l in log.splitlines() if re.search('warning|error', l, re.I))[:600]))

    if FAIL:
        print('test_toolbox_macros: %d failure(s)' % len(FAIL))
        return 1
    print('test_toolbox_macros: OK (%d macros x 2 argument mixes across %d files; misuse, named cases, %d users)'
          % (checked // 2, len(files), len(users) + 1))
    return 0


if __name__ == '__main__':
    sys.exit(main())
