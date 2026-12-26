#!/usr/bin/env python3
"""Immediate width follows LONGA/LONGI, never REP/SEP/XCE.  Ledger ASM-86.

MPW IIgs asm and ORCA/M size `#imm` operands from the LONGA/LONGI directives
only; a REP or SEP changes the processor, not the assembler.  Apple's source
relies on it (TextEdit key.aii: `rep #$20 ;switch back to long mode, but still
..assemble in short mode`).  asmiigs tracked REP/SEP/XCE/PLP into its width;
ROSETTA_LONGA_WINS (then default off) pinned the width only after the first
LONGA/LONGI of a pass, so code before it still tracked.  The ETalk NetBoot
build has no LONGI before GoComp, whose `sec / xce ... clc / xce` stack code
left X 8-bit: `ldx #$0c03` (_ReadBParam) assembled as `A2 03`.

With both rules (directive-only, no latch) SCM's four code segments equal the
lengths in Apple's shipped GS.OS, and every differing site of SCM, P8 and
TextEdit text.aii matches Apple's binary (44, 3, 5; 0 for the old rule).

Checks (listing bytes):
  - SEP before any LONGA does not shorten `lda #`;
  - SEC/XCE then CLC/XCE before any LONGI does not shorten `ldx #`;
  - after LONGA OFF, a REP #$20 does not lengthen `lda #` (key.aii);
  - LONGA ON / LONGI OFF still set the width;
  - ROSETTA_LONGA_WINS=0 changes nothing (the switch was removed, ASM-184).
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


SRC = """\t\tMACHINE\tM65816
p\t\tPROC
\t\tsep\t#$20
B1\t\tlda\t#$12
\t\trep\t#$20
\t\tsec
\t\txce
\t\tclc
\t\txce
B2\t\tldx\t#$0c03
\t\tlonga\toff
\t\trep\t#$20
B3\t\tlda\t#$06
\t\tlonga\ton
B4\t\tlda\t#$1234
\t\tlongi\toff
B5\t\tldy\t#$05
\t\trtl
\t\tENDP
\t\tEND
"""


def assemble(asm: str, d: Path, env_val: str | None) -> tuple[int, str, list[tuple[int, str]]]:
    env = dict(os.environ)
    env.pop("ROSETTA_LONGA_WINS", None)
    if env_val is not None:
        env["ROSETTA_LONGA_WINS"] = env_val
    src = d / "t.asm"
    src.write_text(SRC, newline="\n")
    lst = d / "t.lst"
    r = subprocess.run([asm, "-o", str(d / "t.obj"), "-l", str(lst), str(src)],
                       capture_output=True, text=True, errors="replace", env=env)
    rows = []
    for ln in lst.read_text(errors="replace").splitlines() if lst.exists() else []:
        m = re.match(r"\s*(\d+)\s+([0-9A-F]{6})\s+((?:[0-9A-F]{2} )+)", ln)
        if m:
            rows.append((int(m.group(1)), m.group(3).strip()))
    return r.returncode, r.stdout + r.stderr, rows


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    lines = SRC.splitlines()
    ln = {k: lines.index(next(x for x in lines if x.startswith(k + "\t"))) + 1
          for k in ("B1", "B2", "B3", "B4", "B5")}

    def at(rows, k):
        return [b for n, b in rows if n == ln[k]]

    with tempfile.TemporaryDirectory(prefix="asm86_") as td:
        rc, out, rows = assemble(a.asmiigs, Path(td), None)
        check("default: assembles with no error", rc == 0 and "rror" not in out, out.strip()[-200:])
        check("SEP before any LONGA leaves lda # 16-bit", at(rows, "B1") == ["A9 12 00"], f"{at(rows, 'B1')}")
        check("SEC/XCE, CLC/XCE before any LONGI leaves ldx # 16-bit (ETalk _ReadBParam)",
              at(rows, "B2") == ["A2 03 0C"], f"{at(rows, 'B2')}")
        check("after LONGA OFF, REP #$20 leaves lda # 8-bit (key.aii)",
              at(rows, "B3") == ["A9 06"], f"{at(rows, 'B3')}")
        check("LONGA ON sets lda # 16-bit", at(rows, "B4") == ["A9 34 12"], f"{at(rows, 'B4')}")
        check("LONGI OFF sets ldy # 8-bit", at(rows, "B5") == ["A0 05"], f"{at(rows, 'B5')}")

    with tempfile.TemporaryDirectory(prefix="asm86_") as td:
        rc, out, rows = assemble(a.asmiigs, Path(td), "0")
        check("ROSETTA_LONGA_WINS=0 changes nothing (switch removed, ASM-184)",
              at(rows, "B1") == ["A9 12 00"] and at(rows, "B2") == ["A2 03 0C"],
              f"{at(rows, 'B1')} {at(rows, 'B2')}")

    print("FAIL" if failures else "PASS", f"({len(failures)} failure(s))" if failures else "")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
