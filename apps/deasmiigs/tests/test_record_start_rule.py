#!/usr/bin/env python3
"""On OMF input an operand is named only when a record STARTS at it.  Ledger DSM-78.

`operand_is_constant` asked whether ANY byte of the operand was covered by a
relocation, and `disasm_bytes_unrelocated` answered "not constant" whenever the
object had told it nothing at all (`has_reloc_info` unset).  Two consequences:

  * a mis-decoded instruction that merely OVERLAPS a record acquired an
    invented reference while the record it overlapped stayed lost
    (`misc.tools` seg 18: `$FF 09 00 00` read as `sbc >...,X` over a record
    starting at $19) -- one record, one MISSING and one WRONGLY ADDED;
  * an OMF with ZERO relocation records was read as "no evidence" rather than
    as "every operand is a constant", so every operand in it that happened to
    equal a label's offset became a reference.  `Patch/Patch2/cursor.patch` had
    Apple's `lda >UserID,x` come back as `lda >FixHandle2_L1,X`.

The rule is DSM-67's, applied to code: a record must START at the operand with
exactly its size.  A raw binary carries no records, and there the old rule
stands -- silence is ignorance, not evidence.

The fixture is the second case: an object with no relocation record at all,
whose long-indexed literal equals the offset of an exported label.  Before the
fix it came back as a reference to that label; the reassembly then carried a
relocation the original never had.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

SRC = """         MACHINE 65816
SEGA     PROC
         ENTRY lbl
         LDA  >$000005,X
         RTL
lbl      DB   1,2
         ENDP
"""

REC_RE = re.compile(r"\$(E2|E3|F5|F6|F7) ")


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    args = ap.parse_args()

    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "..", "..", "scripts"))
    from corpus_roundtrip import segment_code  # noqa: E402

    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "rs.s")
        omf = os.path.join(td, "rs.omf")
        out = os.path.join(td, "back.s")
        rt = os.path.join(td, "back.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        r = run([args.asmiigs, s, "-o", omf])
        if r.returncode != 0:
            print("FAIL: fixture did not assemble\n" + r.stdout + r.stderr)
            return 1
        if REC_RE.search(run([args.dumpiigs, omf]).stdout):
            print("FAIL: the fixture should carry NO relocation record -- it no longer "
                  "exercises DSM-78")
            return 1
        r = run([args.deasmiigs, omf, "-o", out])
        if r.returncode != 0:
            print("FAIL: deasmiigs refused the fixture\n" + r.stdout + r.stderr)
            return 1
        r = run([args.asmiigs, out, "-o", rt])
        if r.returncode != 0:
            print("FAIL: emitted source did not reassemble\n" + r.stdout + r.stderr)
            return 1
        recs = REC_RE.findall(run([args.dumpiigs, rt]).stdout)
        text = open(out, encoding="utf-8", errors="replace").read()
        fails = []
        if recs:
            fails.append("the reassembly carries %d relocation record(s) the original "
                         "never had: a literal operand in a record-free object was "
                         "given a name (DSM-78)" % len(recs))
        ca = segment_code(omf); cb = segment_code(rt)
        sa = next((d for n, d in ca if n == "SEGA"), None) if ca else None
        sb = next((d for n, d in cb if n == "SEGA"), None) if cb else None
        if sa is None or sb is None or sa != sb:
            fails.append("SEGA's code bytes changed")
        if fails:
            for line in text.splitlines():
                if "lda" in line.lower():
                    print("    " + line.rstrip())
            for f in fails:
                print("FAIL: " + f)
            return 1
    print("PASS: a record-free object names no operand, and bytes are unchanged")
    return 0


if __name__ == "__main__":
    sys.exit(main())
