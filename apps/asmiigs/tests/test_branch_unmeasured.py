#!/usr/bin/env python3
"""An in-range branch to another PROC's label keeps its 2-byte form.  Ledger ASM-243.

ORCA/M, APW and MPW AsmIIGS never grow a branch: a branch to a label the
assembler cannot place is kept for the linker, which reports one out of range
(ORCA/M 2.0 Reference p. 476 "Rel Branch Out of Range", p. 482 "Relative address
out of range"; MPW: ledger ASM-105).  asmiigs's default mode grows an
out-of-range branch into an inverted branch + BRL (a Rosetta extension), and
measured a label in another PROC of the source (a PROC name, or an ENTRY
declared before it is defined, as GS/OS 6.0.1 PAP.aii's `beq closereq` and
SANE elems.asm's `BNE MAKESRC2`) wrongly: the branch relaxer compared the
target's offset in ITS segment with the site's offset, so a site past $7F grew
to 5 bytes whatever the real distance.  Checks (default mode):
  - ENTRY-declared target in the next PROC, site at $12F: F0 00, and the
    object equals the --no-branch-expand object;
  - a branch to the next PROC's name at $12F: F0 00;
  - a cross-PROC target 300 bytes away still grows (D0 03 82 ..);
  - an ENTRY target 20 bytes into the next PROC from $C8: F0 00.
A branch to an IMPORTed name is not covered: default mode still sizes it from
the placeholder 0 (ASM-65's rule, unchanged; see ASM-243's Gaps).
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


SRC = {
    "entry": "\tENTRY\tlater\nOne\tPROC\n\tds\t300\n\tlda\t#0\n\tbeq\tlater\n\tnop\n\tENDP\n"
             "Two\tPROC\n\tENTRY\tlater\nlater\trts\n\tENDP\n\tEND\n",
    "procname": "One\tPROC\n\tds\t300\n\tlda\t#0\n\tbeq\tTwo\n\tnop\n\tENDP\nTwo\tPROC\n\trts\n\tENDP\n\tEND\n",
    "far": "One\tPROC\n\tlda\t#0\n\tbeq\tTwo\n\tds\t300\n\tENDP\nTwo\tPROC\n\trts\n\tENDP\n\tEND\n",
    "entry_near": "\tENTRY\tlater\nOne\tPROC\n\tds\t200\n\tbeq\tlater\n\tENDP\nTwo\tPROC\n\tENTRY\tlater\n"
                  "\tds\t20\nlater\trts\n\tENDP\n\tEND\n",
}


def asm(a, tmp, name, extra=()):
    src = os.path.join(tmp, name + ".aii")
    with open(src, "w", newline="\n") as f:
        f.write(SRC[name])
    tag = "n" if extra else "d"
    obj = os.path.join(tmp, f"{name}.{tag}.o")
    lst = os.path.join(tmp, f"{name}.{tag}.lst")
    r = subprocess.run([a.asmiigs, *extra, src, "-o", obj, "-l", lst], cwd=tmp,
                       capture_output=True, text=True)
    text = open(lst, errors="replace").read() if os.path.exists(lst) else ""
    m = re.search(r"^\s*\d+\s+([0-9A-F]{6})\s+((?:[0-9A-F]{2} )+)\s*\tbeq", text, re.M)
    data = open(obj, "rb").read() if os.path.exists(obj) else b""
    return r.returncode, (m.group(1), m.group(2).split()) if m else (None, []), data, obj


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-brunmeasured-") as tmp:
        rc, (pc, b), data, _ = asm(a, tmp, "entry")
        _, _, ndata, _ = asm(a, tmp, "entry", ("--no-branch-expand",))
        check("ENTRY target in next PROC, site $12F: 2-byte beq", rc == 0 and b == ["F0", "00"], f"{pc} {b}")
        check("  object equals --no-branch-expand", data == ndata and len(data) > 0)
        rc, (pc, b), _, _ = asm(a, tmp, "procname")
        check("PROC-name target, site $12F: 2-byte beq", rc == 0 and b == ["F0", "00"], f"{pc} {b}")
        rc, (pc, b), _, _ = asm(a, tmp, "far")
        check("cross-PROC target 300 bytes away still grows (default mode)",
              rc == 0 and b[:3] == ["D0", "03", "82"], f"{pc} {b}")
        rc, (pc, b), _, _ = asm(a, tmp, "entry_near")
        check("ENTRY target 20 bytes into the next PROC, site $C8: 2-byte beq",
              rc == 0 and b == ["F0", "00"], f"{pc} {b}")
    if failures:
        print(f"FAIL: {len(failures)} check(s)")
        return 1
    print("PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
