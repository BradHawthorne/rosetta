#!/usr/bin/env python3
"""WRITELN prints its message; one that starts `###` is a warning.  Ledger ASM-176.

MPW AsmIIGS writes WRITELN's operands (strings and expression values, concatenated) to the
diagnostic output, and Apple's own macros report misuse through it with MPW's `###` error marker:
GSFirmware/Firmware.macros.aii's OPCODE (`WRITELN '### ERROR: OPCODE macro needs to have this
opcode added =>',&opcode`) and FillTo (`'### WARNING: FILLTO parameter resulted in a negative
length'`).  asmiigs made WRITELN a no-op, so both defects those messages describe (ASM-104, ASM-175)
assembled with rc 0, no warning and wrong bytes: the corpus sweep counted the files CLEAN.

Checks:
  * `WRITELN 'hello ',2+3` prints `hello 5`, and is not a warning;
  * a macro's `WRITELN '### ERROR: bad =>',&op` prints `### ERROR: bad =>XYZ` once, as a warning;
  * a WRITELN under an IF that is false on the final pass prints nothing (pass 1 is not reported);
  * the bytes are the same as with the WRITELN lines removed; rc is 0.
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
import tempfile
from pathlib import Path

T = "\t"
BODY = [
    T + "MACHINE" + T + "M65816",
    T + "MACRO",
    T + "CHK" + T + "&op",
    T + "WRITELN" + T + "'### ERROR: bad =>',&op",
    T + "MEND",
    "main" + T + "PROC",
    T + "WRITELN" + T + "'hello ',2+3",
    T + "CHK" + T + "XYZ",
    T + "IF" + T + "later-main <> 1 THEN",
    T + "WRITELN" + T + "'### WARNING: only before layout'",
    T + "ENDIF",
    T + "nop",
    "later" + T + "rtl",
    T + "ENDP",
    T + "END", ""]

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-writeln-") as tmp:
        def asm(lines, name):
            src = Path(tmp) / (name + ".aii")
            obj = Path(tmp) / (name + ".obj")
            src.write_text("\n".join(lines), encoding="ascii", newline="\n")
            r = subprocess.run([str(a.asmiigs.resolve()), str(src), "-o", str(obj)],
                               capture_output=True, text=True, timeout=60)
            return r, (obj.read_bytes() if obj.is_file() else None)

        r, obj = asm(BODY, "t")
        out = r.stdout + r.stderr
        check("rc 0", r.returncode == 0, out[-300:])
        check("plain WRITELN prints its value", "hello 5" in out, out[-300:])
        check("### message printed once", out.count("### ERROR: bad =>XYZ") == 1, out[-300:])
        warns = [ln for ln in out.splitlines() if re.search(r"\bwarning\b", ln, re.I)]
        check("one warning line, the ### message", len(warns) == 1 and "### ERROR" in warns[0], str(warns))
        check("false-on-final-pass WRITELN not printed", "only before layout" not in out, out[-300:])
        r2, obj2 = asm([x for x in BODY if "WRITELN" not in x], "u")
        check("object unchanged by WRITELN", obj is not None and obj == obj2)
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
