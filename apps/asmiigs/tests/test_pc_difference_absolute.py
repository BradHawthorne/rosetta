#!/usr/bin/env python3
"""`label-*` is a distance, not an address: no relocation record.

Orchard 6.1 build census, defect A (program plan GSOS61-30).

Apple's error-message file is a table of self-relative offsets:

        m0      DC.W    m0text-*
                DC.W    m0text-*

`m0text-*` is the difference of two locations in the same segment -- the
label and the current location counter -- so it is an absolute constant, and
a loader must not add the segment's load address to it.  asmiigs emitted a
cRELOC for every one of them (122 in ERROR.MSG, exit 0); the shipped System
6.0.1 SYSTEM/ERROR.MSG has no relocation record at all.

The cause was the relocation-term scanner in expressions.c: it lumped `*`
with the multiply operator as "complex", so the rel-rel cancellation that
already made `text-first` absolute never ran, and the legacy first-identifier
decision (`text` is relocatable) stood.  The scanner now reads `*` in operand
position as the current-location term.

Both directions are asserted, because "make data absolute" is satisfiable by
never relocating anything (ledger ASM-60 is exactly that defect in the other
direction): a bare label, `label+const`, a bare `*`, and an immediate `#label`
must still relocate, while every same-segment difference must not.
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "scripts"))
from corpus_roundtrip import segment_code  # noqa: E402
from omf_sites import reloc_sites  # noqa: E402

ASM = os.environ.get("ASMIIGS_BIN")
DUMP = os.environ.get("DUMPIIGS_BIN")

# (source line, offset, expected bytes, relocated?)
# `text` is at $1C, so every value below is computable by hand.
CASES = [
    ("first\tdc.w\ttext-*",  0x00, "1C 00",       False),  # $1C-$00
    ("\tdc.w\ttext-*",       0x02, "1A 00",       False),  # $1C-$02
    ("\tdc.l\ttext-*",       0x04, "18 00 00 00", False),  # $1C-$04
    ("\tdc.w\ttext-*-2",     0x08, "12 00",       False),  # $1C-$08-2
    ("\tdc.w\ttext-first",   0x0A, "1C 00",       False),  # control: always absolute
    ("\tdc.w\t*-first",      0x0C, "0C 00",       False),  # control: always absolute
    ("\tlda\t#text-*",       0x0E, "A9 0E 00",    False),  # $1C-$0E, immediate path
    ("\tdc.w\ttext",         0x11, "1C 00",       True),   # bare label relocates
    ("\tdc.w\ttext+2",       0x13, "1E 00",       True),   # label+const relocates (ASM-60)
    ("\tdc.w\t*",            0x15, "15 00",       True),   # bare `*` relocates
    ("\tlda\t#text",         0x17, "A9 1C 00",    True),   # immediate address relocates
    ("\tdc.w\t2*3",          0x1A, "06 00",       False),  # multiply is still multiply
]
TEXT_AT = 0x1C


def main() -> int:
    for name, path in (("ASMIIGS_BIN", ASM), ("DUMPIIGS_BIN", DUMP)):
        if not path or not os.path.exists(path):
            print("SKIP: %s not set or missing" % name)
            return 77
    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + detail) if detail else ""))
        if not ok:
            failures.append(label)

    src_lines = (["\tmachine m65816", "\tlonga on", "test\tPROC"] +
                 [c[0] for c in CASES] +
                 ["text\tdc.b\t1", "\tENDP", "\tEND", ""])
    with tempfile.TemporaryDirectory(prefix="rosetta-pcdiff-") as td:
        src = os.path.join(td, "t.s")
        omf = os.path.join(td, "t.omf")
        with open(src, "w", encoding="ascii", newline="\n") as fh:
            fh.write("\n".join(src_lines))
        r = subprocess.run([ASM, src, "-o", omf], capture_output=True,
                           text=True, errors="replace", timeout=60)
        check("fixture assembles", r.returncode == 0,
              "rc=%d %s" % (r.returncode, (r.stdout + r.stderr).strip()[-200:]))
        segs = segment_code(omf) if os.path.exists(omf) else None
        if not segs:
            check("object readable", False)
            return 1
        code = b"".join(chunk for _, chunk in segs)
        check("layout: text at $%02X" % TEXT_AT,
              code[TEXT_AT:TEXT_AT + 1] == b"\x01", "len=%d" % len(code))
        relocated = {off for (seg, off) in reloc_sites(DUMP, omf)}
        for line, off, hexp, want_reloc in CASES:
            want = bytes.fromhex(hexp)
            got = code[off:off + len(want)]
            # an instruction's relocation patches its operand, one byte in
            field = off + 1 if line.strip().startswith("lda") else off
            label = line.replace("\t", " ").strip()
            check("%-18s bytes" % label, got == want,
                  "want %s got %s" % (want.hex(" ").upper(), got.hex(" ").upper()))
            check("%-18s %s" % (label, "relocated" if want_reloc else "NOT relocated"),
                  (field in relocated) == want_reloc,
                  "relocated offsets: %s" % sorted("$%02X" % x for x in relocated))

    print()
    if failures:
        print("FAIL: pc_difference_absolute - %d assertion(s)" % len(failures))
        return 1
    print("PASS: pc_difference_absolute")
    return 0


if __name__ == "__main__":
    sys.exit(main())
