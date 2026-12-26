#!/usr/bin/env python3
"""A macro body keeps going after a nested macro call.  Ledger ASM-85.

macro_expand() runs on one shared context, so a body line that calls another
macro clobbered the caller's expansion: every line after the first nested call
was dropped, silently.  GS/OS's `pulllong <s_temp1` is `pullword &addr1` +
`pullword &addr1+2`, and only the first `pla / sta` was emitted, so the bank
byte of a long pointer was never stored (SCM's shutdown path: Apple's shipped
GS.OS has `68 85 D6` twice where asmiigs had nothing).

SIG-026 had a save/restore behind ROSETTA_MACRO_REENTRANT (default off).  It
did not save the caller's `.label` table, line index or MEXIT flag, so a
caller that jumps after a nested call (`IF &to2='' GOTO .c`, QDAux's
special.macros `movelong`) failed with "Undefined macro label".  Both are
fixed and the re-entrant path is the only one: ledger ASM-184 removed
ROSETTA_MACRO_REENTRANT=0, which restored the old one.

Checks (listing bytes):
  - two parameterless nested calls with a plain line between them all expand;
  - a caller's GOTO to a label after a nested call resolves (no error);
  - a caller's LCLC local survives a nested call;
  - the gsos.macros-shaped pulllong emits both pulls;
  - ROSETTA_MACRO_REENTRANT=0 changes nothing (the switch was removed).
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
\tMACRO
\tin1
\t\tpla
\tMEND
\tMACRO
\tout1
\t\tin1
\t\tnop
\t\tin1
\tMEND
\tMACRO
\tpw &addr
\t\tpla
\tIF &addr<>'' THEN
\t\tsta &addr
\tENDIF
\tMEND
\tMACRO
\tpl &addr1,&addr2
\tIF &addr1='' THEN
\t\tpw
\t\tpw
\tELSEIF &addr2='' THEN
\t\tpw &addr1
\t\tpw &addr1+2
\tENDIF
\tMEND
\tMACRO
\tmw &from,&to
\t\tlda &from
\t\tsta &to
\tMEND
\tMACRO
&lab\tml &from,&to1,&to2
\tLCLC &C
&C\tsetc &substr(&from,1,1)
\tIF &to2='' GOTO .a
&lab\tmw &from,&to1
\tGOTO .b
.a
&lab\tmw &from,&to1
.b
\tIF &C='#' GOTO .imm
\tIF &to2='' GOTO .c
\tmw &from+2,&to2+2
\tMEXIT
.c
\tmw &from+2,&to1+2
\tMEXIT
.imm
\t\tldx #1
\tMEND
tmp\t\tequ\t$D4
p\t\tPROC
A1\t\tout1
A2\t\tpl <tmp
A3\t\tml $10,$20
A4\t\tml #$30,$40
\t\trtl
\t\tENDP
\t\tEND
"""


def assemble(asm: str, d: Path, env_val: str | None) -> tuple[int, str, list[tuple[int, str]]]:
    env = dict(os.environ)
    env.pop("ROSETTA_MACRO_REENTRANT", None)
    if env_val is not None:
        env["ROSETTA_MACRO_REENTRANT"] = env_val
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


def by_line(rows, src_line):
    return [b for n, b in rows if n == src_line]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    lines = SRC.splitlines()
    ln = {k: lines.index(next(x for x in lines if x.startswith(k + "\t"))) + 1 for k in ("A1", "A2", "A3", "A4")}

    with tempfile.TemporaryDirectory(prefix="asm85_") as td:
        rc, out, rows = assemble(a.asmiigs, Path(td), None)
        check("default: assembles with no error", rc == 0 and "rror" not in out, out.strip()[-200:])
        check("two nested calls and the line between expand (pla, nop, pla)",
              by_line(rows, ln["A1"]) == ["68", "EA", "68"], f"{by_line(rows, ln['A1'])}")
        check("pulllong shape emits both pulls (pla/sta <tmp, pla/sta <tmp+2)",
              by_line(rows, ln["A2"]) == ["68", "85 D4", "68", "85 D6"], f"{by_line(rows, ln['A2'])}")
        check("GOTO .c after a nested call resolves (lda/sta $10,$20 then $12,$22)",
              by_line(rows, ln["A3"]) == ["A5 10", "85 20", "A5 12", "85 22"], f"{by_line(rows, ln['A3'])}")
        check("LCLC local survives the nested call (#: ldx #1 after the first move)",
              len(by_line(rows, ln["A4"])) == 3 and by_line(rows, ln["A4"])[-1] == "A2 01 00",
              f"{by_line(rows, ln['A4'])}")

    with tempfile.TemporaryDirectory(prefix="asm85_") as td:
        rc, out, rows = assemble(a.asmiigs, Path(td), "0")
        check("ROSETTA_MACRO_REENTRANT=0 changes nothing (switch removed, ASM-184)",
              by_line(rows, ln["A1"]) == ["68", "EA", "68"], f"{by_line(rows, ln['A1'])}")

    print("FAIL" if failures else "PASS", f"({len(failures)} failure(s))" if failures else "")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
