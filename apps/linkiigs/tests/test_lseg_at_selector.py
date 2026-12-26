#!/usr/bin/env python3
"""`obj(@name)` selects the segment `name`, as `obj(name)` does.  Ledger LNK-57.

GS.OS/MakeFiles/make.os builds every SCM and GQuit load segment from selectors with a leading
`@`:

    -lseg scm_seg_0  {Object}scm.obj(@start_seg0) {Object}scm.obj(@oscall_seg) ...
    -lseg gquit.3    {Object}gquit.obj(@seg_e1)

scm.obj's segments are named start_seg0, oscall_seg, ... and gquit.obj's seg_e1.  linkiigs
compared the selector with the `@` still on it, so no selector matched: neither object placed
one segment, every export was only harvested, and the first expression against a harvested
symbol (`lda >e1_msg_address+2` in Init1.Src) failed with "unknown segment".

Checks (PROCs A, B, C in one object):
  * `-lseg ONE g.obj(@B)` places B's bytes and only B's;
  * `g.obj(B)` places the same bytes (the plain form is unchanged);
  * `-lseg TWO g.obj(@C,@A)` places A and C;
  * an `@` selector that names no segment places nothing.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = ("        MACHINE M65816\n"
       "A       PROC\n"
       "        DC.B    $A1,$A2\n"
       "        ENDP\n"
       "B       PROC\n"
       "        DC.B    $B1,$B2,$B3\n"
       "        ENDP\n"
       "C       PROC\n"
       "        DC.B    $C1\n"
       "        ENDP\n"
       "        END\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def segments(data: bytes) -> dict[str, bytes]:
    """name -> code (LCONST/CONST data; GLOBAL skipped; stops at any other record) of each OMF v2 segment."""
    out, pos = {}, 0
    while pos + 0x2C <= len(data):
        bytecnt = struct.unpack_from("<I", data, pos)[0]
        if bytecnt == 0:
            break
        dispname, dispdata = struct.unpack_from("<HH", data, pos + 0x28)
        n = data[pos + dispname + 10]
        name = data[pos + dispname + 11:pos + dispname + 11 + n].decode("latin-1")
        p, end, code = pos + dispdata, pos + bytecnt, bytearray()
        while p < end and data[p] != 0:
            op = data[p]
            if op == 0xF2:
                k = struct.unpack_from("<I", data, p + 1)[0]
                code += data[p + 5:p + 5 + k]
                p += 5 + k
            elif op <= 0xDF:
                code += data[p + 1:p + 1 + op]
                p += 1 + op
            elif op == 0xE6:            # GLOBAL, kept by -x: name, length, type, private
                p += 1 + 1 + data[p + 1] + 4
            else:
                break
        out[name] = bytes(code)
        pos += bytecnt
    return out


def link(lnk: str, tmp: Path, out: str, *groups: str) -> dict[str, bytes]:
    r = subprocess.run([lnk, "-x", "-o", out, *groups], cwd=tmp, capture_output=True, text=True)
    if r.returncode != 0:
        print("    link output: " + (r.stdout + r.stderr).strip()[-300:])
    p = tmp / out
    return segments(p.read_bytes()) if r.returncode == 0 and p.is_file() else {}


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    asm, lnk = str(Path(a.asmiigs).resolve()), str(Path(a.linkiigs).resolve())
    with tempfile.TemporaryDirectory(prefix="lnk-atsel-") as t:
        tmp = Path(t)
        (tmp / "g.aii").write_text(SRC, encoding="ascii", newline="\n")
        r = subprocess.run([asm, "g.aii", "-o", "g.obj"], cwd=tmp, capture_output=True, text=True)
        check("assembles", r.returncode == 0, (r.stdout + r.stderr)[-200:])
        at = link(lnk, tmp, "at.lnk", "-lseg", "ONE", "g.obj(@B)")
        check("g.obj(@B) places B only", at.get("ONE") == bytes.fromhex("b1b2b3"), repr(at))
        plain = link(lnk, tmp, "plain.lnk", "-lseg", "ONE", "g.obj(B)")
        check("g.obj(B) places the same", plain.get("ONE") == bytes.fromhex("b1b2b3"), repr(plain))
        two = link(lnk, tmp, "two.lnk", "-lseg", "TWO", "g.obj(@C,@A)")
        check("g.obj(@C,@A) places A and C", two.get("TWO") == bytes.fromhex("a1a2c1"), repr(two))
        none = link(lnk, tmp, "none.lnk", "-lseg", "ONE", "g.obj(@B)", "-lseg", "NIL", "g.obj(@Z)")
        check("g.obj(@Z) places nothing", not none.get("NIL"), repr(none))
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
