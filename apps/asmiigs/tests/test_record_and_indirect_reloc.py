#!/usr/bin/env python3
"""References to a data record, and `(|sym,x)` operands, carry their relocation.

Orchard 6.1 build census, defect D (program plan GSOS61-33).

The Character FST dispatches through

        appl_call  PROC
                   Import  cmd_tbl:data
                   ...
                   jmp     (|cmd_tbl-2,x)
        ...
        cmd_tbl    Record
                   DC.W    block_cmd   ; $01 Create
                   ...

Apple's shipped CHAR.FST holds the linked address of `cmd_tbl-2` there; asmiigs
emitted the record's offset inside the PROC it happened to follow, with NO
relocation record, exit 0.  Two independent defects, both on that line:

  1. A DATA record's NAME was defined with no segment (segment 0), although
     its storage -- and every label inside it -- lives in the current output
     segment.  Segment 0 means "no relocation" everywhere downstream, so
     every reference to a record name from code went unrelocated, and a
     `dc.w tbl` from another PROC got an intra-segment cRELOC.  15 GS/OS
     masters were affected (ExpressLoad alone: 53 sites).
  2. Inside an indirect operand the instruction parser leaves the `|`
     (force-absolute) modifier in the expression text, and the relocation
     classifier, which looks for a leading identifier, found none -- so
     `jmp (|tbl,x)` / `jmp (|tbl-2,x)` lost their relocation, or their
     external reference when `tbl` is imported.

This test links real objects and reads the linked operands, so it checks the
relocation's VALUE, not only that a record exists.  Both shapes are covered:
a record defined in the same file after another PROC, and a symbol imported
from a second object.
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")
LINK = os.environ.get("LINKIIGS_BIN")
BASE = 0x2000

BODY = [
    "\tlonga on", "\tlongi on",
    "\tjmp\t(|tbl-2,x)",   # +$00, field +$01
    "\tjmp\t(|tbl,x)",     # +$03, field +$04
    "\tlda\t|tbl-2",       # +$06, field +$07
    "\tlda\ttbl+2",        # +$09, field +$0A
    "\tlda\ttbl",          # +$0C, field +$0D
    "\tdc.w\ttbl+2",       # +$0F, field +$0F
    "\trtl",
]
# (field offset in the code segment, addend relative to tbl, label)
FIELDS = [(0x01, -2, "jmp (|tbl-2,x)"), (0x04, 0, "jmp (|tbl,x)"),
          (0x07, -2, "lda |tbl-2"), (0x0A, 2, "lda tbl+2"),
          (0x0D, 0, "lda tbl"), (0x0F, 2, "dc.w tbl+2")]

RECORD_SRC = (["\tmachine m65816", "code\tPROC"] + BODY +
              ["\tENDP", "other\tPROC", "\trtl", "\tENDP",
               "tbl\tRECORD", "\tdc.w\t$1111,$2222", "\tENDR", "\tEND", ""])
IMPORT_SRC = (["\tmachine m65816", "code\tPROC", "\timport\ttbl:data"] + BODY +
               ["\tENDP", "\tEND", ""])
DATA_SRC = ["\tmachine m65816", "pad\tPROC", "\texport\ttbl",
            "\tdc.w\t$0000,$0000,$0000", "tbl\tdc.w\t$1111,$2222",
            "\tENDP", "\tEND", ""]


def main() -> int:
    for name, path in (("ASMIIGS_BIN", ASM), ("LINKIIGS_BIN", LINK)):
        if not path or not os.path.exists(path):
            print("SKIP: %s not set or missing" % name)
            return 77
    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + detail) if detail else ""))
        if not ok:
            failures.append(label)

    def asm(td, name, lines):
        src = os.path.join(td, name + ".s")
        omf = os.path.join(td, name + ".omf")
        with open(src, "w", encoding="ascii", newline="\n") as fh:
            fh.write("\n".join(lines))
        r = subprocess.run([ASM, src, "-o", omf], capture_output=True,
                           text=True, errors="replace", timeout=60)
        check("%s assembles" % name, r.returncode == 0,
              "rc=%d %s" % (r.returncode, (r.stdout + r.stderr).strip()[-200:]))
        return omf

    def link_and_check(td, case, objs):
        out = os.path.join(td, case + ".bin")
        r = subprocess.run([LINK] + objs + ["-o", out, "--format", "binary",
                                            "--base", hex(BASE)],
                           capture_output=True, text=True, errors="replace",
                           timeout=60)
        check("%s: links" % case, r.returncode == 0 and os.path.exists(out),
              "rc=%d %s" % (r.returncode, (r.stdout + r.stderr).strip()[-200:]))
        if not os.path.exists(out):
            return
        img = open(out, "rb").read()
        at = img.find(bytes.fromhex("11112222"))
        check("%s: table found in the image" % case, at >= 0)
        if at < 0:
            return
        tbl = BASE + at
        for off, addend, label in FIELDS:
            got = img[off] | (img[off + 1] << 8)
            want = (tbl + addend) & 0xFFFF
            check("%s: %-15s = tbl%+d" % (case, label, addend), got == want,
                  "want $%04X got $%04X (tbl at $%04X)" % (want, got, tbl))

    with tempfile.TemporaryDirectory(prefix="rosetta-recref-") as td:
        link_and_check(td, "record", [asm(td, "rec", RECORD_SRC)])
        link_and_check(td, "import", [asm(td, "imp", IMPORT_SRC),
                                      asm(td, "dat", DATA_SRC)])

    print()
    if failures:
        print("FAIL: record_and_indirect_reloc - %d assertion(s)" % len(failures))
        return 1
    print("PASS: record_and_indirect_reloc")
    return 0


if __name__ == "__main__":
    sys.exit(main())
