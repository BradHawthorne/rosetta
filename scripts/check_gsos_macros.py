#!/usr/bin/env python3
"""Check the GS/OS call numbers in stdlib/ against data/sigdb.tsv (ROS-3).

  * every  jsl $E100A8 / dc.w $NNNN  inline call in stdlib/**/*.asm must name a
    real GS/OS call (a GSOS row of the owned fact table);
  * every  GS<Name> equ $NNNN  equate in stdlib/gsos must equal <Name>GS;
  * a macro  _GS<Name>  whose body makes one call must call <Name>GS.

The 2026-12-16 audit found the class-0 (ProDOS 16) numbers under GS/OS names
(GSOpen = $0010 ...), _GSBeginSession/_GSEndSession/_GSSessionStatus on
UnbindInt/BindInt/DRename, _GSNullCall and _GetOSType on OSShutdown, and
macros built on calls that do not exist (GetLInfo/SetLInfo on SetLevel/
GetLevel, an "Eject" on NewLine).
"""
import glob, os, re, sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
ALIAS = {'clearbackup': 'clearbackupbitgs', 'shutdown': 'osshutdowngs',
         'openfork': 'opengs', 'getdevnum': 'getdevnumbergs', 'nullcall': 'nullgs'}


def main():
    num2name, name2num = {}, {}
    for ln in open(os.path.join(ROOT, 'data', 'sigdb.tsv'), encoding='latin-1'):
        p = ln.rstrip('\n').split('\t')
        if len(p) > 4 and p[0] == 'GSOS':
            num2name[int(p[3], 16)] = p[4]
            name2num[p[4].lower()] = int(p[3], 16)
    bad, calls = [], 0
    for f in sorted(glob.glob(os.path.join(ROOT, 'stdlib', '**', '*.asm'), recursive=True)):
        rel = os.path.relpath(f, ROOT).replace(os.sep, '/')
        lines = open(f, encoding='latin-1').read().split('\n')
        cur, body = None, []
        for i, ln in enumerate(lines):
            m = re.match(r'&lab\s+(_\w+)', ln)
            if m:
                cur, body = m.group(1), []
            if re.match(r'\s+MEND\b', ln, re.I) and cur:
                if cur.startswith('_GS') and len(body) == 1:
                    key = cur[3:].lower()
                    want = name2num.get(ALIAS.get(key, key + 'gs'))
                    if want is not None and body[0] != want:
                        bad.append('%s: %s calls $%04X, but %sGS is $%04X' % (rel, cur, body[0], cur[3:], want))
                cur = None
            m = re.match(r'\s+dc\.?w\s+\$([0-9A-Fa-f]{4})', ln, re.I)
            if m and i and re.search(r'jsl\s+\$E100A8', lines[i - 1], re.I):
                v = int(m.group(1), 16)
                calls += 1
                body.append(v)
                if v not in num2name:
                    bad.append('%s:%d: $%04X is not a GS/OS call' % (rel, i + 1, v))
            if '/gsos/' in rel:
                m = re.match(r'GS([A-Z]\w*)\s+equ\s+\$([0-9A-Fa-f]+)', ln)
                if m:
                    key = m.group(1).lower()
                    want = name2num.get(ALIAS.get(key, key + 'gs'))
                    if want is None or int(m.group(2), 16) != want:
                        bad.append('%s:%d: %s' % (rel, i + 1, ln.strip()))
    for b in bad:
        print('FAIL: ' + b)
    if bad:
        return 1
    print('check_gsos_macros: OK (%d inline GS/OS calls, all real; equates and _GS<Name> macros match)' % calls)
    return 0


if __name__ == '__main__':
    sys.exit(main())
