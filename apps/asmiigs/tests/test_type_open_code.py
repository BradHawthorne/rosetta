#!/usr/bin/env python3
"""&TYPE and &GETENV, and &-functions in an open-code IF.  Ledger ASM-145.

GS.OS/FSTs/AppleShare/Src/Equates.aii, outside any macro:

        if &trim(&type('AFPnew')) = 'UNDEFINED' then
    AFPnew  equ 1
        endif
        ...
    vcr     record 0
        ...
        IF AFPnew THEN
    version ds.w 1
        ENDIF

asmiigs had no &TYPE and expanded no &-function in open code, so the guard was
false, AFPnew stayed undefined, `IF AFPnew` dropped vcr's `version` field, and
FindPath.aii's `ldy #vcr.version` became an external the link could not resolve.
The same file guards DebugCode with `&trim(&getenv('MSDDebugFlag')) = ''`.

Checks (dc.w of each result):
  - open code: the AFPnew guard defines AFPnew = 1;
  - &type of a defined equate is not 'UNDEFINED' (the ELSE arm runs: 2);
  - &getenv of an unset variable is '' (3); of a set one, its value (4);
  - inside a macro, `&type('Q')` is 'UNDEFINED' for an unknown name (5) and not for
    an equate (6);
  - an open-code IF with no &-function is unchanged (7);
  - the answer is pass 1's: in pass 2 `&type('Q')` would see pass 1's own
    `Q equ`, the guard would flip and its ELSE arm would emit $0BAD.  (In
    AppleShare the flip shrank pass 2's line set and Create.aii's `@ok_aux`
    went external.)  The image is exactly the seven words above.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

T = "\t"
VAR = "ROSETTA_ASM145_FLAG"
SRC = "\n".join([
    T + T + "MACHINE" + T + "M65816",
    T + T + "if &trim(&type('AFPnew')) = 'UNDEFINED' then", "AFPnew" + T + T + "equ" + T + "1", T + T + "endif",
    "Def" + T + T + "equ" + T + "9",
    T + T + "if &type('Def') = 'UNDEFINED' then", "Y" + T + T + "equ" + T + "1",
    T + T + "else", "Y" + T + T + "equ" + T + "2", T + T + "endif",
    T + T + "if &trim(&getenv('" + VAR + "')) = '' then", "Z" + T + T + "equ" + T + "3",
    T + T + "else", "Z" + T + T + "equ" + T + "4", T + T + "endif",
    T + T + "MACRO", T + T + "TY" + T + "&n,&a,&b",
    T + T + "if &type(&n) = 'UNDEFINED' then", T + T + "dc.w" + T + "&a",
    T + T + "else", T + T + "dc.w" + T + "&b", T + T + "endif", T + T + "ENDM",
    T + T + "IF 1 THEN", "W" + T + T + "equ" + T + "7", T + T + "ENDIF",
    "X" + T + T + "PROC",
    T + T + "if &type('Q') = 'UNDEFINED' then", "Q" + T + T + "equ" + T + "1",
    T + T + "else", T + T + "dc.w" + T + "$0BAD", T + T + "endif",
    T + T + "dc.w" + T + "AFPnew", T + T + "dc.w" + T + "Y", T + T + "dc.w" + T + "Z",
    T + T + "TY" + T + "'Nope',5,0", T + T + "TY" + T + "'Def',0,6", T + T + "dc.w" + T + "W",
    T + T + "ENDP", T + T + "END", ""])

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def words(a, tmp, flag):
    env = {k: v for k, v in os.environ.items() if k != VAR}
    if flag is not None:
        env[VAR] = flag
    for f in ("a.omf", "a.bin"):
        if os.path.exists(os.path.join(tmp, f)):
            os.remove(os.path.join(tmp, f))
    r = subprocess.run([a.asmiigs, "a.aii", "-o", "a.omf"], cwd=tmp, capture_output=True, text=True, env=env)
    subprocess.run([a.linkiigs, "a.omf", "--format", "binary", "-o", "a.bin"], cwd=tmp, capture_output=True)
    p = os.path.join(tmp, "a.bin")
    img = open(p, "rb").read() if os.path.isfile(p) else b""
    return r, [int.from_bytes(img[i:i + 2], "little") for i in range(0, len(img) - 1, 2)]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-type-") as tmp:
        open(os.path.join(tmp, "a.aii"), "w", encoding="ascii", newline="\n").write(SRC)
        r, w = words(a, tmp, None)
        check("assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        check("open code: &trim(&type('AFPnew')) = 'UNDEFINED' defines AFPnew = 1", w[:1] == [1], str(w))
        check("&type of a defined equate is not 'UNDEFINED' (2)", w[1:2] == [2], str(w))
        check("&getenv of an unset variable is '' (3)", w[2:3] == [3], str(w))
        check("macro: &type of an unknown name is 'UNDEFINED' (5)", w[3:4] == [5], str(w))
        check("macro: &type of an equate is not (6)", w[4:5] == [6], str(w))
        check("open-code IF with no &-function unchanged (7)", w[5:6] == [7], str(w))
        check("pass-1 answer kept: no $0BAD from the ELSE arm", w == [1, 2, 3, 5, 6, 7], str(w))
        r, w = words(a, tmp, "1")
        check("&getenv of a set variable is its value (4)", w[2:3] == [4], str(w))
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
