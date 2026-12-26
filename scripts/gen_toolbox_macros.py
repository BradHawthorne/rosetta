#!/usr/bin/env python3
"""Generate stdlib/toolbox/*.macros.asm from the owned fact table data/sigdb.tsv.

Ledger ROS-3 known issue 12.  The hand-written toolbox macros pushed wrong
arguments (missing result space, wrong order, wrong sizes, invented calls).
Every macro is now generated from data/sigdb.tsv -- the table regenerated from
the real ORCA/C tool headers -- so call number, result size and parameter
order/size come from one source of truth.

Calling convention of a generated macro  _Name a1,...,aN[,dest]

  * result space is pushed first (W2/BOOL2: one word, L4/PTR4/REC4: two words,
    RECn from data/sigdb_multi.tsv: n/2 words -- ReadTimeHex, FWEntry, ...);
  * each argument is pushed in Toolbox Reference order (first argument first):
      #expr    an immediate / address constant  (word: pea expr;
               long: pea ^expr / pea expr)
      operand  the VALUE at a memory operand     (word: lda op / pha;
               long: lda op+2 / pha / lda op / pha)
  * then  ldx #call / jsl $E10000;
  * the result is left on the stack, unless an extra trailing argument names
    a destination, which the macro pulls the result into (pla / sta dest[,+2]).

Every argument the call takes is required; a call made with too few is an
assembly error.  The bare M16 form (ldx/jsl only, the caller pushes) is
stdlib/orca-compat/M16.*.  The macros assume native mode with 16-bit A
(longa on), which every toolbox call needs anyway.

Usage: gen_toolbox_macros.py [--check]   (--check: exit 1 if a file is stale)
"""
import os, sys, collections

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
SIGDB = os.path.join(ROOT, 'data', 'sigdb.tsv')
# Calls returning a multi-word record (ReadTimeHex, FWEntry, UDivide, ...):
# absent from sigdb.tsv, which models one-word / one-long results only (ROS-4).
SIGDB_MULTI = os.path.join(ROOT, 'data', 'sigdb_multi.tsv')
TOOLSETS = os.path.join(ROOT, 'data', 'toolsets.tsv')
OUTDIR = os.path.join(ROOT, 'stdlib', 'toolbox')

# Keep the historical file names so existing INCLUDEs keep working.
FILES = {
    0x01: 'toollocator', 0x02: 'memory', 0x03: 'misc', 0x04: 'quickdraw',
    0x05: 'desk', 0x06: 'events', 0x07: 'scheduler', 0x08: 'sound',
    0x09: 'adb', 0x0A: 'sane', 0x0B: 'intmath', 0x0C: 'text',
    0x0E: 'windows', 0x0F: 'menus', 0x10: 'control', 0x11: 'loader',
    0x12: 'qdaux', 0x13: 'print', 0x14: 'lineedit', 0x15: 'dialog',
    0x16: 'scrap', 0x17: 'stdfile', 0x19: 'notesyn', 0x1A: 'noteseq',
    0x1B: 'font', 0x1C: 'list', 0x1D: 'ace', 0x1E: 'resource',
    0x20: 'midi', 0x21: 'video', 0x22: 'textedit', 0x23: 'midisynth',
    0x26: 'mediacontrol', 0x32: 'malevoice', 0x33: 'femalevoice',
    0x34: 'speech', 0x35: 'speechtool', 0xFF: 'gsbug',
}
WORD = {'W2', 'BOOL2'}
LONG = {'L4', 'PTR4', 'REC4'}


def multi_words(t):
    """RECn (n even, > 4) -> n/2 result words; None for any other type."""
    if t.startswith('REC') and t[3:].isdigit():
        n = int(t[3:])
        if n > 4 and n % 2 == 0:
            return n // 2
    return None


def load():
    units = {}
    for ln in open(TOOLSETS, encoding='latin-1'):
        if ln.startswith('#') or not ln.strip() or ln.startswith('unit'):
            continue
        p = ln.rstrip('\n').split('\t')
        if len(p) >= 2:
            ts = int(p[1], 16)
            if ts:
                units[ts] = (p[0], p[2] if len(p) > 2 else p[0])
    calls = collections.OrderedDict()
    seen = set()
    for path, multi in ((SIGDB, False), (SIGDB_MULTI, True)):
        if multi and not os.path.exists(path):
            continue
        for ln in open(path, encoding='latin-1'):
            if ln.startswith('#') or not ln.strip():
                continue
            p = ln.rstrip('\n').split('\t')
            if len(p) < 7 or p[0] != 'TOOL':
                continue
            name = p[4]
            if name.lower() in seen:
                if multi:
                    raise SystemExit('gen_toolbox_macros: %s is in both sigdb tables' % name)
                continue
            seen.add(name.lower())
            ts, num, ret = int(p[1], 16), int(p[3], 16), p[5]
            params = [] if p[6] in ('void', '') else p[6].split(',')
            for t in params:
                if t not in WORD | LONG:
                    raise SystemExit('gen_toolbox_macros: unknown type %r in %s' % (t, name))
            if ret != 'VOID' and ret not in WORD | LONG and not (multi and multi_words(ret)):
                raise SystemExit('gen_toolbox_macros: unknown type %r in %s' % (ret, name))
            calls.setdefault(ts, []).append((name, num, ret, params))
    return units, calls


