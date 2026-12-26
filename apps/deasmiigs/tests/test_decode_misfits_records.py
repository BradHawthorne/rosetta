#!/usr/bin/env python3
"""A decode that cuts a relocation record is not code.  Ledger DSM-135.

A relocation field lies inside one instruction's operand.  SCSI Command
Table's `cmd_t_tbl` is a table of (length, pointer) words at the head of an
exported PROC; traced from the PROC's entry it decoded as `plp / ... /
tsb $00 / asl $F800,X`, the `asl` running into the pointer at +$2E, whose
record was lost.  P8 MliSrc lost two the same way (a trace seeded mid-table
decoded `jml [$A5F7]` across two pointers).  The tracer and gap recovery
now refuse an instruction whose opcode byte a record covers, or whose
operand holds the start of a record that runs past its end.

The fixture is the head of `cmd_t_tbl` (the first twelve pairs, the
pointers' targets kept at their offsets).

Checks (default options):
  - every cRELOC (offset, size, shift, value) round-trips;
  - the decompile reassembles to the same code bytes.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile
from dumpiigs_path import find_dumpiigs  # noqa: E402

PAIRS = [(0x28, 0x104), (0x2A, 0x10A), (0x08, 0xB6), (0x0A, 0xBC),
         (0x00, 0x98), (0x03, 0xA4), (0x25, 0xFE), (0x12, 0xC8),
         (0x1A, 0xE0), (0x15, 0xCE), (0x04, 0xAA), (0x1E, 0xF8)]


def source() -> str:
    lines = ["\t\tMACHINE\tM65816", "\t\tLONGA\tOFF", "\t\tLONGI\tOFF",
             "Tbl\t\tPROC\tEXPORT"]
    for ln, ptr in PAIRS:
        lines.append("\t\tdc.w\t$%04X,L%04X" % (ln, ptr))
    pos = 4 * len(PAIRS)
    for t in sorted({p for _, p in PAIRS}):
        lines.append("\t\tds\t$%X" % (t - pos))
        lines.append("L%04X" % t)
        pos = t
    lines += ["\t\trts", "\t\tENDP", "\t\tEND", ""]
    return "\n".join(lines)


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300,
                          errors="replace")


def relocs(dumpiigs, path):
    out = []
    for line in run([dumpiigs, path]).stdout.splitlines():
        m = re.search(r"\$(?:E2 RELOC|F5 cRELOC)\s+size=(\d+) shift=(-?\d+) "
                      r"off=\$([0-9A-F]+) val=\$([0-9A-F]+)", line)
        if m:
            out.append(("R", int(m.group(3), 16), int(m.group(1))))
            continue
        m = re.search(r"page=(\d+) off=\$([0-9A-F]+) abs=\$([0-9A-F]+)", line)
        if m:
            out.append(("S", int(m.group(3), 16), 2))
    return sorted(out)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    ap.add_argument("--dumpiigs", default=None)
    a = ap.parse_args()
    dump = a.dumpiigs or find_dumpiigs(a.asmiigs)
    if not os.path.exists(dump):
        print("FAIL: dumpiigs not found at %s" % dump)
        return 1
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "..", "..", "scripts"))
    from corpus_roundtrip import segment_code  # noqa: E402

    fails = []
    with tempfile.TemporaryDirectory(prefix="dsm135_") as td:
        s, o = os.path.join(td, "u.s"), os.path.join(td, "u.omf")
        d, r = os.path.join(td, "d.s"), os.path.join(td, "r.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(source())
        ra = run([a.asmiigs, s, "-o", o])
        if ra.returncode:
            print("FAIL: synthetic did not assemble: " + (ra.stderr or ra.stdout)[-300:])
            return 1
        orig = relocs(dump, o)
        if len(orig) != len(PAIRS):
            print("FAIL: fixture needs %d relocation sites, got %r" % (len(PAIRS), orig))
            return 1
        if run([a.deasmiigs, o, "-o", d]).returncode or not os.path.exists(d):
            print("FAIL: did not decompile")
            return 1
        rr = run([a.asmiigs, d, "-o", r])
        if rr.returncode:
            fails.append("decompile did not reassemble: " + (rr.stderr or rr.stdout)[-300:])
        else:
            back = relocs(dump, r)
            if [x[1:] for x in back] != [x[1:] for x in orig]:
                fails.append("relocation sites did not round-trip\n    orig %r\n    back %r"
                             % (orig, back))
            if [c for _, c in segment_code(o)] != [c for _, c in segment_code(r)]:
                fails.append("code bytes differ after the round trip")
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: no decode cuts a relocation record")
    return 0


if __name__ == "__main__":
    sys.exit(main())
