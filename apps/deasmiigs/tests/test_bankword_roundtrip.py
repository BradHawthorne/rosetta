#!/usr/bin/env python3
"""The BANK WORD of an address must come back as the bank word, a relocated
16-bit immediate must come back relocated, and a foreign offset must not be
looked up at home.  Ledger DSM-80, DSM-81 and DSM-77.

DSM-80.  `PushLong #Label` assembles to `pea ^Label` / `pea Label`: two
`cRELOC size=2` records, the first with `shift=-16`.  asmiigs stores the
UNSHIFTED offset in both fields, so the two operands are byte-identical and
only the record's shift tells them apart.  deasmiigs recorded only shift-0
sites, saw the value, named it, and emitted `pea Label` for both -- which
reassembles to two shift-0 records.  The linker then patches the LOW word of
the address where the program pushes its BANK.  Code bytes identical, linked
image wrong, and until TST-15 the site gate scored the wrong-shift record as
CORRECT.  361 such sites across the corpus.  The intersegment half needed the
assembler to learn `^&SEGREF(seg,off)` first (150 sites, in code and in
tables).

DSM-81.  A 16-bit immediate the object relocates -- `lda #table`,
`ldx #string` -- was always emitted as a literal, so every one was a lost
relocation.  A record that STARTS at the operand with its size names the
target; nothing is inferred from the bytes.

DSM-77.  When the object says an operand points into another segment and
`&SEGREF` cannot say so (segment 1 is `~MAIN`, which the emitted source never
defines), the paths fell through to a LOCAL lookup of the stored value -- an
offset in the TARGET segment, so the wrong address space -- and offset 0 is
nearly always labelled, because it is the PROC's own name.  `QD/regions` had
Apple's `jsl PRgn` come back as a call to the enclosing routine.

Asserted on the RECORDS and the BYTES together: the bytes are identical either
way (that is the point), so the records are the only witness.

  * the reassembled cRELOC set equals the original's, shift included;
  * the reassembled cINTERSEG set equals the original's, including references
    into implicit segment 1 and one-byte bank fields;
  * the code bytes of the PROC are unchanged.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

# `m1lbl` sits at offset 0 of ~MAIN, so the INTERSEG record's stored offset is
# 0 -- and offset 0 of SEGA is SEGA itself, which is the DSM-77 trap exactly.
SRC = """         MACHINE 65816
m1lbl    RTL
SEGA     PROC
         CLC
         XCE
         REP  #$30
         LONGA ON
         LONGI ON
         PEA  ^tgt
         PEA  tgt
         LDA  #^tgt
         LDX  #^tgt
         LDA  #tgt
         PEA  ^far
         PEA  far
         LDA  #^far
         LDA  #far
         JSL  m1lbl
         SEP  #$20
         LONGA OFF
         LDA  #^tgt
         LDA  #^far
         LDA  #^m1lbl
         REP  #$20
         LONGA ON
         RTL
tgt      DB   $AA,$BB
         DW   ^far
         DW   far
         ENDP
SEGB     PROC
         ENTRY far
         DB   1,2,3
far      DB   4,5
         RTL
         ENDP
