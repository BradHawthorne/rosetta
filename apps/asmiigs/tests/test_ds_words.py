#!/usr/bin/env python3
"""MPW AsmIIGS counts a size-less DS in words: `--ds-words`.  Ledger ASM-112.

A.U.G/CtlPanel/NetPrinterCDEV/netprinter.aii:

    udfa    ds      namelen+5       ; namelen equ 32

Apple's SYSTEM/CDEVS/NETPRINTER rCDEVCode reserves 74 bytes there and asmiigs reserved 37: the
code segment was 37 bytes short and every later address moved.  Like the MPW 68K assembler,
AsmIIGS takes a DS with no size suffix as DS.W.  The other 24 size-less DS lines in the GS/OS
sources name a record type (CloseView's `ds Rect`, NetPrinter's `ds atinitrec`), and those
reserve one record, which CloseView's byte-identical rebuild confirms.

Rosetta's own dialect, which deasmiigs writes (`DS n` for n bytes), keeps bytes.  So the MPW rule
sits behind `--ds-words`, which mpwmake passes as it passes `--no-branch-expand` (GSOS61-68).

Checks (the code between two RTLs measures what DS reserved):
  - default: `ds 3` reserves 3 bytes;
  - --ds-words: `ds 3` reserves 6, `ds n+1` (n equ 2) reserves 6;
  - --ds-words: `ds.b 3` still 3, `ds.w 3` still 6, `ds r` (a 4-byte record) still 4.

usage: ASMIIGS_BIN=... test_ds_words.py
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
from corpus_roundtrip import segment_code  # noqa: E402

ASM = os.environ.get("ASMIIGS_BIN")

HEAD = """\
\t\tMACHINE\tM65816
n\t\tequ\t2
r\t\trecord\t0
a\t\tds.b\t4
\t\tendr
P\t\tPROC
\t\trtl
\t\t%s
\t\trtl
\t\tENDP
\t\tEND
"""

CASES = [
    # (operand line, extra args, reserved bytes, label)
    ("ds\t3", [], 3, "default ds 3 -> 3 bytes"),
    ("ds\t3", ["--ds-words"], 6, "--ds-words ds 3 -> 6 bytes"),
    ("ds\tn+1", ["--ds-words"], 6, "--ds-words ds n+1 -> 6 bytes"),
    ("ds.b\t3", ["--ds-words"], 3, "--ds-words ds.b 3 -> 3 bytes"),
    ("ds.w\t3", ["--ds-words"], 6, "--ds-words ds.w 3 -> 6 bytes"),
    ("ds\tr", ["--ds-words"], 4, "--ds-words ds <record> -> 4 bytes"),
]


def main():
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    fails = 0
    with tempfile.TemporaryDirectory(prefix="dsw_") as td:
        for i, (op, extra, want, label) in enumerate(CASES):
            p = os.path.join(td, "d%d.aii" % i)
            with open(p, "w", newline="\n", encoding="ascii") as f:
                f.write(HEAD % op)
            out = os.path.join(td, "d%d.omf" % i)
            r = subprocess.run([ASM, *extra, p, "-o", out], capture_output=True, text=True, timeout=120)
            code = dict(segment_code(out)).get("P") if r.returncode == 0 and os.path.exists(out) else None
            ok = code is not None and bytes(code) == b"\x6b" + bytes(want) + b"\x6b"
            print("%s %s%s" % ("PASS" if ok else "FAIL", label, "" if ok else "  got %s\n%s" % (
                bytes(code).hex() if code is not None else None, (r.stdout + r.stderr)[-300:])))
            fails += not ok
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