def push(lines, k, t):
    a = '&a%d' % k
    lines.append('&c      AMID %s,1,1' % a)
    lines.append('        AIF "&c"<>"#",.m%d' % k)
    lines.append('&c      AMID %s,2,L:%s-1' % (a, a))
    if t in LONG:
        lines.append('        pea ^&c')
    lines.append('        pea &c')
    lines.append('        AGO .e%d' % k)
    lines.append('.m%d' % k)
    if t in LONG:
        lines.append('        lda %s+2' % a)
        lines.append('        pha')
    lines.append('        lda %s' % a)
    lines.append('        pha')
    lines.append('.e%d' % k)


def macro(name, num, ret, params):
    n = len(params)
    sig = '%s(%s)%s' % (name, ', '.join(params), '' if ret == 'VOID' else ' -> ' + ret)
    args = ['&a%d' % (i + 1) for i in range(n)]
    if ret != 'VOID':
        args.append('&a%d' % (n + 1))
    L = ['; _%s  $%04X  %s' % (name, num, sig),
         '        MACRO',
         ('&lab    _%s %s' % (name, ','.join(args))).rstrip(),
         '        LCLC &c',
         '&lab    ANOP']
    if n:
        L.append('        AIF "&a%d"<>"",.ok' % n)
        L.append("        MNOTE '_%s needs %d argument(s): %s',16" % (name, n, sig))
        L.append('        MEXIT')
        L.append('.ok')
    if ret in WORD:
        L.append('        pha')
    elif ret in LONG:
        L += ['        pha', '        pha']
    elif multi_words(ret):
        L += ['        pha'] * multi_words(ret)
    for i, t in enumerate(params):
        push(L, i + 1, t)
    L += ['        ldx #$%04X' % num, '        jsl $E10000']
    if ret != 'VOID':
        d = '&a%d' % (n + 1)
        L.append('        AIF "%s"="",.done' % d)
        L.append('&c      AMID %s,1,1' % d)
        L.append('        AIF "&c"<>"#",.dst')
        L.append("        MNOTE '_%s: the result destination cannot be an immediate',16" % name)
        L.append('        MEXIT')
        L.append('.dst')
        L.append('        pla')
        L.append('        sta %s' % d)
        if ret in LONG:
            L.append('        pla')
            L.append('        sta %s+2' % d)
        for w in range(1, multi_words(ret) or 0):
            L.append('        pla')
            L.append('        sta %s+%d' % (d, 2 * w))
        L.append('.done')
    L.append('        MEND')
    return L


def render(ts, unit, calls):
    title = unit[1] if unit else 'Tool set $%02X' % ts
    out = [';' + '-' * 75,
           '; %s.macros.asm - %s (tool set $%02X) call macros' % (FILES[ts], title, ts),
           '; GENERATED by scripts/gen_toolbox_macros.py from data/sigdb.tsv%s -- do not edit.'
           % (' + sigdb_multi.tsv' if any(multi_words(c[2]) for c in calls) else ''),
           ';',
           '; _Name a1,...,aN[,dest]: pushes result space, then each argument in Toolbox',
           '; Reference order ("#expr" = immediate/address constant, otherwise the value at',
           '; a memory operand), calls the tool, and leaves the result on the stack or',
           '; pulls it into dest.  All arguments are required.  16-bit native mode.',
           '; The bare ldx/jsl form is stdlib/orca-compat/M16.*.',
           ';' + '-' * 75, '']
    for c in calls:
        out += macro(*c)
        out.append('')
    return '\n'.join(out)


def main():
    check = '--check' in sys.argv[1:]
    units, calls = load()
    stale = []
    for ts, cl in sorted(calls.items()):
        if ts not in FILES:
            raise SystemExit('gen_toolbox_macros: no file name for tool set $%02X' % ts)
        path = os.path.join(OUTDIR, FILES[ts] + '.macros.asm')
        text = render(ts, units.get(ts), cl)
        old = open(path, encoding='latin-1').read() if os.path.exists(path) else None
        if old != text:
            stale.append(path)
            if not check:
                with open(path, 'w', encoding='latin-1', newline='\n') as fh:
                    fh.write(text)
    if check and stale:
        print('gen_toolbox_macros: stale: ' + ', '.join(os.path.relpath(p, ROOT) for p in stale))
        return 1
    print('gen_toolbox_macros: %d tool sets, %d macros%s' % (
        len(calls), sum(len(v) for v in calls.values()),
        ' (up to date)' if check else ', %d file(s) written' % len(stale)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
