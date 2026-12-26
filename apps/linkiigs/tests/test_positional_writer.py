#!/usr/bin/env python3
"""Verify real GLOBAL positions across data, DS, EXPR and empty segments.

Walk the wire independently: matching an E6 byte inside data cannot pass this
test. Absolute equates remain GEQU and final load files have no symbol records.
"""
from __future__ import annotations

import argparse
from pathlib import Path
import struct
import subprocess
import tempfile


SOURCE = """ MACHINE 65816
Data PROC
 EXPORT first,in_pad,ref,after_ref,last,alias,inner,relative
 IMPORT ZERO
first DB $AA
relative EQU first+3
 DS 16
in_pad DS 18
ref DL ZERO
inner EQU ref+1
after_ref DB $BB
alias ANOP
last ANOP
 ENDP
Empty PROC
 EXPORT void_label
void_label ANOP
 ENDP
"""

CONSTANT_SOURCE = """ MACHINE 65816
Constants PROC
 EXPORT ZERO,SMALL
ZERO GEQU 0
SMALL GEQU 3
 ENDP
"""

RUNNER = """ MACHINE 65816
 LONGA ON
 LONGI ON
Main PROC
 IMPORT first,inner,after_ref
 LDA #inner
 SEC
 SBC #first
 STA >$004000
 LDA #after_ref
 SEC
 SBC #first
 STA >$004002
 STP
 ENDP
"""


def u32(data, offset):
    return struct.unpack_from("<I", data, offset)[0]


def inspect(data):
    symbols = {}
    record_kinds = []
    seg_start = 0
    while seg_start < len(data):
        end = seg_start + u32(data, seg_start)
        assert seg_start < end <= len(data), "BYTECNT does not frame a complete segment"
        p = seg_start + struct.unpack_from("<H", data, seg_start + 42)[0]
        logical = 0
        while p < end:
            op = data[p]
            p += 1
            record_kinds.append(op)
            if op == 0:
                assert p == end, "END disagrees with BYTECNT"
                break
            if op <= 0xDF:
                p += op
                logical += op
            elif op in (0xF1, 0xF2):
                length = u32(data, p)
                p += 4
                logical += length
                if op == 0xF2:
                    p += length
            elif op in (0xE6, 0xEF, 0xE7, 0xF0):
                n = data[p]
                name = data[p + 1:p + 1 + n].decode("ascii")
                p += 1 + n
                assert data[p:p + 2] == b"\0\0", "nonstandard symbol attributes"
                operation = data[p + 2]
                p += 4
                value = logical
                if op in (0xE7, 0xF0):
                    assert data[p] in (0x81, 0x87), "unexpected equate expression"
                    value = u32(data, p + 1)
                    p += 5
                    assert data[p] == 0
                    p += 1
                assert name not in symbols, f"duplicate symbol {name}"
                symbols[name] = (op, value, operation)
            elif op in (0xEB, 0xF3):
                logical += data[p]
                p += 1
                while data[p]:
                    token = data[p]
                    p += 1
                    if token in (0x81, 0x87):
                        p += 4
                    elif 0x82 <= token <= 0x86:
                        p += 1 + data[p]
                    else:
                        assert token <= 0x15, f"unexpected expression token {token:02X}"
                p += 1
            elif op in (0xE2, 0xE3, 0xF5, 0xF6):
                if op == 0xE3:
                    assert struct.unpack_from("<H", data, p + 6)[0] == 1, \
                        "generated full INTERSEG must identify the current file as 1"
                p += {0xE2: 10, 0xE3: 14, 0xF5: 6, 0xF6: 7}[op]
            elif op == 0xF7:
                p += 4 + u32(data, p)
            else:
                raise AssertionError(f"unexpected record {op:02X} at {p - 1:X}")
            assert p <= end, "record crosses BYTECNT"
        else:
            raise AssertionError("segment has no END")
        assert logical == u32(data, seg_start + 8), "logical length changed"
        seg_start = end
    return symbols, record_kinds


