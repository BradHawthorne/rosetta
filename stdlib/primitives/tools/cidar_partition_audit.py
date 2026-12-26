#!/usr/bin/env python
# -*- coding: utf-8 -*-
"""
cidar_partition_audit.py — the SOURCE-PARTITION completeness GUARDRAIL.

The coverage-audit checks how DENSELY each piece was walked; this checks whether
EVERY source file even BELONGS to a piece. It is the answer to "are we silently
omitting whole subdirectories?" — it FAILS (--gate) if any source file under the
reference tree is an ORPHAN: not under any ledger piece-path (done/pending/skipped)
AND not in the non-OS exclusion list (build/script/doc/packaging).

Annotation-aware: a ledger path cell like `GS.OS/Loader` (+ `ExpressLoad`) or
`GSToolbox/QD` (+ QDAlone, QDEquates) contributes ALL of its sub-paths, so covered
pieces are not mis-flagged. __MACOSX / ._* AppleDouble metadata is never source.

Usage:
  python tools/cidar_partition_audit.py            # report orphans
  python tools/cidar_partition_audit.py --gate     # exit 1 if any genuine orphan
"""
import os,re,sys,argparse
HERE=os.path.dirname(os.path.abspath(__file__)); ROOT=os.path.dirname(HERE)
REPO=os.path.dirname(os.path.dirname(ROOT))
DEFAULT_SRC=os.path.join(os.path.dirname(os.path.dirname(REPO)),'a2vga','_gsos_src','IIGS.601.SRC')
LEDGER=os.path.join(REPO,'docs','cidar','orchard-coverage-ledger.md')
NONSRC={'.daa','.lst','.makeout','.make','.obj','.rel','.lib','.load','.rom','.map','.log',
        '.res','.icon','.icons','.disk','.d','.txt','.me','.notes','.his','.history',
        '.revhist','.revisions','.1988','.todiskimage','.all'}
# dir-path substrings that are NOT distillable OS source (build infra / scripts / docs / packaging)
NONOS=('MakeFiles','/Scripts','InstallerScripts','ReadMeFiles','__MACOSX','GSInfo')  # GSInfo = Apple reference docs (memory maps/equates), not distillable source
# extensionless NON-source basenames (the GS/OS tree has extensionless ASM source like
# BASIC.SYSTEM/MAIN, A.U.G/Finder/Finder — those ARE source; makefiles/docs/build-scripts are not)
NONSRC_NAME={'makefile','make','makeout','readme','read.me','releasenotes','notes','map','to do'}
def is_src(fn):
    if fn.startswith('._'): return False                      # AppleDouble metadata
    e=os.path.splitext(fn)[1].lower()
    if e: return e not in NONSRC                              # extensioned: blocklist
    b=fn.lower()                                              # extensionless:
    if b in NONSRC_NAME or b.startswith('build') or b.startswith('install') or 'readme' in b or 'changes' in b:
        return False
    return True                                               # extensionless, not a known non-source -> source

def piece_paths():
    paths=set()
    for ln in open(LEDGER,encoding='utf-8'):
        m=re.match(r'^\|\s*`([a-z][a-z0-9_.]+)`\s*\|\s*([^|]+?)\s*\|', ln)
        if not m: continue
        cell=m.group(2)
        base=[b.replace(chr(92),'/').rstrip('/') for b in re.findall(r'`([^`]+)`', cell)]
        for b in base:
            if b and b!='source path': paths.add(b)
        mm=re.search(r'\(\+\s*([^)]+)\)', cell)   # (+ ExpressLoad, QDAlone) -> siblings of base
        if mm and base:
            parent='/'.join(base[0].split('/')[:-1])
            for x in re.split(r'[,/]', mm.group(1)):
                x=x.strip().strip('`')
                if x: paths.add((parent+'/'+x) if parent else x)
    return paths

def main():
    try: sys.stdout.reconfigure(encoding='utf-8')
    except Exception: pass
    ap=argparse.ArgumentParser()
    ap.add_argument('--source-root', default=DEFAULT_SRC)
    ap.add_argument('--gate', action='store_true')
    a=ap.parse_args()
    paths=piece_paths()
    total=0; orphan={}; nonos=0
    for dp,dns,fns in os.walk(a.source_root):
        dns[:]=[d for d in dns if d!='__MACOSX']
        rel=os.path.relpath(dp,a.source_root).replace(chr(92),'/'); rel='' if rel=='.' else rel
        srcs=[fn for fn in fns if is_src(fn)]
        if not srcs: continue
        total+=len(srcs)
        if any(rel==p or rel.startswith(p+'/') for p in paths): continue
        if any(h in ('/'+rel+'/') or h in rel for h in NONOS): nonos+=len(srcs); continue
        orphan[rel or '(root)']=srcs
    norph=sum(len(v) for v in orphan.values())
    print(f"piece-paths (annotation-aware): {len(paths)}   total source files: {total}")
    print(f"non-OS excluded (build/script/doc): {nonos}")
    print(f"GENUINE ORPHAN source files (no piece, not non-OS): {norph}")
    for d,ss in sorted(orphan.items(),key=lambda x:-len(x[1])):
        print(f"   {len(ss):3d}  {d}   e.g. {ss[:3]}")
    if norph:
        print(f"\n[GATE FAIL] {norph} source file(s) belong to NO piece and are not excluded —")
        print("            add a ledger piece (or a documented non-OS exclusion) for each.")
        if a.gate: return 1
    else:
        print("\n[GATE OK] every source file belongs to a piece or a documented non-OS exclusion — no silent omissions.")
    return 0
if __name__=='__main__': sys.exit(main())
