#!/usr/bin/env python3
"""A relocated field inside a data run must survive.  Ledger DSM-51.

A `DB` directive carries no relocation, so a byte run that swallows a relocated
field drops it silently: the bytes come back identical and the image loads with a
fixed address where the original had a patch site.  Every byte-level round-trip
measure in this tree is blind to it, which is why it outlived DSM-32 and DSM-50.

Measured before the fix, across the GS/OS toolbox corpus: **8132 relocated bytes**
were emitted inside `DB` runs -- 1390 of them starting a 2-byte INTERSEG site,
207 a 3-byte one, and 1131 covered bytes belonging to intra-segment `cRELOC`
sites.  Fixing the first two took relocation sites kept from 5979 to **7475**.

The fixture puts a 2-byte field between two runs of `$FF`, which is what it takes
to land in the generic byte-run path -- a segment of plausible-looking code bytes
is decoded as code instead and never reaches it.  The 3-byte (`ADR`) width is
deliberately NOT fixtured here: no filler byte tried put it in the data path at
this size, because shifting the field by one byte re-aligns the surrounding fill
into a long-addressed instruction that swallows it.  That width is covered from
the other side by `asmiigs_adr_reloc`, which asserts `ADR &SEGREF(...)` emits a
`cINTERSEG size=3`, and it does fire on real input -- `MediaCtrlMgr` emits five.

Three things are asserted, and the second and third are the guards that
measuring this produced:

  * the field comes back as an INTERSEG record identical to the original;
  * the surrounding `DB` runs are still emitted, so the fix splits the run
    rather than replacing it -- and the segment's BYTES are unchanged, because a
    field is only emitted this way when the stored value already matches
    (DSM-49's guard, reused);
  * deasmiigs does not refuse its own output.  The first version of the fix made
    three real modules unrecoverable (`MediaCtrlMgr`, `printmgr`,
    `PrinterDrivers/LW/lw`) by emitting a field across a branch target --
    `bpl loc_001736` with nothing at $001736 -- because the orphan walk
    simulates the emitter's walk and a skip the emitter makes and the walk does
    not is a label the two disagree about (DSM-44).  A field is one directive
    and must not span a label, the same rule DSM-27 applies to instructions.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

FILL = "         DB    $FF,$FF,$FF,$FF,$FF,$FF\n"

SRC = ("""         MACHINE 65816
         LONGA OFF
         LONGI OFF
SEGA     PROC
         RTL
         ENDP
DATA     PROC
""" + FILL
     + "         DW    &SEGREF(SEGB,$0004)\n"
     + FILL
     + """         ENDP
SEGB     PROC
         DB    $11,$22,$33,$44
tgt      DB    $AA,$BB
         RTL
         ENDP
""")

# Ledger DSM-52: the intra-segment half.  A `$F5` cRELOC states its target as a
# segment-relative value, so unlike DSM-50's indexed-operand case there is
# nothing to infer -- the record says which address it is.  `tgt` is in the same
# segment, so no ENTRY and no `&SEGREF`: the field must come back as a plain
# label reference, which is what makes the assembler re-emit the cRELOC.
INTRA_SRC = ("""         MACHINE 65816
         LONGA OFF
         LONGI OFF
SEGA     PROC
         RTL
         ENDP
DATA     PROC
""" + FILL
     + "         DW    tgt\n"
     + FILL
     + """tgt      DB    $AA,$BB
         ENDP
