#!/usr/bin/env python3
"""Name the relocation sites a decompile INVENTS, and what sits near them.

Ledger DSM-57/DSM-60.  `scripts/reloc_fidelity.py` reports totals across the
corpus -- kept / lost / invented -- which is the right shape for a gate and the
wrong shape for a diagnosis: it says a number moved, not which offsets moved or
what they collide with.  This runs the same assemble -> decompile -> reassemble
cycle for ONE module and prints every invented site with the original records
within four bytes of it.

    python scripts/reloc_invented_sites.py --build <dir> --module PrintMgr_printmgr

An "invented" site is `(segment, offset)` the reassembly relocates and the
original does not.  DSM-39 is why that is measured by SITE and not by record
count: a decompile that emits `DW <segment name>` for a stored $0000 fabricates
a live pointer where the original held a literal, and by record count that is
indistinguishable from fidelity.

WHAT THIS ALREADY FOUND, and could not have been seen from the totals: with
4-byte relocation fields enabled, the invented sites sit INSIDE the original's
own 4-byte records -- `$00C9` within the record at `$00C7`, and the same shape
at `$012C` and `$0154` in `PrintMgr/printmgr`.  Lost and invented are one
phenomenon there, not two.  Two candidate mechanisms have been tested and
REJECTED: the emitted field is not mis-keyed to a window start (both record
lookups match `flat == offset` and `size == len` exactly), and the assembler is
not at fault (`dl &SEGREF(...)` emits exactly one `$F6 cINTERSEG size=4` at the
right offset).  Deferring the emitter's `spans_label` veto to the record, and
declining labels strictly inside a relocated field, both left the count
unchanged -- so the labels come from a pass earlier than either.

This file exists because the measurement that produced ORCA-02's headline
number was a throwaway script, and the number outlived it by months in five
files that nothing could reproduce.  An instrument worth using twice belongs in
the tree.
"""
import argparse
import os, re, subprocess, sys, tempfile


def _args():
    ap = argparse.ArgumentParser()
    ap.add_argument('--build', required=True,
                    help='directory holding the built asmiigs/deasmiigs/dumpiigs')
    ap.add_argument('--all', action='store_true',
                    help='scan every corpus module and report how many invented sites fall inside an original record')
    ap.add_argument('--module', default='',
                    help='corpus module key, e.g. PrintMgr_printmgr')
    a = ap.parse_args()
    return a
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import corpus_location
import omf_sites
SRC = corpus_location.find_corpus()
ORCA = corpus_location.find_orca()
if not (SRC and ORCA):
    print(corpus_location.missing_message())
    raise SystemExit(77)
GT = os.path.join(SRC, "GSToolbox")
ARGS = _args()
SCRB, target = ARGS.build, ARGS.module
asm = os.path.join(SCRB, "apps/asmiigs/asmiigs.exe")
dea = os.path.join(SCRB, "apps/deasmiigs/deasmiigs.exe")
dmp = os.path.join(SCRB, "apps/dumpiigs/dumpiigs.exe")
# MUST match reloc_fidelity.py exactly.  A narrower include path assembles a
# DIFFERENT object, and this instrument exists to explain that harness's
# numbers -- with four directories missing it reported 5 invented sites where
# the harness reported 16 for the same module, which would send a reader
# chasing a discrepancy that is entirely in the measuring apparatus.
ordered = [os.path.join(ORCA, "AInclude"), os.path.join(ORCA, "AppleUtil"),
           os.path.join(ORCA, "m2defs"), os.path.join(SRC, "GS.OS", "Common"),
           os.path.join(SRC, "A.U.G", "Finder"),
           os.path.join(SRC, "GS.OS", "NetBoot", "Console"),
           os.path.join(SRC, "GS.OS", "NetBoot", "Logon"), SRC, GT]
inc = []
for d in ordered:
    if os.path.isdir(d): inc += ["-I", d]
# The site parser is SHARED with reloc_fidelity.py (`omf_sites.py`), not
# lifted from it.  A near-miss here is invisible and expensive: an earlier
# version of this file matched no segment header at all, so every site
# collapsed into one pseudo-segment and offsets from different segments
# silently merged; and until ledger TST-15 both copies of the regex ignored
# every site a `$F7` SUPER record carries, so this instrument reported
# "invented" for sites the original relocated.  Each value is
# (kind, size, shift, packed): kind R = same-segment, I = intersegment.
def sites(path):
    return omf_sites.reloc_sites(dmp, path)

