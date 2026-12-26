#!/usr/bin/env python3
"""A `-D NAME=VALUE` symbol is an absolute constant.  Ledger ASM-134.

GS.OS/NetBoot/Makefile assembles IIeBlocks/reloc.aii with `-d P8Size=`catenate ...``
`-d LogonSize=`catenate ...``, and reloc.aii says so: "These would normally be defined from
-d on command line".  Its `TotalSize equ P8Size+LogonSize` was refused: "its relocatable
terms neither cancel nor leave one address".  asmiigs defined each -D symbol without
SYMF_ABSOLUTE, so the relocation-base count (ASM-73/74) took P8Size and LogonSize for two
addresses.  The same values given by EQU assembled.

Checks:
  - `-D P8Size=16509 -D LogonSize=17744`, `TotalSize equ P8Size+LogonSize`, `lda #TotalSize`:
    assembles to A9 CD 85 (34253) with no relocation record, the object equal to the one
    the same values written as EQU give;
  - `lda #Code+P8Size` (a label plus a -D constant) keeps one relocation, as `Code+16509` does.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

BODY = ("TotalSize\tequ\tP8Size+LogonSize\n"
        "\t\tMACHINE\tM65816\n\t\tLONGA\tON\n"
        "Code\t\tPROC\n\t\tlda\t#TotalSize\n\t\tlda\t#Code+P8Size\n\t\tENDP\n\t\tEND\n")
EQUS = "P8Size\t\tequ\t16509\nLogonSize\tequ\t17744\n"

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    asm = os.path.abspath(a.asmiigs)
    with tempfile.TemporaryDirectory(prefix="asm-define-abs-") as tmp:
        def run(name, src, *flags):
            path = os.path.join(tmp, name + ".aii")
            obj = os.path.join(tmp, name + ".obj")
            with open(path, "w", encoding="ascii", newline="\n") as f:
                f.write(src)
            r = subprocess.run([asm, *flags, path, "-o", obj], capture_output=True, text=True)
            return r.returncode, (r.stdout + r.stderr).strip(), open(obj, "rb").read() if os.path.isfile(obj) else b""

        rc, out, by_d = run("d", BODY, "-D", "P8Size=16509", "-D", "LogonSize=17744")
        check("-D P8Size/LogonSize: TotalSize equ P8Size+LogonSize assembles", rc == 0 and by_d, out[-200:])
        check("lda #TotalSize is A9 CD 85", bytes.fromhex("a9cd85") in by_d, by_d[-24:].hex())
        rc, out, by_equ = run("e", EQUS + BODY)
        check("the object equals the one EQU-defined values give", by_d and by_d == by_equ,
              f"{len(by_d)} vs {len(by_equ)} bytes")
        # Code+P8Size: one cRELOC (F5) for the 2-byte field at offset 4, value 16509 = $407D.
        check("lda #Code+P8Size keeps its relocation (cRELOC value $407D)",
              bytes.fromhex("f502000400" + "7d40") in by_d, by_d[-24:].hex())
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
