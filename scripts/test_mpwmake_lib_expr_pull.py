#!/usr/bin/env python3
"""A library member's expression record pulls the member that defines its name.  Ledger LNK-50.

LNK-03 registered the names a segment's extern_refs import, so resolve_libraries() pulls the
library members that define them.  A name carried by an expression record (EXPR, RELEXPR, ...)
was never registered: the Installer's GString.lib, linked with `-lib`, has GStrCompare branching
to GStrCompareNoCase, and once that branch is a RELEXPR (asmiigs ASM-156) the link failed with
"Undefined symbol" -- the defining member was never pulled.

Fixture: lib.lib = makelibIIGS of a.aii (LibA: `brl LibB`, LibB imported, so a RELEXPR, ASM-65)
and b.aii (LibB).  The caller calls LibA only.  Checks: it links, holds LibB's code, and the BRL
lands on it.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

CALLER = "\t\tMACHINE\tM65816\nMain\t\tPROC\tEXPORT\n\t\tIMPORT\tLibA\n\t\tJSL\tLibA\n\t\tRTL\n\t\tENDP\n\t\tEND\n"
LIB_A = "\t\tMACHINE\tM65816\nLibA\t\tPROC\tEXPORT\n\t\tIMPORT\tLibB\n\t\tbrl\tLibB\n\t\tENDP\n\t\tEND\n"
LIB_B = "\t\tMACHINE\tM65816\nLibB\t\tPROC\tEXPORT\n\t\tLDA\t#$4321\n\t\tRTL\n\t\tENDP\n\t\tEND\n"

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def image(d: bytes) -> bytes:
    """The memory image of a single-segment load file."""
    if len(d) < 44:
        return b""
    p, img = struct.unpack_from("<H", d, 42)[0], bytearray()
    end = struct.unpack_from("<I", d, 0)[0]
    while p < end and d[p]:
        op = d[p]
        if op <= 0xDF:
            img += d[p + 1:p + 1 + op]; p += 1 + op
        elif op == 0xF2:
            k = struct.unpack_from("<I", d, p + 1)[0]; img += d[p + 5:p + 5 + k]; p += 5 + k
        elif op == 0xE6:
            p += 2 + d[p + 1] + 4
        else:
            break
    return bytes(img)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--linkiigs", type=Path, required=True)
    ap.add_argument("--mpwmake", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="mpwmake-libexpr-") as tmp:
        cwd = Path(tmp)
        for name, src in (("c.aii", CALLER), ("a.aii", LIB_A), ("b.aii", LIB_B)):
            (cwd / name).write_text(src, encoding="ascii", newline="\n")
        (cwd / "Makefile").write_text(
            "app ƒ c.aii.obj lib.lib\n"
            "\tlinkIIGS -x c.aii.obj -lib lib.lib -o app\n"
            "c.aii.obj ƒ c.aii\n\tasmIIGS c.aii -o c.aii.obj\n"
            "a.aii.obj ƒ a.aii\n\tasmIIGS a.aii -o a.aii.obj\n"
            "b.aii.obj ƒ b.aii\n\tasmIIGS b.aii -o b.aii.obj\n"
            "lib.lib ƒ a.aii.obj b.aii.obj\n\tmakelibIIGS -l lib.lib -r a.aii.obj b.aii.obj\n",
            encoding="utf-8", newline="\n")
        r = subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                            "--target", "app", "--root", str(cwd),
                            "--asmiigs", str(a.asmiigs.resolve()),
                            "--linkiigs", str(a.linkiigs.resolve())],
                           cwd=cwd, capture_output=True, text=True, timeout=120)
        out = cwd / "app"
        img = image(out.read_bytes()) if out.is_file() else b""
        msg = (r.stderr + r.stdout).strip()[-240:]
        check("links", r.returncode == 0 and bool(img), msg)
        libb = img.find(b"\xa9\x21\x43\x6b")
        check("holds LibB (LDA #$4321 / RTL)", libb >= 0, img.hex())
        brl = img.find(b"\x82")
        lands = brl + 3 + struct.unpack_from("<h", img, brl + 1)[0] if 0 <= brl < len(img) - 2 else -1
        check("LibA's BRL lands on LibB", libb >= 0 and lands == libb, f"{lands} vs {libb}")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
