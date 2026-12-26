#!/usr/bin/env python3
"""Execute imported absolute equates and relocatable labels at two load bases.

The old org-relocation test inspected an absolute GEQU before linking.  The
linker then added its defining segment's address and emitted a load relocation,
so $C030 became $E038 without a diagnostic.  Small and zero constants prevent
an address-range heuristic from passing this test.
"""
from __future__ import annotations

import argparse
from pathlib import Path
import struct
import subprocess
import tempfile

MAIN = """ MACHINE 65816
Main PROC
 IMPORT CONSTANT,SMALL,ZERO,helper
 LDA #CONSTANT
 STA >$004000
 LDA #5
 JSL helper
 STA >$004002
 LDA #SMALL
 STA >$004004
 LDA #ZERO
 STA >$004006
 STP
 ENDP
"""
CONSTANTS = """ MACHINE 65816
Constants PROC
 EXPORT CONSTANT,SMALL,ZERO,helper
CONSTANT GEQU $C030
SMALL GEQU 3
ZERO GEQU 0
 NOP
helper CLC
 ADC #3
 RTL
 ENDP
"""


def main() -> int:
    ap = argparse.ArgumentParser()
    for tool in ("asmiigs", "linkiigs", "sim"):
        ap.add_argument("--" + tool, type=Path, required=True)
    args = ap.parse_args()
    tools = {name: getattr(args, name).resolve() for name in ("asmiigs", "linkiigs", "sim")}
    failures = []
    with tempfile.TemporaryDirectory(prefix="absolute-exports-") as td:
        work = Path(td)

        def run(name: str, *command: str) -> bool:
            result = subprocess.run([str(tools[name]), *command], cwd=work,
                                    capture_output=True, text=True, timeout=60)
            if result.returncode:
                failures.append(f"{name} {' '.join(command)}: {result.stdout}{result.stderr}")
                return False
            return True

        (work / "main.s").write_text(MAIN, encoding="utf-8")
        (work / "constants.s").write_text(CONSTANTS, encoding="utf-8")
        if not run("asmiigs", "main.s", "-o", "main.omf"):
            print("FAIL: " + failures[-1]); return 1
        if not run("asmiigs", "constants.s", "-o", "constants.omf"):
            print("FAIL: " + failures[-1]); return 1
        constants = bytearray((work / "constants.omf").read_bytes())
        struct.pack_into("<H", constants, 34, 2)
        (work / "direct.omf").write_bytes((work / "main.omf").read_bytes() + constants)
        asserts = ("4000:16=C030", "4002:16=0008", "4004:16=0003", "4006:16=0000")
        for base in ("2000", "8000"):
            run("sim", "direct.omf", base, *asserts)
        for mode in ([], ["--load-file"]):
            if run("linkiigs", "main.omf", "constants.omf", "--base", "0x2000",
                   *mode, "-o", "linked.omf"):
                for base in ("2000", "8000"):
                    run("sim", "linked.omf", base, *asserts)
    if failures:
        print("FAIL: " + "\n".join(failures))
        return 1
    print("PASS: absolute exports stay constant; imported function labels relocate at both load bases")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
