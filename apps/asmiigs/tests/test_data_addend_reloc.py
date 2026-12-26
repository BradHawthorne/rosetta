#!/usr/bin/env python3
"""A data field whose operand is `label +/- constant` must relocate.  Ledger ASM-60.

`DC.L far-1`, `DC.L far+2`, `DC.W far-1` and even the same-segment `DC.L loc-1`
assembled to their folded segment offset with NO relocation record, while the
bare `DC.L far` two lines later got its cINTERSEG and every instruction operand
with the same expression relocated correctly.  The correct behaviour existed
behind two default-OFF environment flags whose own comments describe the boot
crash the default causes; the corpus baseline had blessed the wrong objects,
and 46 of Apple's toolbox modules change bytes when the flags are turned on --
every tool-set call table is `dc.l Proc-1`.

Asserted: each addend form carries the same record the bare form would, with
the addend folded into the field (intra-segment) or into `segoff`
(inter-segment); a genuine two-base difference `end-start` still carries no
record; the emitted bytes are the folded values.
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
import tempfile
import os

SRC = """         MACHINE 65816
         LONGA ON
         LONGI ON
SEGA     PROC
         IMPORT far
         DC.L far-1
         DC.L far+2
         DC.W far-1
         DC.L loc-1
         DC.W loc+2
         ADR  far-1
         DC.W end-start
         DC.L far
start    NOP
loc      NOP
end      RTL
         ENDP
SEGB     PROC
         ENTRY far
         NOP
far      NOP
         RTL
         ENDP
SEGC     PROC
         IMPORT far0
         DC.L far0-1
         ENDP
SEGD     PROC
         ENTRY far0
far0     NOP
         RTL
         ENDP
"""

RELOC_RE = re.compile(r"cRELOC\s+size=(\d+)\s+shift=(-?\d+)\s+off=\$([0-9A-Fa-f]+)\s+val=\$([0-9A-Fa-f]+)")
INTER_RE = re.compile(r"cINTERSEG\s+size=(\d+)\s+shift=(-?\d+)\s+off=\$([0-9A-Fa-f]+)\s+seg=(\d+)\s+segoff=\$([0-9A-Fa-f]+)")
# The full-width $E3 form, which the writer must choose when the target offset
# does not fit the compact record's 16 bits (ledger ASM-61).
WIDE_RE = re.compile(r"\$E3 INTERSEG\s+size=(\d+)\s+shift=(-?\d+)\s+off=\$([0-9A-Fa-f]+)\s+file=\d+\s+seg=(\d+)\s+target=\$([0-9A-Fa-f]+)")
SEG_RE = re.compile(r"^  segment (\d+) .*name=\"([^\"]*)\"")


def run(cmd, env=None):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace", env=env)


def records(dumpiigs, path, segname, wide=None):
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
            relocs.append((int(m.group(3), 16), int(m.group(1)), int(m.group(4), 16)))
        m = INTER_RE.search(line)
        if m:
            inters.append((int(m.group(3), 16), int(m.group(1)), int(m.group(5), 16)))
        m = WIDE_RE.search(line)
        if m and wide is not None:
            wide.append((int(m.group(3), 16), int(m.group(1)), int(m.group(5), 16)))
    return sorted(relocs), sorted(inters)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    args = ap.parse_args()

    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "..", "..", "scripts"))
    from corpus_roundtrip import segment_code  # noqa: E402

    fails = []
    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "addend.s")
        omf = os.path.join(td, "addend.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        r = run([args.asmiigs, s, "-o", omf])
        if r.returncode != 0:
            print("FAIL: fixture did not assemble\n" + r.stdout + r.stderr)
            return 1
        relocs, inters = records(args.dumpiigs, omf, "SEGA")
        # Layout of SEGA: 0 DC.L far-1 | 4 DC.L far+2 | 8 DC.W far-1 | 10 DC.L loc-1
        # | 14 DC.W loc+2 | 16 ADR far-1 | 19 DC.W end-start | 21 DC.L far
        # | 25 start NOP | 26 loc NOP | 27 end RTL.   far is SEGB+1.
        want_inters = sorted([(0, 4, 0), (4, 4, 3), (8, 2, 0), (16, 3, 0), (21, 4, 1)])
        want_relocs = sorted([(10, 4, 25), (14, 2, 28)])
        if inters != want_inters:
            fails.append("cross-segment fields with an addend did not relocate as the bare "
                         "form does (offset, size, segoff)\n    want %r\n    got  %r"
                         % (want_inters, inters))
        if relocs != want_relocs:
            fails.append("same-segment fields with an addend did not relocate (offset, size, "
                         "value)\n    want %r\n    got  %r" % (want_relocs, relocs))
        code = segment_code(omf)
        sa = next((d for n, d in code if n == "SEGA"), None) if code else None
        if sa is None:
            fails.append("SEGA's code could not be read back")
        else:
            want_bytes = bytes([0, 0, 0, 0,  3, 0, 0, 0,  0, 0,  25, 0, 0, 0,  28, 0,
                                0, 0, 0,  2, 0,  1, 0, 0, 0])
            if sa[:len(want_bytes)] != want_bytes:
                fails.append("the folded field values changed: %s" % sa[:len(want_bytes)].hex(" "))
        # The two-base difference must stay a constant with no record.
        if any(off == 19 for off, _, _ in relocs) or any(off == 19 for off, _, _ in inters):
            fails.append("`DC.W end-start` gained a relocation: a two-base difference is a constant")

        # ASM-61: an entry at segment offset 0 minus one is offset $FFFFFFFF,
        # which does not fit the compact record.  The writer must escalate to
        # the full-width $E3 INTERSEG rather than truncate to segoff $FFFF.
        wide = []
        _, c_inters = records(args.dumpiigs, omf, "SEGC", wide)
        if sorted(wide) != [(0, 4, 0xFFFFFFFF)]:
            fails.append("`DC.L far0-1` with far0 at segment offset 0 must be a full-width "
                         "$E3 INTERSEG with target $FFFFFFFF, got wide=%r compact=%r"
                         % (wide, c_inters))
        if c_inters:
            fails.append("`DC.L far0-1` was written as a compact cINTERSEG, which truncates "
                         "the offset to 16 bits: %r" % (c_inters,))

        # Ledger ASM-184 removed the off switches: setting them changes nothing.
        env = dict(os.environ)
        env["ROSETTA_DL_RELOC_EXPR"] = "0"
        env["ROSETTA_DCW_LABEL_RELOC"] = "0"
        omf_off = os.path.join(td, "addend_off.omf")
        r = run([args.asmiigs, s, "-o", omf_off], env=env)
        if r.returncode == 0:
            relocs_off, inters_off = records(args.dumpiigs, omf_off, "SEGA")
            if relocs_off != relocs or inters_off != inters:
                fails.append("ROSETTA_DL_RELOC_EXPR=0 / ROSETTA_DCW_LABEL_RELOC=0 changed the "
                             "records; the switches were removed by ASM-184")
        else:
            fails.append("with the removed switches set to 0 the source no longer assembles")

    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: `label +/- constant` data fields relocate like the bare label, with the "
          "addend folded into the field or segoff")
    return 0


if __name__ == "__main__":
    sys.exit(main())
