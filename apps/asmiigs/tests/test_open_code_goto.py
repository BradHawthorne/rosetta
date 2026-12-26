#!/usr/bin/env python3
"""A bare GOTO in open code is a jump, not a no-op.

First-principles plan step 2 (FIRST_PRINCIPLES_2026-10-25.md section 1.4).

`GOTO .label` / `AGO .label` outside a macro used to be accepted and ignored:
the lines it was written to skip assembled anyway, exit 0, no diagnostic.  The
Epson/ImageWriter/LaserWriter printer-driver dialogdata sources and the QuickDraw
init source branch over the data of the other build variants this way (11
corpus files).  `IF cond GOTO .label` (ASM-33) and `AIF cond,.label` already
worked; the unconditional form is the same skip state with a taken decision.

A GOTO inside a false IF block is not executed.  A target that never appears is
an error (the existing end-of-file diagnostic), not silence.

Ledger ASM-191: AGO is ORCA/M and APW (ORCA/M 2.0 Assembler Reference p. 347).
This source reads as MPW IIGS, which has no AGO (MPW 3.0 Assembler Reference
p. 176), so the unconditional jumps here are GOTO and an AGO is a located error;
the ORCA open-code AGO/AIF is covered by asmiigs_orca_open_aif.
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

ASM = os.environ.get("ASMIIGS_BIN")
HEAD = "\tmachine m65816\n\tlonga on\n\tlongi on\n"

SRC = HEAD + """\
Main\tPROC
\tdc.b\t1
\tGOTO\t.skip1
\tdc.b\t$EE
.skip1
\tdc.b\t2
\tGOTO\t.skip2
\tdc.b\t$EE
\tdc.b\t$EE
.skip2
\tdc.b\t3
\tif\t1=0
\tgoto\t.dead
\tendif
\tdc.b\t4
.dead
\tdc.b\t5
\tENDP
Next\tPROC
\tdc.b\t6
\tgoto\t.skip1
\tdc.b\t$EE
.skip1
\tdc.b\t7
\tENDP
\tEND
"""
WANT = {"MAIN": bytes.fromhex("01 02 03 04 05"), "NEXT": bytes.fromhex("06 07")}

SRC_MISSING = HEAD + """\
Main\tPROC
\tdc.b\t1
\tGOTO\t.nowhere
\tdc.b\t2
\tENDP
\tEND
"""

SRC_AGO = HEAD + """\
Main\tPROC
\tAGO\t.skip
\tdc.b\t1
.skip
\tdc.b\t2
\tENDP
\tEND
"""


def main() -> int:
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + detail) if detail else ""))
        if not ok:
            failures.append(label)

    with tempfile.TemporaryDirectory(prefix="rosetta-open-goto-") as td:
        src = os.path.join(td, "g.s")
        omf = os.path.join(td, "g.omf")
        with open(src, "w", encoding="ascii", newline="\n") as fh:
            fh.write(SRC)
        r = subprocess.run([ASM, src, "-o", omf], capture_output=True,
                           text=True, errors="replace", timeout=60)
        text = (r.stdout + r.stderr).strip()
        check("assembles", r.returncode == 0 and os.path.exists(omf),
              "rc=%d %s" % (r.returncode, text[-200:]))
        check("no warning", "arning" not in text, text[-200:])
        segs = segment_code(omf) if r.returncode == 0 and os.path.exists(omf) else []
        by_name = {n.upper(): c for n, c in segs}
        for name, want in WANT.items():
            got = by_name.get(name)
            check(name, got == want, "want %s got %s" % (
                want.hex(" ").upper(),
                got.hex(" ").upper() if got is not None else "missing"))

        src2 = os.path.join(td, "m.s")
        with open(src2, "w", encoding="ascii", newline="\n") as fh:
            fh.write(SRC_MISSING)
        r2 = subprocess.run([ASM, src2, "-o", os.path.join(td, "m.omf")],
                            capture_output=True, text=True, errors="replace",
                            timeout=60)
        check("a GOTO whose target never appears fails", r2.returncode != 0,
              "rc=%d" % r2.returncode)
        check("  ...reported at the GOTO line",
              "m.s:6:" in (r2.stdout + r2.stderr),
              (r2.stdout + r2.stderr).strip()[:200])

        src3 = os.path.join(td, "a.s")
        with open(src3, "w", encoding="ascii", newline="\n") as fh:
            fh.write(SRC_AGO)
        r3 = subprocess.run([ASM, src3, "-o", os.path.join(td, "a.omf")],
                            capture_output=True, text=True, errors="replace",
                            timeout=60)
        t3 = (r3.stdout + r3.stderr)
        check("AGO in an MPW file is a located error (ASM-191)",
              r3.returncode != 0 and "a.s:5:" in t3 and "not an MPW IIGS directive" in t3,
              "rc=%d %s" % (r3.returncode, t3.strip()[:200]))

    print()
    if failures:
        print("FAIL: open_code_goto - %d assertion(s)" % len(failures))
        return 1
    print("PASS: open_code_goto")
    return 0


if __name__ == "__main__":
    sys.exit(main())