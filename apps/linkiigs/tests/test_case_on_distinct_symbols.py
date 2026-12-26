#!/usr/bin/env python3
"""Names that differ only in case, defined under CASE ON, are two symbols.  Ledger LNK-55.

GS.OS/Loader/Loader.a says `CASE ON` and includes both ExpressLoad.a, whose routines are
`load_segment` and `find_Segment`, and Segments.a, whose are `Load_Segment PROC` and
`Find_Segment PROC`.  asmiigs keeps them apart (four GLOBALs in Loader.obj), and Apple's
LinkIIGS linked GS.OS/MakeFiles/make.os's Loader.  linkiigs folds case by default (LNK-13:
asmiigs's default is CASE OFF), saw each pair as one name defined twice, and stopped.

A second definition that differs from a defined name only in case is now its own symbol, and
a reference takes the definition spelled exactly as it is before a case-folded one.

Checks (one CASE ON source; Foo loads $1111, foo loads $2222; P calls both by name):
  * the link succeeds;
  * `jsl Foo` reaches Foo and `jsl foo` reaches foo;
  * CASE OFF, one definition `Bar` and `jsl BAR`: still one symbol (LNK-13 unchanged).
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

CASE_ON = ("        MACHINE M65816\n"
           "        CASE    ON\n"
           "P       PROC\n"
           "        jsl     Foo\n"
           "        jsl     foo\n"
           "        rtl\n"
           "        ENDP\n"
           "Foo     PROC\n"
           "        lda     #$1111\n"
           "        rtl\n"
           "        ENDP\n"
           "foo     PROC\n"
           "        lda     #$2222\n"
           "        rtl\n"
           "        ENDP\n"
           "        END\n")
CASE_OFF = ("        MACHINE M65816\n"
            "Q       PROC\n"
            "        jsl     BAR\n"
            "        rtl\n"
            "        ENDP\n"
            "Bar     PROC\n"
            "        lda     #$3333\n"
            "        rtl\n"
            "        ENDP\n"
            "        END\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def image(path: Path) -> bytes:
    """The first segment's code: its LCONST and CONST data in order, GLOBAL records skipped."""
    data = path.read_bytes()
    bytecnt = struct.unpack_from("<I", data, 0)[0]
    pos = struct.unpack_from("<H", data, 0x2A)[0]
    out = bytearray()
    while pos < bytecnt and data[pos] != 0:
        op = data[pos]
        if op == 0xF2:                                   # LCONST
            n = struct.unpack_from("<I", data, pos + 1)[0]
            out += data[pos + 5:pos + 5 + n]
            pos += 5 + n
        elif op == 0xE6:                                 # GLOBAL: name, length, type, private
            pos += 2 + data[pos + 1] + 4
        elif op <= 0xDF:                                 # CONST
            out += data[pos + 1:pos + 1 + op]
            pos += 1 + op
        else:
            break
    return bytes(out)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    asm, lnk = str(Path(a.asmiigs).resolve()), str(Path(a.linkiigs).resolve())
    with tempfile.TemporaryDirectory(prefix="lnk-case55-") as t:
        tmp = Path(t)

        def build(name: str, src: str) -> None:
            (tmp / f"{name}.aii").write_text(src, encoding="ascii", newline="\n")
            r = subprocess.run([asm, f"{name}.aii", "-o", f"{name}.obj"], cwd=tmp,
                               capture_output=True, text=True)
            check(f"{name} assembles", r.returncode == 0, (r.stdout + r.stderr)[-200:])

        def link(out: str, *objs: str):
            return subprocess.run([lnk, *objs, "-x", "-org", "$1000", "-o", out], cwd=tmp,
                                  capture_output=True, text=True)

        # Under -org the operands are segment-relative (GSOS61-43): a target's offset.
        build("on", CASE_ON)
        r = link("on.out", "on.obj")
        check("CASE ON: links", r.returncode == 0, (r.stdout + r.stderr).strip()[-240:])
        if r.returncode == 0:
            code = image(tmp / "on.out")
            up, low = code.find(bytes.fromhex("a91111")), code.find(bytes.fromhex("a92222"))
            targets = [int.from_bytes(code[i + 1:i + 4], "little") for i in (0, 4)]
            check("jsl Foo reaches Foo", up > 0 and targets[0] == up, f"${targets[0]:06X} vs ${up:06X}")
            check("jsl foo reaches foo", low > 0 and targets[1] == low, f"${targets[1]:06X} vs ${low:06X}")
        build("off", CASE_OFF)
        r = link("off.out", "off.obj")
        ok, detail = r.returncode == 0, (r.stdout + r.stderr).strip()[-200:]
        if ok:
            code = image(tmp / "off.out")
            bar = code.find(bytes.fromhex("a93333"))
            ok = bar > 0 and int.from_bytes(code[1:4], "little") == bar
            detail = code.hex()
        check("CASE OFF: jsl BAR reaches Bar", ok, detail)
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
