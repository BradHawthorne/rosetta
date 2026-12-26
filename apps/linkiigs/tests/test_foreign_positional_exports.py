#!/usr/bin/env python3
"""Execute foreign positional GLOBAL labels alongside literal GEQU constants.

The assembler currently writes label GEQUs (L65-13), so assembling both sides
cannot exercise foreign label placement. Build the defining object directly
from the OMF layout, including aliases, DS/EXPR boundaries, LOCAL records and
an empty segment. Check both the direct simulator bridge and linker outputs.
"""
from __future__ import annotations

import argparse
from pathlib import Path
import struct
import subprocess
import tempfile

from test_library_archive import libdict_segment


MAIN = """ MACHINE 65816
 LONGA ON
 LONGI ON
Main PROC
 IMPORT CONSTANT,SMALL,ZERO,helper,alias,start,middle,finish
 LDA #CONSTANT
 STA >$004000
 LDA #5
 JSL helper
 JSL alias
 STA >$004002
 LDA #SMALL
 STA >$004004
 LDA #ZERO
 STA >$004006
 LDA #middle
 SEC
 SBC #start
 STA >$004008
 LDA #finish
 SEC
 SBC #helper
 STA >$00400A
 STP
 ENDP
"""


def u32(value: int) -> bytes:
    return struct.pack("<I", value)


def symbol(name: str, opcode: int = 0xE6) -> bytes:
    return bytes((opcode, len(name))) + name.encode("ascii") + b"\0\0N\0"


def equate(name: str, value: int) -> bytes:
    return (bytes((0xE7, len(name))) + name.encode("ascii") + b"\0\0G\0"
            + b"\x81" + u32(value) + b"\0")


def segment(name: str, number: int, length: int, body: bytes) -> bytes:
    header = bytearray(55 + len(name))
    struct.pack_into("<I", header, 0, len(header) + len(body) + 1)
    struct.pack_into("<I", header, 8, length)
    header[14:16] = b"\x04\x02"
    struct.pack_into("<I", header, 16, 0x10000)
    struct.pack_into("<H", header, 34, number)
    struct.pack_into("<HH", header, 40, 44, len(header))
    header[44:54] = b" " * 10
    header[54:] = bytes((len(name),)) + name.encode("ascii")
    return bytes(header) + body + b"\0"


def foreign_object(*, misplaced_helper: bool = False, first_segment: int = 2) -> bytes:
    body = symbol("start")
    if misplaced_helper:
        body += symbol("helper")
    body += b"\x01\xea"                         # offset 1
    body += b"\xeb\x03\x83\x04ZERO\0"          # offset 4
    body += b"\xf1" + u32(6) + symbol("middle")   # offset 10
    body += b"\xf1" + u32(23)                    # offset 33
    if not misplaced_helper:
        body += symbol("helper")
    body += symbol("alias") + b"\x01\x18"       # CLC, offset 34
    body += symbol("local_helper", 0xEF)
    body += b"\x04\x69\x03\x00\x6b"            # ADC #3; RTL, offset 38
    body += symbol("finish")
    body += equate("CONSTANT", 0xC030) + equate("SMALL", 3) + equate("ZERO", 0)
    return (segment("FOREIGN", first_segment, 38, body)
            + segment("EMPTY", first_segment + 1, 0,
                      symbol("empty") + symbol("local_helper", 0xEF)))


def main() -> int:
    parser = argparse.ArgumentParser()
    for name in ("asmiigs", "linkiigs", "sim"):
        parser.add_argument("--" + name, type=Path, required=True)
    args = parser.parse_args()
    tools = {name: getattr(args, name).resolve() for name in ("asmiigs", "linkiigs", "sim")}
    assertions = ("4000:16=C030", "4002:16=000B", "4004:16=0003",
                  "4006:16=0000", "4008:16=000A", "400A:16=0005")
    failures = []
    with tempfile.TemporaryDirectory(prefix="foreign-positional-exports-") as td:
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
        (work / "foreign.omf").write_bytes(foreign_object())
        exports = ("CONSTANT", "SMALL", "ZERO", "helper", "alias", "start", "middle", "finish")
        (work / "foreign.lib").write_bytes(libdict_segment([(name, 1, 1) for name in exports])
                                          + foreign_object(first_segment=1))
        main_bytes = (work / "main.omf").read_bytes()
        (work / "direct.omf").write_bytes(main_bytes + foreign_object())
        for base in ("2000", "8000"):
            run("sim", "direct.omf", base, *assertions)
        for inputs in (["foreign.omf"], ["-L", ".", "-l", "foreign"]):
            for mode in ([], ["--load-file"]):
                if run("linkiigs", "main.omf", *inputs, "--base", "0x2000",
                       *mode, "-o", "linked.omf"):
                    for base in ("2000", "8000"):
                        run("sim", "linked.omf", base, *assertions)
        # A positional address must actually drive execution: moving helper
        # into padding must fail, not merely preserve a plausible symbol list.
        (work / "misplaced.omf").write_bytes(main_bytes + foreign_object(misplaced_helper=True))
        run("sim", "misplaced.omf", "2000", *assertions, expect_success=False)
        # LOCAL must not be promoted to a global definition as a shortcut for
        # removing the false import. A different object cannot import it.
        private_import = MAIN.replace(" IMPORT CONSTANT,", " IMPORT local_helper,CONSTANT,")
        private_import = private_import.replace(" STP", " LDA #local_helper\n STP")
        (work / "private_import.s").write_text(private_import, encoding="utf-8")
        if run("asmiigs", "private_import.s", "-o", "private_import.omf"):
            for inputs in (["foreign.omf"], ["-L", ".", "-l", "foreign"]):
                run("linkiigs", "private_import.omf", *inputs, "-o", "private.omf",
                    expect_success=False, error_text="Undefined symbol 'local_helper'")
    if failures:
        print("FAIL: " + "\n".join(failures))
        return 1
    print("PASS: foreign positional labels and absolute equates execute at both load bases "
          "from objects and archives; local symbols stay private; negative controls fail")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