def check_labels(symbols, *, linked=False):
    base = symbols["first"][1] if linked else 0
    for name, offset in {"first": 0, "in_pad": 17, "ref": 35,
                         "after_ref": 39, "alias": 40, "last": 40}.items():
        op, value, _ = symbols[name]
        assert op == 0xE6, f"{name}: wanted GLOBAL, got {op:02X}"
        assert value == base + offset, f"{name}: {value} != {base + offset}"
    assert symbols["void_label"][0] == 0xE6
    assert symbols["inner"][1] == base + 36
    assert symbols["inner"][0] == (0xE6 if linked else 0xE7)
    assert symbols["relative"][1] == base + 3
    assert symbols["relative"][0] == (0xE6 if linked else 0xE7)
    for name, value in (("ZERO", 0), ("SMALL", 3)):
        assert symbols[name] == (0xE7, value, ord("G")), f"absolute {name} changed"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--linkiigs", type=Path, required=True)
    ap.add_argument("--sim", type=Path, required=True)
    args = ap.parse_args()
    asm, link, sim = args.asmiigs.resolve(), args.linkiigs.resolve(), args.sim.resolve()
    failures = []
    with tempfile.TemporaryDirectory(prefix="positional-writer-") as td:
        work = Path(td)
        (work / "source.s").write_text(SOURCE, encoding="utf-8")
        (work / "constants.s").write_text(CONSTANT_SOURCE, encoding="utf-8")
        (work / "runner.s").write_text(RUNNER, encoding="utf-8")

        def run(tool, *argv):
            result = subprocess.run([str(tool), *argv], cwd=work,
                                    capture_output=True, text=True, timeout=30)
            assert result.returncode == 0, result.stdout + result.stderr

        run(asm, "source.s", "-o", "source.omf")
        run(asm, "constants.s", "-o", "constants.omf")
        run(asm, "runner.s", "-o", "runner.omf")
        for label, mode in (("assembler", None), ("linked object", []),
                            ("load file", ["--load-file"])):
            try:
                if mode is None:
                    path = work / "source.omf"
                else:
                    run(link, "source.omf", "constants.omf", *mode, "-o", "linked.omf")
                    path = work / "linked.omf"
                symbols, kinds = inspect(path.read_bytes())
                if mode is None:
                    symbols.update(inspect((work / "constants.omf").read_bytes())[0])
                if mode == ["--load-file"]:
                    assert not symbols, "load file contains object symbol records"
                    assert 0xEB not in kinds, "load file contains unresolved expressions"
                else:
                    check_labels(symbols, linked=mode is not None)
                print(f"PASS: {label} symbols and logical offsets")
            except AssertionError as e:
                failures.append(f"{label}: {e}")
        # Independent execution proves the SegDisp equate inside EXPR retains
        # its offset through both readers, not merely through the wire walker.
        direct = bytearray()
        number = 1
        for filename in ("runner.omf", "source.omf", "constants.omf"):
            blob = bytearray((work / filename).read_bytes())
            offset = 0
            while offset < len(blob):
                struct.pack_into("<H", blob, offset + 34, number)
                number += 1
                offset += u32(blob, offset)
            direct.extend(blob)
        (work / "direct.omf").write_bytes(direct)
        try:
            for base in ("2000", "8000"):
                run(sim, "direct.omf", base, "4000:16=0024", "4002:16=0027")
            for mode in ([], ["--load-file"]):
                run(link, "runner.omf", "source.omf", "constants.omf",
                    *mode, "--base", "0x2000", "-o", "executed.omf")
                for base in ("2000", "8000"):
                    run(sim, "executed.omf", base, "4000:16=0024", "4002:16=0027")
            print("PASS: positional labels and interior equates execute at two load bases")
        except AssertionError as e:
            failures.append(f"execution: {e}")
        # A target beyond $FFFF forces full INTERSEG instead of compact F6.
        # Apple Loader/Relocation.a substitutes CFileNum only for file number 1.
        (work / "wide-main.s").write_text(
            "Main PROC\n IMPORT far_label\n JML far_label\n ENDP\n")
        (work / "wide-target.s").write_text(
            "Provider PROC\n EXPORT far_label\nanchor RTL\nfar_label EQU anchor+$10000\n ENDP\n")
        try:
            run(asm, "wide-main.s", "-o", "wide-main.omf")
            run(asm, "wide-target.s", "-o", "wide-target.omf")
            run(link, "--load-file", "-lseg", "FIRST", "wide-main.omf",
                "-lseg", "SECOND", "wide-target.omf", "-o", "wide.omf")
            _, kinds = inspect((work / "wide.omf").read_bytes())
            assert 0xE3 in kinds, "wide control did not exercise full INTERSEG"
            print("PASS: generated wide INTERSEG targets file 1")
        except AssertionError as e:
            failures.append(f"wide INTERSEG: {e}")
    if failures:
        print("FAIL: " + "\n".join(failures))
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
