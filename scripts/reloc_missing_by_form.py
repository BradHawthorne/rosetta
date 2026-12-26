#!/usr/bin/env python3
"""For every MISSING relocation site across the corpus: what did the decompile
emit at that offset?  Ledger DSM-84.

`reloc_fidelity.py` says a number moved and `reloc_nearmiss.py` says which
modules are close; neither says what KIND of line the reassembly holds where a
relocation was lost.  This maps each missing site to the reassembly's listing
line at that offset and buckets by form -- `DW`, `DB`, `IMM:lda`, `IDX:sta`,
`JMP:jsr`, `IMM:brk` (data decoded as code) -- with the record's signature.

The first run put 537 of 1851 misses on `DW` lines, 382 of them four-byte
records emitted as word pairs (DSM-84), 176 in `DB` runs, 131 on `lda tbl,X`
(DSM-83): three levers chosen by measurement in one afternoon.

    python scripts/reloc_missing_by_form.py --build <dir>

Needs the GS/OS corpus and ORCA's includes, like reloc_fidelity.py; exits 77
without them.
"""
import argparse
import os, re, subprocess, sys, tempfile, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import corpus_location, omf_sites

_ap = argparse.ArgumentParser()
_ap.add_argument("--build", required=True,
                 help="directory holding the built asmiigs/deasmiigs/dumpiigs")
_ap.add_argument("--top", type=int, default=30)
_args = _ap.parse_args()
B = _args.build
asm = os.path.join(B, "apps/asmiigs/asmiigs.exe"); dea = os.path.join(B, "apps/deasmiigs/deasmiigs.exe")
dmp = os.path.join(B, "apps/dumpiigs/dumpiigs.exe")
SRC = corpus_location.find_corpus(); ORCA = corpus_location.find_orca()
if not (SRC and ORCA):
    print(corpus_location.missing_message())
    raise SystemExit(77)
GT = os.path.join(SRC, "GSToolbox")
inc = []
for d in [os.path.join(ORCA, "AInclude"), os.path.join(ORCA, "AppleUtil"), os.path.join(ORCA, "m2defs"),
          os.path.join(SRC, "GS.OS", "Common"), os.path.join(SRC, "A.U.G", "Finder"),
          os.path.join(SRC, "GS.OS", "NetBoot", "Console"), os.path.join(SRC, "GS.OS", "NetBoot", "Logon"), SRC, GT]:
    if os.path.isdir(d): inc += ["-I", d]
mods = sorted(os.path.join(r, f) for r, _, fs in os.walk(GT) for f in fs if f.lower().endswith(".asm"))

LINE_RE = re.compile(r"^\s*(\d+)\s+([0-9A-Fa-f]{6})\s(.*)$")
NOOFF_RE = re.compile(r"^\s*(\d+)\s{2,}(\S.*)$")
BYTES_RE = re.compile(r"^((?:[0-9A-Fa-f]{2} )+)")
SEGSTART_RE = re.compile(r"^(\S+)\s+(PROC|START|DATA|PRIVATE|PRIVDATA)\b", re.I)


CONT_RE = re.compile(r"^\s+([0-9A-Fa-f]{6})\s((?:[0-9A-Fa-f]{2} ?)+)\s*$")


def last_pass(lst):
    passes, cur, prev = [], [], -1
    for raw in lst.splitlines():
        m = LINE_RE.match(raw)
        if m:
            no = int(m.group(1)); rest = m.group(3); bm = BYTES_RE.match(rest)
            nb = len(bm.group(1).split()) if bm else 0
            src = (rest[bm.end():] if bm else rest).rstrip()
            rec = [no, int(m.group(2), 16), nb, src]
        else:
            c = CONT_RE.match(raw)
            if c and cur:
                cur[-1][2] += len(c.group(2).split())
                continue
            m = NOOFF_RE.match(raw)
            if not m: continue
            no = int(m.group(1)); rec = [no, None, 0, m.group(2).rstrip()]
        if no < prev and cur: passes.append(cur); cur = []
        prev = no; cur.append(rec)
    if cur: passes.append(cur)
    return passes[-1] if passes else []


def form_of(src):
    """Classify a listing source line."""
    body = src
    if src and not src[0].isspace():
        parts = src.split(None, 1)
        body = parts[1] if len(parts) > 1 else ""
    m = re.match(r"^\s*(\S+)\s*(.*)$", body)
    if not m: return "?"
    op, rest = m.group(1).upper(), m.group(2)
    if op in ("DB", "DC.B", "DFB"): return "DB"
    if op in ("DW", "DC.W", "DA"): return "DW"
    if op in ("DL", "ADRL", "DC.L", "ADR"): return "DL"
    if op in ("ASC", "STR", "DCI", "STRL"): return "STR"
    if op in ("DS", "DS.B"): return "DS"
    if rest.startswith("#"):
        return "IMM:" + op.lower()
    if op.lower() in ("jmp", "jsr", "jsl", "jml"): return "JMP:" + op.lower()
    if rest.startswith("(") or rest.startswith("["): return "IND:" + op.lower()
    if "," in rest: return "IDX:" + op.lower()
    if rest.startswith(">"): return "LONG:" + op.lower()
    return "ABS:" + op.lower()


by_form = collections.Counter(); by_form_kind = collections.Counter()
examples = collections.defaultdict(list)
total_missing = 0
with tempfile.TemporaryDirectory() as td:
    for m in mods:
        name = os.path.splitext(os.path.relpath(m, GT))[0].replace(os.sep, "_")
        omf = os.path.join(td, name + ".omf"); s = os.path.join(td, name + ".s")
        rt = os.path.join(td, name + ".rt.omf"); lst = os.path.join(td, name + ".lst")
        if subprocess.run([asm, m, "-o", omf] + inc + ["-I", os.path.dirname(m)], capture_output=True, timeout=300).returncode: continue
        if subprocess.run([dea, omf, "-o", s], capture_output=True, timeout=180).returncode: continue
        if subprocess.run([asm, s, "-o", rt, "-l", lst], capture_output=True, timeout=300).returncode: continue
        a = omf_sites.reloc_sites(dmp, omf); b = omf_sites.reloc_sites(dmp, rt)
        correct, missing, added, wrong = omf_sites.compare(a, b)
        if not missing: continue
        recs = last_pass(open(lst, encoding="latin-1").read())
        # per-segment list of (offset, nbytes, src)
        segs = []; cur = None
        for no, off, nb, src in recs:
            if SEGSTART_RE.match(src):
                cur = []; segs.append(cur); continue
            if off is None or cur is None or nb == 0: continue
            cur.append((off, nb, src))
        # dumpiigs segment 0 is ~MAIN (not in the listing as a PROC) -> listing segment i-1
        for (seg, off) in missing:
            total_missing += 1
            li = seg - 1
            form = "?"
            if 0 <= li < len(segs):
                for (o, nb, src) in segs[li]:
                    if o <= off < o + max(nb, 1):
                        form = form_of(src); break
                    if o > off: break
            kind = omf_sites.sig_str(a[(seg, off)][:3] + (False,))
            by_form[form] += 1; by_form_kind[(form, kind)] += 1
            if len(examples[form]) < 3:
                examples[form].append("%s seg%d+$%04X %s" % (name, seg, off, kind))
print("missing sites classified:", total_missing)
for f, n in by_form.most_common(_args.top):
    kinds = ", ".join("%s %d" % (k, c) for (ff, k), c in by_form_kind.most_common() if ff == f)
    print("  %-14s %5d   %s" % (f, n, kinds))
    for e in examples[f][:2]:
        print("        e.g. " + e)
