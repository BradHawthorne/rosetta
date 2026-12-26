#!/usr/bin/env python3
"""A same-named plain label in another PROC is not a duplicate of an ENTRY name.

badb56f (ENTRY is not a public GLOBAL) left the ENTRY name in a per-file name set.
Every later plain label with that name was then treated as "the ENTRY label" too and
defined as a second GLOBAL-position symbol, so assembling

    ProcA PROC / ENTRY Done / Done nop ... ENDP
    ProcB PROC / bra Done / Done plx ... ENDP

warned `MULTIDEF 'Done' ... value FROZEN at first-def` even though the two labels are
different symbols (a bare label is PROC-local, ORCA/APW).  The bytes were right (the
per-PROC alias binds `bra Done` in ProcB) but 31 toolbox files, 6 masters files carried
the spurious warning.  GSToolbox/desk/CDAMenu.asm is the real case (ENTRY DONE at 1222,
Done at 1907 in another PROC).

Asserted:
  * no MULTIDEF diagnostic for the cross-PROC reuse,
  * ProcB's `bra Done` still binds its own Done (80 00),
  * a true duplicate inside one PROC is still diagnosed.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")

SRC = """\
\tmachine\tm65816
ProcA\tPROC
\tENTRY Done
Done\tnop
\trts
\tENDP
ProcB\tPROC
\tbra Done
Done\tplx
\trts
\tENDP
ProcC\tPROC
\tbra Dup
Dup\tnop
Dup\tnop
\trts
\tENDP
\tEND
"""


def main() -> int:
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set")
        return 77
    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "m.asm")
        o = os.path.join(td, "m.omf")
        lst = os.path.join(td, "m.lst")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        r = subprocess.run([ASM, s, "-o", o, "-l", lst], capture_output=True,
                           text=True, errors="replace", timeout=60)
        text = r.stdout + r.stderr
        listing = open(lst, encoding="utf-8", errors="replace").read() if os.path.exists(lst) else ""
    fails = []
    if r.returncode != 0:
        fails.append("assembly failed (exit %d)\n%s" % (r.returncode, text))
    multidefs = re.findall(r"MULTIDEF '([^']+)'", text)
    if any(n.lower() == "done" for n in multidefs):
        fails.append("spurious MULTIDEF for the ENTRY name reused in another PROC: %s" % text)
    if not any("dup" in n.lower() for n in multidefs):
        fails.append("a duplicate label inside one PROC is no longer diagnosed")
    if not re.search(r"bra Done", listing) or not re.search(r"\b80 00\s+bra Done", listing):
        fails.append("ProcB `bra Done` is not the local 80 00:\n" + listing)
    if fails:
        print("FAIL: " + "\n".join(fails))
        return 1
    print("PASS: an ENTRY name does not turn a same-named label in another PROC into a duplicate")
    return 0


if __name__ == "__main__":
    sys.exit(main())