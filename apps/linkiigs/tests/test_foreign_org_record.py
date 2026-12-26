#!/usr/bin/env python3
"""A foreign `$E1` ORG record is a signed displacement of the location counter.

ORCA/Linker 2.2.0 (`linker.notes`, change 4 and the ORCA/M manual p. 492
update) and the GS/OS Reference define the ORG record's operand as an offset
from the current location: a positive value reserves that many bytes, as DS
does (`pass2.asm` DoOrg calls DefineDS), and a negative one is the error
"ORG location has been passed".  Both Rosetta readers ignored a non-zero ORG,
so every byte and label after it moved down by the gap.  asmiigs never writes
the record (it pads), so the object is built here from the OMF layout.
"""
from __future__ import annotations

import argparse
from pathlib import Path
import subprocess
import tempfile

from test_foreign_positional_exports import segment, symbol, u32


MAIN = """ MACHINE 65816
 LONGA ON
 LONGI ON
Main PROC
 IMPORT start,helper
 JSL helper
 STA >$004000
 LDA #helper
 SEC
 SBC #start
 STA >$004002
 STP
 ENDP
"""


def foreign_object(org: int) -> bytes:
    body = symbol("start")
    body += b"\x01\xea"                       # NOP, offset 0
    body += b"\xe1" + u32(org & 0xFFFFFFFF)   # ORG +org -> offset 1+org
    body += symbol("helper")
    body += b"\x04\xa9\x34\x12\x6b"           # LDA #$1234; RTL
    return segment("FOREIGN", 2, 1 + max(org, 0) + 4, body)


def main() -> int:
    parser = argparse.ArgumentParser()
    for name in ("asmiigs", "linkiigs", "sim"):
        parser.add_argument("--" + name, type=Path, required=True)
    args = parser.parse_args()
    tools = {name: getattr(args, name).resolve() for name in ("asmiigs", "linkiigs", "sim")}
    # helper is 1 + 5 bytes into the segment; a reader that drops the gap
    # places it at 1, and the JSL still lands on the code, so the distance
    # is what tells the two apart.
    assertions = ("4000:16=1234", "4002:16=0006")
    failures = []
    with tempfile.TemporaryDirectory(prefix="foreign-org-record-") as td:
        work = Path(td)

        def run(name: str, *command: str, expect_success: bool = True,
                error_text: str | None = None) -> bool:
            result = subprocess.run([str(tools[name]), *command], cwd=work,
                                    capture_output=True, text=True, timeout=60)
            success = result.returncode == 0
            if (success != expect_success
                    or (error_text and error_text not in result.stdout + result.stderr)):
                failures.append(f"{name} {' '.join(command)}: exit {result.returncode}\n"
                                f"{result.stdout}{result.stderr}")
            return success

        (work / "main.s").write_text(MAIN, encoding="utf-8")
        if not run("asmiigs", "main.s", "-o", "main.omf"):
            print("FAIL: " + failures[-1])
            return 1
        (work / "foreign.omf").write_bytes(foreign_object(5))
        main_bytes = (work / "main.omf").read_bytes()
        # The simulator loads through lib65816's reader, the linker through
        # liblink's: both must place the gap.
        (work / "direct.omf").write_bytes(main_bytes + foreign_object(5))
        for base in ("2000", "8000"):
            run("sim", "direct.omf", base, *assertions)
        for mode in ([], ["--load-file"]):
            if run("linkiigs", "main.omf", "foreign.omf", "--base", "0x2000",
                   *mode, "-o", "linked.omf"):
                for base in ("2000", "8000"):
                    run("sim", "linked.omf", base, *assertions)
        # A negative displacement moves the counter back over bytes already
        # placed; ORCA refuses it and so must the linker.
        (work / "back.omf").write_bytes(foreign_object(-1))
        run("linkiigs", "main.omf", "back.omf", "-o", "back_linked.omf",
            expect_success=False, error_text="ORG")

    if failures:
        for failure in failures:
            print("FAIL: " + failure)
        return 1
    print("PASS: a foreign $E1 ORG reserves its displacement in both readers; "
          "a negative one is refused")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