if ARGS.all:
    # Aggregate.  The per-module view showed invented sites sitting INSIDE the
    # original's 4-byte records; this asks how general that is across the whole
    # corpus, because a pattern in one module is an anecdote.
    mods = []
    for root, _, files in os.walk(GT):
        for f in files:
            if f.lower().endswith((".asm", ".aii", ".src", ".macros")):
                mods.append(os.path.join(root, f))
    tot = inside4 = inside_any = 0
    td2 = tempfile.mkdtemp()
    for m in sorted(mods):
        n = os.path.splitext(os.path.relpath(m, GT))[0].replace(os.sep, "_")
        o = os.path.join(td2, n + ".omf")
        sfile = os.path.join(td2, n + ".s")
        r = os.path.join(td2, n + ".rt.omf")
        if subprocess.run([asm, m, "-o", o] + inc + ["-I", os.path.dirname(m)],
                          capture_output=True, timeout=300).returncode != 0:
            continue
        if subprocess.run([dea, o, "-o", sfile], capture_output=True,
                          timeout=180).returncode != 0:
            continue
        if subprocess.run([asm, sfile, "-o", r], capture_output=True,
                          timeout=300).returncode != 0:
            continue
        A, B = sites(o), sites(r)
        for k in set(B) - set(A):
            tot += 1
            seg, off = k
            for d in range(1, 4):
                if (seg, off - d) in A:
                    sz = A[(seg, off - d)][1]
                    if off - d + sz > off:
                        inside_any += 1
                        if sz >= 4:
                            inside4 += 1
                    break
    print("invented sites, whole corpus     : %d" % tot)
    print("  falling INSIDE an original rec : %d (%.0f%%)"
          % (inside_any, 100.0 * inside_any / max(tot, 1)))
    print("  ...specifically a 4-BYTE record: %d (%.0f%%)"
          % (inside4, 100.0 * inside4 / max(tot, 1)))
    raise SystemExit(0)

hit = None
for root, _, files in os.walk(GT):
    for f in files:
        p = os.path.join(root, f)
        n = os.path.splitext(os.path.relpath(p, GT))[0].replace(os.sep, "_")
        if n == target: hit = p
assert hit, "module not found"
td = tempfile.mkdtemp()
omf = os.path.join(td, "a.omf"); s = os.path.join(td, "a.s"); rt = os.path.join(td, "a.rt.omf")

def _step(what, argv):
    """Fail LOUDLY.  Without this the script reported `0 invented` for a module
    whose assemble had failed -- both site sets empty, difference empty, and a
    clean zero that looks like good news.  An instrument that returns 0 on a
    broken run is worse than no instrument: it was reporting 0 for
    MediaCtlTool_MediaCtrlMgr while the harness reported 24."""
    r = subprocess.run(argv, capture_output=True, text=True, errors="replace",
                       timeout=300)
    if r.returncode != 0:
        print("FAILED at %s (exit %d)" % (what, r.returncode))
        tail = (r.stderr or r.stdout or "").strip().splitlines()[-6:]
        for line in tail:
            print("    " + line)
        raise SystemExit(2)
    return r

_step("assemble original", [asm, hit, "-o", omf] + inc + ["-I", os.path.dirname(hit)])
_step("decompile", [dea, omf, "-o", s])
_step("reassemble", [asm, s, "-o", rt])
a, b = sites(omf), sites(rt)
_, _, made, wrong = omf_sites.compare(a, b)
print("invented sites in %s: %d" % (target, len(made)))
# Print them ALL.  A silent [:12] cap made two lists of 18 sites look like a
# two-line difference, which is the same class of defect as the silent zero
# this file already carries a row for (DSM-61).
for k in made:
    seg, off = k
    print("  seg %d off $%04X  emitted %s" % (seg, off, omf_sites.sig_str(b[k])))
    for d in (-4,-3,-2,-1,1,2,3,4):
        if (seg, off+d) in a:
            print("        original has a record at off$%04X (%s), %+d away"
                  % (off+d, omf_sites.sig_str(a[(seg,off+d)]), d))
# Ledger DSM-77.  A site relocated on both sides but not the same way is a
# WRONG reference, not a kept one -- an INTERSEG re-emitted as a local RELOC
# names an offset of another segment in this one's address space.
if wrong:
    print("wrong-kind sites in %s: %d" % (target, len(wrong)))
    for k in wrong:
        print("  seg %d off $%04X  %s -> %s"
              % (k[0], k[1], omf_sites.sig_str(a[k]), omf_sites.sig_str(b[k])))
