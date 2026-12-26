#!/usr/bin/env python3
"""Regression lock for the Rosetta stdlib toolbox macros.

Every macro in stdlib/toolbox/*.macros.asm that has a ground-truth call number in
the owned Rosetta interface fact table (data/sigdb.tsv) MUST emit that exact toolbox
call number via `ldx #$XXXX`.

History: a 2026-06-19 audit found 171 of these mis-numbered (the macros had never been
used to build real GS/OS code). They were corrected against the ground truth; this
test fails if any checkable macro call number ever drifts again.

Note: macros with no entry in the fact table (wrappers, or calls absent from it) are
intentionally NOT checked here -- they are tracked separately.
"""
import os, re, glob, sys

HERE = os.path.dirname(os.path.abspath(__file__))
STD = os.path.normpath(os.path.join(HERE, '..', '..', '..', 'stdlib', 'toolbox'))
SIGDB = os.path.normpath(os.path.join(HERE, '..', '..', '..', 'data', 'sigdb.tsv'))

if not os.path.isdir(STD) or not os.path.isfile(SIGDB):
    print('validate_toolbox_macros: could not locate stdlib/toolbox (%s) or data/sigdb.tsv (%s)' % (STD, SIGDB))
    sys.exit(2)

# Ground truth = the owned Rosetta interface fact table (data/sigdb.tsv):
#   kind \t toolset \t func \t callnum \t name \t ret \t params
truth = {}
with open(SIGDB, encoding='latin-1') as fh:
    for ln in fh:
        if ln.startswith('#') or not ln.strip():
            continue
        p = ln.rstrip('\n').split('\t')
        if len(p) < 5:
            continue
        try:
            truth.setdefault(p[4].lower(), int(p[3], 16))
        except ValueError:
            continue

bad = []
checked = 0
for f in sorted(glob.glob(os.path.join(STD, '*.macros.asm'))):
    txt = open(f, 'rb').read().decode('latin-1')
    cur = None
    last = None
    for ln in txt.splitlines():
        mn = re.search(r'&lab\s+_([A-Za-z]\w*)', ln)
        if mn:
            cur = mn.group(1)
            last = None
        ml = re.search(r'ldx\s+#\$([0-9A-Fa-f]{1,4})', ln)
        if ml:
            last = int(ml.group(1), 16)
        if 'jsl' in ln and '$E10000' in ln and cur and last is not None:
            tv = truth.get(cur.lower())
            if tv is not None:
                checked += 1
                if tv != last:
                    bad.append((os.path.basename(f), cur, last, tv))
            last = None

if bad:
    print('FAIL: %d toolbox macro call number(s) do not match the owned fact table:' % len(bad))
    for f, n, s, t in bad:
        print('  %-22s _%-20s emits $%04X but truth is $%04X' % (f, n, s, t))
    sys.exit(1)

print('OK: all %d fact-table-checkable toolbox macro call numbers match the owned ground truth' % checked)
sys.exit(0)
