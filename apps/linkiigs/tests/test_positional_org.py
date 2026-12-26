#!/usr/bin/env python3
"""A later `-org` places the inputs that follow it.  Ledger LNK-63.

GSFirmware/Monitor/Monitor.make links the ROM monitor with no -lseg:

    LinkIIgs -org $FF7600 monitor.obj(MONITOR) -org $FFFFFE monitor.obj(LASTWORD) -o monitor.rel
    MakeBinIIgs monitor.rel -o Monitor

Each `-org` places the segment named after it: MONITOR (35,326 bytes) fills $FF7600 up to
$FFFE, and LASTWORD is the word at $FFFE.  Apple's ROM 3 holds that word ($C074) at $FFFFFE,
and MONITOR's code from $FF7600.  linkiigs took the first `-org` as the link's origin and
refused the second: "-org $FFFFFE conflicts with -org $FF7600".

The two placements are contiguous here, so the output is the plain concatenation from the
first origin.  A later `-org` that does not land where its input would be placed (a gap or
an overlap) has no measured meaning yet, and is refused with both addresses named.

Checks (A: `lda #$1234 / rtl`, 4 bytes; B: `DC.W $C074`):
  * `-org $FF7600 t.obj(A) -org $FF7604 t.obj(B)` links: ORG $FF7600, body a934126b74c0;
  * the same with Monitor's form, A `PROC ORG $FF7600` and B with no ORG: the same 6 bytes
    (B's -org is its place, so the image is fixed at $FF7600, not padded up from 0);
  * `-org $FF7600 t.obj(A) -org $FF7608 t.obj(B)` fails and names $FF7608 and $FF7604;
  * a trailing `-org` with no input after it fails.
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
       "        LONGA   ON\n"
       "        lda     #$1234\n"
       "        rtl\n"
       "        ENDP\n"
       "B       PROC\n"
       "        DC.W    $C074\n"
       "        ENDP\n"
       "        END\n")

# Monitor.aii's form: MONITOR PROC ORG $FF7600, LASTWORD PROC org 0 (no ORG of its own).
SRC_ORG = SRC.replace("A       PROC\n", "A       PROC    ORG $FF7600\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def first_segment(data: bytes) -> tuple[int, bytes]:
    """(ORG, code) of the first OMF v2 segment; LCONST/CONST data, GLOBAL records skipped."""
    if len(data) < 0x2C:
        return -1, b""
    bytecnt = struct.unpack_from("<I", data, 0)[0]
    org = struct.unpack_from("<I", data, 0x18)[0]
    dispdata = struct.unpack_from("<H", data, 0x2A)[0]
    p, end, code = dispdata, bytecnt, bytearray()
    while p < end and data[p] != 0:
        op = data[p]
        if op == 0xF2:
            k = struct.unpack_from("<I", data, p + 1)[0]
            code += data[p + 5:p + 5 + k]
            p += 5 + k
        elif op <= 0xDF:
            code += data[p + 1:p + 1 + op]
            p += 1 + op
        elif op == 0xE6:                      # GLOBAL: name, length word, type, private
            p += 1 + 1 + data[p + 1] + 2 + 1 + 1
        else:
            break
    return org, bytes(code)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    asm, lnk = str(Path(a.asmiigs).resolve()), str(Path(a.linkiigs).resolve())
    with tempfile.TemporaryDirectory(prefix="lnk-posorg-") as t:
        tmp = Path(t)
        (tmp / "t.aii").write_text(SRC, encoding="ascii", newline="\n")
        r = subprocess.run([asm, "t.aii", "-o", "t.obj"], cwd=tmp, capture_output=True, text=True)
        check("assembles", r.returncode == 0, (r.stdout + r.stderr)[-200:])

        r = subprocess.run([lnk, "-x", "-org", "$FF7600", "t.obj(A)", "-org", "$FF7604", "t.obj(B)",
                            "-o", "ok.rel"], cwd=tmp, capture_output=True, text=True)
        check("contiguous -org links", r.returncode == 0, (r.stdout + r.stderr).strip()[-300:])
        out = tmp / "ok.rel"
        org, code = first_segment(out.read_bytes()) if out.is_file() else (-1, b"")
        check("ORG is the first -org, $FF7600", org == 0xFF7600, hex(org))
        check("A then B: a934126b74c0", code == bytes.fromhex("a934126b74c0"), code.hex())

        (tmp / "m.aii").write_text(SRC_ORG, encoding="ascii", newline="\n")
        r = subprocess.run([asm, "m.aii", "-o", "m.obj"], cwd=tmp, capture_output=True, text=True)
        check("Monitor form assembles", r.returncode == 0, (r.stdout + r.stderr)[-200:])
        r = subprocess.run([lnk, "-x", "-org", "$FF7600", "m.obj(A)", "-org", "$FF7604", "m.obj(B)",
                            "-o", "mon.rel"], cwd=tmp, capture_output=True, text=True)
        check("Monitor form links", r.returncode == 0, (r.stdout + r.stderr).strip()[-300:])
        out = tmp / "mon.rel"
        org, code = first_segment(out.read_bytes()) if out.is_file() else (-1, b"")
        check("Monitor form: ORG $FF7600", org == 0xFF7600, hex(org))
        check("Monitor form: a934126b74c0, not padded", code == bytes.fromhex("a934126b74c0"),
              code[:16].hex() + f" ({len(code)} bytes)")

        r = subprocess.run([lnk, "-x", "-org", "$FF7600", "t.obj(A)", "-org", "$FF7608", "t.obj(B)",
                            "-o", "gap.rel"], cwd=tmp, capture_output=True, text=True)
        msg = (r.stdout + r.stderr).strip()
        check("a gap is refused", r.returncode != 0, msg[-300:])
        check("the message names $FF7608 and $FF7604",
              "FF7608" in msg.upper() and "FF7604" in msg.upper(), msg[-300:])

        r = subprocess.run([lnk, "-x", "-org", "$FF7600", "t.obj(A)", "-org", "$FF7604",
                            "-o", "trail.rel"], cwd=tmp, capture_output=True, text=True)
        check("a trailing -org is refused", r.returncode != 0, (r.stdout + r.stderr).strip()[-300:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