"""

RELOC_RE = re.compile(r"cRELOC\s+size=(\d+)\s+shift=(-?\d+)\s+off=\$([0-9A-Fa-f]+)\s+val=\$([0-9A-Fa-f]+)")
INTER_RE = re.compile(r"cINTERSEG\s+size=(\d+)\s+shift=(-?\d+)\s+off=\$([0-9A-Fa-f]+)\s+seg=(\d+)\s+segoff=\$([0-9A-Fa-f]+)")
SEG_RE = re.compile(r"^  segment (\d+) .*name=\"([^\"]*)\"")


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace")


def records(dumpiigs, path, segname):
    """cRELOC and cINTERSEG records of the named segment."""
    relocs, inters, cur = [], [], None
    for line in run([dumpiigs, path]).stdout.splitlines():
        m = SEG_RE.match(line)
        if m:
            cur = m.group(2)
            continue
        if cur != segname:
            continue
        m = RELOC_RE.search(line)
        if m:
            relocs.append((int(m.group(1)), int(m.group(2)), int(m.group(3), 16), int(m.group(4), 16)))
        m = INTER_RE.search(line)
        if m:
            inters.append((int(m.group(1)), int(m.group(2)), int(m.group(3), 16), int(m.group(4)), int(m.group(5), 16)))
    return sorted(relocs), sorted(inters)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    args = ap.parse_args()

    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "..", "..", "scripts"))
    from corpus_roundtrip import segment_code  # noqa: E402

    fails = []
    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "bw.s")
        omf = os.path.join(td, "bw.omf")
        out = os.path.join(td, "back.s")
        rt = os.path.join(td, "back.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        r = run([args.asmiigs, s, "-o", omf])
        if r.returncode != 0:
            print("FAIL: fixture did not assemble\n" + r.stdout + r.stderr)
            return 1
        rel_a, int_a = records(args.dumpiigs, omf, "SEGA")
        bank = [x for x in rel_a if x[1] == -16]
        if len(bank) != 4 or len(rel_a) != 6:
            print("FAIL: the fixture should produce four shift=-16 and two shift=0 "
                  "cRELOC in SEGA, got %r -- it no longer exercises DSM-80/81" % (rel_a,))
            return 1
        ibank = [x for x in int_a if x[1] == -16]
        into1 = [x for x in int_a if x[3] == 1]
        if len(int_a) != 9 or len(ibank) != 5 or len(into1) != 2:
            print("FAIL: the fixture should produce nine cINTERSEG in SEGA, five of "
                  "them shift=-16 and two into segment 1, got %r" % (int_a,))
            return 1
        expected_int = int_a
        jsl_site = next(x[2] for x in into1 if x[0] == 3)

        r = run([args.deasmiigs, omf, "-o", out])
        if r.returncode != 0:
            print("FAIL: deasmiigs refused the fixture\n" + r.stdout + r.stderr)
            return 1
        r = run([args.asmiigs, out, "-o", rt])
        if r.returncode != 0:
            print("FAIL: emitted source did not reassemble\n" + r.stdout + r.stderr)
            return 1
        rel_b, int_b = records(args.dumpiigs, rt, "SEGA")

        if rel_b != rel_a:
            fails.append("the cRELOC records changed across the round trip (DSM-80: "
                         "a bank word re-emitted as a low word looks like a shift=-16 "
                         "record coming back as shift=0; DSM-81: a relocated 16-bit "
                         "immediate emitted as a literal is a record gone)\n"
                         "    original    %r\n    reassembled %r" % (rel_a, rel_b))
        if int_b != expected_int:
            fails.append("the cINTERSEG records changed across the round trip (DSM-80: "
                         "`^&SEGREF` carries the bank word of a foreign address in "
                         "code, immediates and tables; the implicit segment-1 "
                         "anchor must preserve its references too)\n"
                         "    expected    %r\n    reassembled %r" % (expected_int, int_b))
        wrong = [x for x in rel_b if x[2] == jsl_site]
        if wrong:
            fails.append("the `jsl m1lbl` operand at $%04X came back as a LOCAL "
                         "relocation %r (DSM-77): the stored offset belongs to "
                         "segment 1 and was looked up in SEGA's address space"
                         % (jsl_site, wrong))
        ca = segment_code(omf); cb = segment_code(rt)
        sa = next((d for n, d in ca if n == "SEGA"), None) if ca else None
        sb = next((d for n, d in cb if n == "SEGA"), None) if cb else None
        if sa is None or sb is None:
            fails.append("SEGA not found in one of the objects")
        elif sa != sb:
            fails.append("SEGA's code bytes changed\n    original    %s\n    reassembled %s"
                         % (sa.hex(), sb.hex()))
        if fails:
            text = open(out, encoding="utf-8", errors="replace").read()
            for line in text.splitlines():
                l = line.lower()
                if "pea" in l or "#" in l or "jsl" in l or "dw" in l:
                    print("    " + line.rstrip())

    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: bank-word relocations keep their shift across the round trip, "
          "relocated immediates come back relocated, and a foreign offset is not "
          "looked up at home")
    return 0


if __name__ == "__main__":
    sys.exit(main())
