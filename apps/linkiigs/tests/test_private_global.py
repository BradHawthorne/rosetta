#!/usr/bin/env python3
"""A GLOBAL with the private flag is known only inside its own object file.
Ledger LNK-26.

The OMF GLOBAL ($E6) record carries a private flag after its type byte.  A
private label is file-scoped, the same scope the KIND private attribute gives
a segment name (LNK-23), so several files can each define a private label of
the same name.  GS/OS relies on this: the DirectConnect, MIDI and Namer CDEVs
each have `main PROC`, and ATalk's three sources each have `disp_table PROC`.
linkiigs ignored the flag and stopped those four makefiles with "symbol 'main'
is defined twice".  asmiigs will write a module name this way (ledger ASM-77).

Checks (synthetic OMF v2 objects, the GLOBAL layout MPW and ORCA write):
  - two files each defining private `main` link, and each file's reference
    resolves to its own `main`;
  - a private label does not resolve from another file (undefined);
  - a private label and a public label of the same name in different files:
    the defining file sees its private one, every other file the public one;
  - a public GLOBAL still resolves across files, and two public definitions
    of one name are still a duplicate (LNK-07).
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def pstr(s: str) -> bytes:
    return bytes([len(s)]) + s.encode("ascii")


def lconst(data: bytes) -> bytes:
    return b"\xF2" + struct.pack("<I", len(data)) + data


def lexpr_label(label: str, add: int, size: int = 2) -> bytes:
    """$F3 LEXPR: PushLabel label, Value add, Add, End."""
    return (b"\xF3" + bytes([size]) + b"\x83" + pstr(label) +
            b"\x81" + struct.pack("<I", add) + b"\x01\x00")


def global_rec(name: str, private: int = 0) -> bytes:
    """$E6 GLOBAL at the current location: name, length 0, type 'N', private."""
    return b"\xE6" + pstr(name) + struct.pack("<H", 0) + b"N" + bytes([private])


def segment(name: str, body: list[bytes], length: int, kind: int, segnum: int) -> bytes:
    """One OMF v2 segment (numlen 4, labels as Pascal strings)."""
    data = b"".join(body) + b"\x00"
    dispname = 0x2C
    head_names = b"main      " + pstr(name)
    dispdata = dispname + len(head_names)
    bytecnt = dispdata + len(data)
    hdr = struct.pack("<IIIBBBBIHHIIBBHIHH", bytecnt, 0, length, 0, 0, 4, 2,
                      0x10000, kind, 0, 0, 0, 0, 0, segnum, 0, dispname, dispdata)
    assert len(hdr) == dispname
    return hdr + head_names + data


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    link = Path(a.linkiigs).resolve()

    with tempfile.TemporaryDirectory(prefix="privglobal_") as t:
        tmp = Path(t)

        def run_link(out: str, *objs: str):
            p = tmp / out
            if p.exists():
                p.unlink()
            r = subprocess.run([str(link), *objs, "-o", out, "--format", "binary"],
                               cwd=tmp, capture_output=True, text=True, timeout=60)
            return r, (p.read_bytes() if p.exists() else b"")

        def detail(r, d=b""):
            return f"rc={r.returncode} {(r.stdout + r.stderr).strip()[-160:]!r} bytes={d[:12].hex()}"

        def modfile(fname: str, label: str, marker: int, private: int, kind: int = 0x4000) -> None:
            """Segment `mod`: GLOBAL label at 0, [word -> label+2][marker marker]."""
            (tmp / fname).write_bytes(segment(
                "mod", [global_rec(label, private), lexpr_label(label, 2), lconst(bytes([marker]) * 2)],
                4, kind, 1))

        print("two files, each with a private `main`")
        modfile("a.obj", "main", 0xAA, 1)
        modfile("b.obj", "main", 0xBB, 1)
        r, d = run_link("ab.bin", "a.obj", "b.obj")
        check("they link: a private label is not a duplicate across files",
              r.returncode == 0, detail(r, d))
        check("each file's `main` resolves to its own (A $0002, B $0006)",
              d[:8] == b"\x02\x00\xAA\xAA\x06\x00\xBB\xBB", detail(r, d))

        print("\na private label is not visible from another file")
        (tmp / "user.obj").write_bytes(segment("user", [lexpr_label("main", 0)], 2, 0x0000, 1))
        r, d = run_link("au.bin", "a.obj", "user.obj")
        check("reference to A's private `main` from another file is undefined",
              r.returncode != 0 and "main" in (r.stdout + r.stderr), detail(r, d))

        print("\nprivate and public of the same name")
        modfile("p.obj", "x", 0x11, 1)              # private x
        modfile("q.obj", "x", 0x22, 0, 0x0000)      # public x
        (tmp / "xuser.obj").write_bytes(segment("xuser", [lexpr_label("x", 0)], 2, 0x0000, 1))
        r, d = run_link("pqx.bin", "p.obj", "q.obj", "xuser.obj")
        # p at 0..3, q at 4..7, xuser at 8..9.
        check("they link (one private, one public: no duplicate)", r.returncode == 0, detail(r, d))
        check("the private file sees its own `x` ($0002); the public file its own ($0006)",
              d[:8] == b"\x02\x00\x11\x11\x06\x00\x22\x22", detail(r, d))
        check("a third file sees the public `x` ($0004)", d[8:10] == b"\x04\x00", detail(r, d))

        print("\npublic labels are unchanged")
        modfile("c.obj", "pub", 0xCC, 0, 0x0000)
        (tmp / "puser.obj").write_bytes(segment("puser", [lexpr_label("pub", 0)], 2, 0x0000, 1))
        r, d = run_link("cp.bin", "c.obj", "puser.obj")
        check("a public GLOBAL resolves from another file (pub = $0000)",
              r.returncode == 0 and d[4:6] == b"\x00\x00" and d[:4] == b"\x02\x00\xCC\xCC", detail(r, d))
        modfile("c2.obj", "pub", 0xDD, 0, 0x0000)
        r, d = run_link("cc.bin", "c.obj", "c2.obj")
        check("two public definitions of one name are still a duplicate (LNK-07)",
              r.returncode != 0 and "defined twice" in (r.stdout + r.stderr), detail(r, d))

    print()
    if failures:
        print(f"FAIL: private_global - {len(failures)} assertion(s): {failures}")
        return 1
    print("PASS: private_global")
    return 0


if __name__ == "__main__":
    sys.exit(main())
