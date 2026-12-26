#!/usr/bin/env python3
"""A library segment pulled alone brings the same-library segments its INTERSEGs name.  Ledger LNK-40.

With Apple's LIBDICT (GSOS61-79) linkiigs takes one library segment per symbol, as MPW
LinkIIGS does.  Apple's objects reach another module by label (LEXPR `PushLabel GSTRERRORCODE`),
so that is enough for them.  asmiigs writes a reference to another module of the same file as a
cINTERSEG by segment number: GString.lib.obj's routines name its leading data module
(GSTRERRORCODE) as segment 1.  Pulled alone, such a segment named a segment that was never
loaded ("INTERSEG relocation references unknown segment 37"), and Installer.Load could not link.

Checks, on a makefile whose library object has `tbl PROC` (data, not exported), `used PROC
EXPORT` doing `LDA >tbl` and `unused PROC EXPORT`, linked after a caller of `used`:
  - the link succeeds;
  - the code is 12 bytes: caller 5 + used 5 + tbl 2, and `unused` is absent;
  - used's operand addresses tbl's $BEEF in the linked segment.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

CALLER = "\t\tMACHINE\tM65816\nmain\t\tPROC\tEXPORT\n\t\tJSL\tused\n\t\tRTL\n\t\tENDP\n\t\tEND\n"
LIB = ("\t\tMACHINE\tM65816\n"
       "tbl\t\tPROC\n\t\tDC.W\t$BEEF\n\t\tENDP\n"
       "used\t\tPROC\tEXPORT\n\t\tLDA\t>tbl\n\t\tRTL\n\t\tENDP\n"
       "unused\t\tPROC\tEXPORT\n\t\tLDA\t#$5678\n\t\tRTL\n\t\tENDP\n\t\tEND\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def code_segment(d: bytes):
    """(LENGTH, LCONST bytes) of the first load segment that is not ~ExpressLoad."""
    pos = 0
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        if bc < 0x2C or bc > len(d) - pos:
            break
        if struct.unpack_from("<H", d, pos + 0x14)[0] != 0x8001:
            dd = struct.unpack_from("<H", d, pos + 0x2A)[0]
            body = b""
            if d[pos + dd] == 0xF2:
                ln = struct.unpack_from("<I", d, pos + dd + 1)[0]
                body = d[pos + dd + 5:pos + dd + 5 + ln]
            return struct.unpack_from("<I", d, pos + 8)[0], body
        pos += bc
    return None, b""


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--linkiigs", type=Path, required=True)
    ap.add_argument("--mpwmake", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="lnk40-") as tmp:
        cwd = Path(tmp)
        (cwd / "c.aii").write_text(CALLER, encoding="ascii", newline="\n")
        (cwd / "l.aii").write_text(LIB, encoding="ascii", newline="\n")
        (cwd / "Makefile").write_text(
            "app ƒ c.aii.obj lib.lib\n\tlinkIIGS -t $B3 c.aii.obj -lib lib.lib -o app\n"
            "c.aii.obj ƒ c.aii\n\tasmIIGS c.aii -o c.aii.obj\n"
            "l.aii.obj ƒ l.aii\n\tasmIIGS l.aii -o l.aii.obj\n"
            "lib.lib ƒ l.aii.obj\n\tmakelibIIGS -l lib.lib -r l.aii.obj\n",
            encoding="utf-8", newline="\n")
        r = subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                            "--target", "app", "--root", str(cwd),
                            "--asmiigs", str(a.asmiigs.resolve()),
                            "--linkiigs", str(a.linkiigs.resolve())],
                           cwd=cwd, capture_output=True, text=True, timeout=120)
        msg = (r.stderr + r.stdout).strip()[-220:]
        data = (cwd / "app").read_bytes() if (cwd / "app").is_file() else b""
        check("the link succeeds", r.returncode == 0 and bool(data), msg)
        length, body = code_segment(data)
        check("code is 12 bytes (caller 5 + used 5 + tbl 2), unused absent",
              length == 12 and b"\xa9\x78\x56" not in body, f"length={length} body={body.hex()}")
        at = body.find(b"\xaf")            # LDA long
        tbl = body.find(b"\xef\xbe")
        ok = at >= 0 and tbl >= 0 and at + 4 <= len(body) and \
            (body[at + 1] | body[at + 2] << 8 | body[at + 3] << 16) == tbl
        check("used's LDA >tbl addresses tbl's $BEEF", ok, f"lda@{at} tbl@{tbl} body={body.hex()}")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
