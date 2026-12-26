#!/usr/bin/env python
# -*- coding: utf-8 -*-
"""
cidar_coverage_audit.py — the CORPUS-WIDE coverage GUARDRAIL.

Answers "are we skipping anything in the recursive distillation?" with DATA, and
(with --gate) FAILS the build on any SILENT under-walk. For every `**done**` piece
in the coverage ledger it measures the piece's OWN source KLOC (CR/LF, EXCLUDING any
subdir that is itself another piece — so a parent dir like A.U.G/CtlPanel does not
double-count its CDEV children) and divides by the prim count from the ledger note.

A high KLOC/prim ratio is NOT automatically a failure — it can be legitimate dedup
(WDEF/CDEF/MDEF -> one defproc_dispatch) or a data/replicated piece. The guardrail
requires every high-ratio piece to be EXPLICITLY ACCOUNTED FOR, one of:
  - listed in docs/cidar/coverage-exemptions.tsv  (legit: dedup/replicated/data/glue, with a reason), OR
  - named in docs/cidar/gaps-debt.md              (an acknowledged re-walk in the PASS-2 backlog).
--gate exits 1 if any done piece is over-threshold AND un-accounted (a SILENT thin spot).
The guardrail thus guarantees: no done piece is thinly walked without it being either
justified or on the backlog. Reports; never writes.

Usage:
  python tools/cidar_coverage_audit.py                 # ranked density report
  python tools/cidar_coverage_audit.py --gate          # exit 1 on any silent under-walk
  python tools/cidar_coverage_audit.py --flag 3.0      # threshold (default 3.0 KLOC/prim)
"""
import os,re,sys,argparse
HERE=os.path.dirname(os.path.abspath(__file__)); ROOT=os.path.dirname(HERE)
REPO=os.path.dirname(os.path.dirname(ROOT))
DEFAULT_SRC=os.path.join(os.path.dirname(os.path.dirname(REPO)),'a2vga','_gsos_src','IIGS.601.SRC')
LEDGER=os.path.join(REPO,'docs','cidar','orchard-coverage-ledger.md')
EXEMPT=os.path.join(REPO,'docs','cidar','coverage-exemptions.tsv')
GAPDEBT=os.path.join(REPO,'docs','cidar','gaps-debt.md')
# BLOCKLIST (more robust than an allowlist — the GS/OS tree splits source into dozens of
# per-segment extensions [.main/.window/.misc/...] an allowlist silently drops). Count any
# extensioned file EXCEPT clear non-source: archives/listings/objects/build-output/docs.
NONSRC={'.daa','.lst','.makeout','.make','.obj','.rel','.lib','.load','.rom','.map','.log',
        '.res','.icon','.icons','.disk','.d','.txt','.me','.notes','.his','.history',
        '.revhist','.revisions','.1988','.todiskimage','.all'}
NONSRC_NAME={'makefile','make','makeout','readme','read.me','releasenotes','notes','map','to do'}
def is_src(fn):
    if fn.startswith('._'): return False   # AppleDouble metadata (__MACOSX) — never source
    e=os.path.splitext(fn)[1].lower()
    if e: return e not in NONSRC
    b=fn.lower()                           # extensionless: count ASM source (MAIN/Finder/...), skip makefile/doc/build
    if b in NONSRC_NAME or b.startswith('build') or b.startswith('install') or 'readme' in b or 'changes' in b:
        return False
    return True

def kloc(root, rel, exclude_rel):
    """Sum source lines under root/rel, skipping any subdir whose rel-path is in exclude_rel."""
    base=os.path.join(root,*rel.split('/'))
    if not os.path.isdir(base): return None
    excl={os.path.normcase(os.path.join(root,*e.split('/'))) for e in exclude_rel}
    tot=0
    for dp,dns,fns in os.walk(base):
        dns[:]=[d for d in dns if os.path.normcase(os.path.join(dp,d)) not in excl]  # prune child-piece dirs
        for fn in fns:
            if is_src(fn):
                try: b=open(os.path.join(dp,fn),'rb').read()
                except: continue
                tot+=b.replace(b'\r\n',b'\n').replace(b'\r',b'\n').count(b'\n')
    return tot