""")

RELOC_RE = re.compile(
    r"cRELOC\s+size=(\d+)\s+shift=(-?\d+)\s+off=\$([0-9A-Fa-f]+)"
    r"\s+val=\$([0-9A-Fa-f]+)")

REC_RE = re.compile(
    r"cINTERSEG\s+size=(\d+)\s+shift=(-?\d+)\s+off=\$([0-9A-Fa-f]+)"
    r"\s+seg=(\d+)\s+segoff=\$([0-9A-Fa-f]+)")


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace")


def records(dumpiigs, path):
    return sorted(REC_RE.findall(run([dumpiigs, path]).stdout))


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
        s = os.path.join(td, "dr.s")
        omf = os.path.join(td, "dr.omf")
        out = os.path.join(td, "back.s")
        rt = os.path.join(td, "back.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)

        r = run([args.asmiigs, s, "-o", omf])
        if r.returncode != 0:
            print("FAIL: fixture did not assemble\n" + r.stdout + r.stderr)
            return 1
        before = records(args.dumpiigs, omf)
        if len(before) != 1:
            print("FAIL: the fixture should carry exactly one INTERSEG record, "
                  "got %d: %r" % (len(before), before))
            return 1

        r = run([args.deasmiigs, omf, "-o", out])
        if r.returncode != 0:
            print("FAIL: deasmiigs refused the fixture -- see DSM-44/DSM-51, a "
                  "field emitted across a label leaves it undefined\n"
                  + r.stdout + r.stderr)
            return 1

        text = open(out, encoding="utf-8", errors="replace").read()
        # Line-based, because `DATA` appears both as the PROC label and as
        # a label inside the segment; splitting on the string grabs neither.
        body, inside = [], False
        for ln in text.splitlines():
            if ln.startswith("DATA") and "PROC" in ln:
                inside = True
                continue
            if inside:
                if "ENDP" in ln:
                    break
                body.append(ln)
        data_seg = "\n".join(body)
        if data_seg.count("&SEGREF(") < 1:
            fails.append("the DATA segment emitted no &SEGREF field -- the "
                         "relocated field is still being swallowed by a DB run "
                         "(DSM-51).  DATA segment:\n%s"
                         % data_seg[:400])
        if "DB " not in data_seg:
            fails.append("no DB run survives in the DATA segment, so the fix "
                         "replaced the run instead of splitting it; the fixture "
                         "no longer exercises the intended path")

        r = run([args.asmiigs, out, "-o", rt])
        if r.returncode != 0:
            print("FAIL: emitted source did not reassemble\n"
                  + r.stdout + r.stderr)
            return 1

        after = records(args.dumpiigs, rt)
        if before != after:
            fails.append("the INTERSEG records changed across the round trip.\n"
                         "    original    %r\n    reassembled %r"
                         % (before, after))

        a, b = segment_code(omf), segment_code(rt)
        if not a or not b:
            fails.append("object unreadable")
        elif [d for _, d in a] != [d for _, d in b]:
            fails.append("the segment BYTES changed.  A field is only emitted "
                         "as &SEGREF when the stored value already matches, so "
                         "this must move no data (DSM-49's guard)")

        # --- DSM-52: the intra-segment half -----------------------------
        s2 = os.path.join(td, "intra.s")
        omf2 = os.path.join(td, "intra.omf")
        out2 = os.path.join(td, "intra_back.s")
        rt2 = os.path.join(td, "intra_back.omf")
        with open(s2, "w", newline="\n") as fh:
            fh.write(INTRA_SRC)
        r = run([args.asmiigs, s2, "-o", omf2])
        if r.returncode != 0:
            print("FAIL: intra fixture did not assemble\n" + r.stdout + r.stderr)
            return 1
        before2 = sorted(RELOC_RE.findall(run([args.dumpiigs, omf2]).stdout))
        if len(before2) != 1:
            print("FAIL: the intra fixture should carry exactly one cRELOC, "
                  "got %d: %r" % (len(before2), before2))
            return 1

        r = run([args.deasmiigs, omf2, "-o", out2])
        if r.returncode != 0:
            print("FAIL: deasmiigs refused the intra fixture\n"
                  + r.stdout + r.stderr)
            return 1
        r = run([args.asmiigs, out2, "-o", rt2])
        if r.returncode != 0:
            print("FAIL: intra source did not reassemble\n"
                  + r.stdout + r.stderr)
            return 1
        after2 = sorted(RELOC_RE.findall(run([args.dumpiigs, rt2]).stdout))
        if before2 != after2:
            fails.append("the intra-segment cRELOC did not survive the round "
                         "trip (DSM-52).  A `$F5` record STATES its target, so "
                         "emitting a label reference here infers nothing -- "
                         "which is what separates it from the indexed-operand "
                         "lookup DSM-50 measured as harmful.\n"
                         "    original    %r\n    reassembled %r"
                         % (before2, after2))
        a2, b2 = segment_code(omf2), segment_code(rt2)
        if not a2 or not b2:
            fails.append("intra object unreadable")
        elif [d for _, d in a2] != [d for _, d in b2]:
            fails.append("the intra fixture's BYTES changed; a label reference "
                         "is only emitted when the stored value already matches")

    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: a relocated field inside a data run is emitted as &SEGREF, "
          "splits the run, and round-trips with its record and its bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
