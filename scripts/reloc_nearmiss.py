"""Which modules are CLOSEST to round-tripping perfectly.  Ledger DSM-74.

`deasmiigs_linked_roundtrip` is per-module and conjunctive: a module counts only
when its LAST missing relocation is recovered (DSM-33).  So the aggregate
"missing" count and the arbiter reward different work -- a module sitting at one
missing relocation is worth more than fifty recovered inside a module that has
two hundred and will still fail.

This lists modules by distance from zero, which a class-size ranking cannot
show, and answers the question "is the arbiter about to move" that went
unanswered while linked identity sat at 42 through five consecutive fixes.

Distance is every site that breaks linked identity: MISSING, WRONG KIND and
WRONGLY ADDED (`omf_sites.compare`).  Ledger TST-15: the sites are read with
`$F7` SUPER page lists expanded, the same view deasmiigs has; before that a
module could sit here as "perfect" while losing sixteen packed relocations.

    python scripts/reloc_nearmiss.py --build <dir>

Needs the GS/OS corpus (scripts/fetch_prereqs.py --fetch) and ORCA's includes,
the same set `reloc_fidelity.py` assembles with; exits 77 without them.
"""

import argparse
import os, subprocess, sys, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import corpus_location, omf_sites
SRC = corpus_location.find_corpus(); ORCA = corpus_location.find_orca()
if not (SRC and ORCA):
    print(corpus_location.missing_message())
    raise SystemExit(77)
GT = os.path.join(SRC, "GSToolbox")
_ap = argparse.ArgumentParser()
_ap.add_argument("--build", required=True,
                 help="directory holding the built asmiigs/deasmiigs/dumpiigs")
_ap.add_argument("--within", type=int, default=4,
                 help="list modules at most this far from perfect (default 4)")
_args = _ap.parse_args()
B = _args.build
asm=os.path.join(B,"apps/asmiigs/asmiigs.exe"); dea=os.path.join(B,"apps/deasmiigs/deasmiigs.exe")
dmp=os.path.join(B,"apps/dumpiigs/dumpiigs.exe")
inc=[]
for d in [os.path.join(ORCA,"AInclude"),os.path.join(ORCA,"AppleUtil"),os.path.join(ORCA,"m2defs"),
          os.path.join(SRC,"GS.OS","Common"),os.path.join(SRC,"A.U.G","Finder"),
          os.path.join(SRC,"GS.OS","NetBoot","Console"),os.path.join(SRC,"GS.OS","NetBoot","Logon"),SRC,GT]:
    if os.path.isdir(d): inc += ["-I", d]
mods=[]
for root,_,files in os.walk(GT):
    for f in files:
        if f.lower().endswith((".asm",".aii",".src",".macros")): mods.append(os.path.join(root,f))
td=tempfile.mkdtemp(); near=[]; zero=0
for m in sorted(mods):
    n=os.path.splitext(os.path.relpath(m,GT))[0].replace(os.sep,"_")
    omf=os.path.join(td,n+".omf"); s=os.path.join(td,n+".s"); rt=os.path.join(td,n+".rt.omf")
    if subprocess.run([asm,m,"-o",omf]+inc+["-I",os.path.dirname(m)],capture_output=True,timeout=300).returncode: continue
    if subprocess.run([dea,omf,"-o",s],capture_output=True,timeout=180).returncode: continue
    if subprocess.run([asm,s,"-o",rt],capture_output=True,timeout=300).returncode: continue
    A,Bs=omf_sites.reloc_sites(dmp,omf),omf_sites.reloc_sites(dmp,rt)
    correct, miss, added, wrong = omf_sites.compare(A, Bs)
    dist = len(miss) + len(wrong) + len(added)
    if not dist: zero += 1; continue
    if dist <= _args.within:
        kinds = ";".join("%s@%d:%04X" % (omf_sites.sig_str(A[k]),k[0],k[1]) for k in miss)
        kinds += "".join(";WRONG %s>%s@%d:%04X" % (omf_sites.sig_str(A[k]),omf_sites.sig_str(Bs[k]),k[0],k[1]) for k in wrong)
        kinds += "".join(";ADDED %s@%d:%04X" % (omf_sites.sig_str(Bs[k]),k[0],k[1]) for k in added)
        near.append((dist, n, kinds.lstrip(";")))
near.sort()
print("modules with ZERO missing/wrong/added (already perfect): %d" % zero)
print("modules within %d of perfect: %d" % (_args.within, len(near)))
for c,n,k in near[:16]:
    print("   %-38s %d   %s" % (n, c, k[:90]))