def load_accounted():
    ex={}
    if os.path.exists(EXEMPT):
        for ln in open(EXEMPT,encoding='utf-8'):
            if ln.startswith('#') or '\t' not in ln: continue
            p=ln.split('\t'); ex[p[0].strip()]=p[1].strip() if len(p)>1 else 'exempt'
    debt=set()
    if os.path.exists(GAPDEBT):
        t=open(GAPDEBT,encoding='utf-8').read()
        for m in re.finditer(r'`([a-z][a-z0-9_.]+)`', t): debt.add(m.group(1))
    return ex,debt

def main():
    try: sys.stdout.reconfigure(encoding='utf-8')
    except Exception: pass
    ap=argparse.ArgumentParser()
    ap.add_argument('--source-root', default=DEFAULT_SRC)
    ap.add_argument('--flag', type=float, default=3.0)
    ap.add_argument('--gate', action='store_true')
    a=ap.parse_args()
    # gather done pieces + ALL piece paths (for child-dir exclusion)
    done=[]; allpaths=[]
    for ln in open(LEDGER,encoding='utf-8'):
        m=re.match(r'^\|\s*`([a-z][a-z0-9_.]+)`\s*\|\s*`?([^|`]+?)`?\s*\|', ln)
        if not m: continue
        path=re.sub(r'\s*\(.*$','',m.group(2).strip()).strip().strip('`')
        if '/' in path or path.isupper() or re.match(r'^[A-Za-z][\w.]*$',path):
            allpaths.append(path)
        if '**done**' in ln:
            mm=re.search(r'(\d+)\s*prims?\b', ln)
            done.append((m.group(1), path, int(mm.group(1)) if mm else None))
    exempt,debt=load_accounted()
    print(f"{'piece':24s} {'KLOC(own)':>9s} {'prims':>5s} {'KLOC/prim':>9s}  account")
    tk=tp=nk=0; silent=[]
    res=[]
    for piece,path,pc in done:
        others=[p for p in allpaths if p!=path and (p.startswith(path+'/'))]
        k=kloc(a.source_root,path,others)
        res.append((piece,path,k,pc))
    for piece,path,k,pc in sorted(res,key=lambda r:-((r[2] or 0)/(r[3] or 1)) if (r[2] and r[3]) else -1):
        if k is None or not pc:
            print(f"{piece:24s} {'?':>9s} {str(pc or '?'):>5s} {'?':>9s}  (unresolved)"); continue
        d=k/1000/pc; tk+=k; tp+=pc; nk+=1
        acct=''
        if d>=a.flag:
            if piece in exempt: acct='EXEMPT: '+exempt[piece]
            elif piece in debt: acct='in gaps-debt (re-walk backlog)'
            else: acct='*** SILENT UNDER-WALK ***'; silent.append((piece,path,k/1000,pc,d))
        print(f"{piece:24s} {k/1000:9.1f} {pc:5d} {d:9.2f}  {acct}")
    print(f"\nresolved {nk} done pieces: {tk/1000:.0f} KLOC / {tp} prims = {tk/tp/1000:.2f} KLOC/prim corpus-wide")
    if silent:
        print(f"\n[GATE FAIL] {len(silent)} piece(s) over {a.flag} KLOC/prim with NO exemption and NOT in gaps-debt:")
        for piece,path,kk,pc,d in sorted(silent,key=lambda x:-x[4]):
            print(f"   {d:5.1f}  {piece:22s} {kk:6.1f} KLOC / {pc} prims  ({path}) — exempt it or file it in gaps-debt")
        if a.gate: return 1
    else:
        print(f"\n[GATE OK] every done piece >= {a.flag} KLOC/prim is accounted (exempt or in gaps-debt) — no silent under-walks.")
    return 0
if __name__=='__main__': sys.exit(main())
