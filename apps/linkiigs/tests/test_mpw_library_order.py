#!/usr/bin/env python3
"""Library segments are placed in MPW LinkIIGS's hash-table order.  Ledger LNK-41.

Apple's Installer `main` holds the same 16 GSOString segments as Rosetta's, in another order:
GSTRNEW, C1INPTOC1INP, GSTRRESIZE, GSTRCOMPARE, GSTRDISPOSE, GSTRCONCAT, GSTRASC1INP, GSTRTOGSTR,
PSTRTOGSTR, GSTRERRORCODE, GSTRTOC1INP, PSTRTOC1INP, GSTRTOPSTR, C1INPTOGSTR, MIN,
GSTRCOMPARENOCASE.  It is neither reference order nor alphabetical.  MPW keeps undefined symbols in a
512-bucket table, bucket = (h = h*2 + c over the uppercase name, 16-bit) mod 512.  Each pass scans
the buckets in ascending order and pulls the segment defining each undefined symbol.  A name the
pulled segment needs that lands ahead of the scan is taken in the same pass; one behind it waits
for the next pass.  Names sharing a bucket are taken last-inserted first.  The first 14 names above
rise through buckets 9..494.  MIN (20, needed by PSTRTOGSTR at 366) and GSTRCOMPARENOCASE1 (31,
needed by GSTRCOMPARE at 221) come in pass 2.  GSTRTOGSTR precedes PSTRTOGSTR, and GSTRTOC1INP
precedes PSTRTOC1INP: in both pairs the P* name was referenced first.  By chance one formula in about
14! would order those 14 names.

Checks, through mpwmake (which asks linkiigs for MPW order): the caller references ZULU (273),
ALPHA (129), MIKE (103), BRAVO (175) and DELTA (129, after ALPHA).  ZULU calls ECHO (19, behind the
scan) and MIKE calls HELPLO (471, ahead); both are in a second library object.  Expected placement:
MIKE, DELTA, ALPHA, BRAVO, ZULU, HELPLO, ECHO.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

ROUTINES = {"ALPHA": 0x11, "BRAVO": 0x12, "DELTA": 0x13, "MIKE": 0x14, "ZULU": 0x15,
            "ECHO": 0x16, "HELPLO": 0x17}
CALLS = {"ZULU": "ECHO", "MIKE": "HELPLO"}
EXPECTED = ["MIKE", "DELTA", "ALPHA", "BRAVO", "ZULU", "HELPLO", "ECHO"]


def bucket(name: str) -> int:
    v = 0
    for c in name.upper():
        v = (v * 2 + ord(c)) & 0xFFFF
    return v % 512


def routine(name: str) -> str:
    body = f"{name}\t\tPROC\tEXPORT\n"
    if name in CALLS:
        body += f"\t\tIMPORT\t{CALLS[name]}\n\t\tJSL\t{CALLS[name]}\n"
    return body + f"\t\tLDA\t#${ROUTINES[name]:02X}EE\n\t\tRTL\n\t\tENDP\n"


failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--linkiigs", type=Path, required=True)
    ap.add_argument("--mpwmake", type=Path, required=True)
    a = ap.parse_args()
    assert [bucket(n) for n in ("ZULU", "ALPHA", "MIKE", "BRAVO", "DELTA", "ECHO", "HELPLO")] == \
        [273, 129, 103, 175, 129, 19, 471]
    with tempfile.TemporaryDirectory(prefix="lnk41-") as tmp:
        cwd = Path(tmp)
        caller = "\t\tMACHINE\tM65816\nmain\t\tPROC\tEXPORT\n"
        for name in ("ZULU", "ALPHA", "MIKE", "BRAVO", "DELTA"):
            caller += f"\t\tIMPORT\t{name}\n\t\tJSL\t{name}\n"
        caller += "\t\tRTL\n\t\tENDP\n\t\tEND\n"
        (cwd / "c.aii").write_text(caller, encoding="ascii", newline="\n")
        (cwd / "l1.aii").write_text("\t\tMACHINE\tM65816\n" + "".join(
            routine(n) for n in ("ALPHA", "BRAVO", "DELTA", "MIKE", "ZULU")) + "\t\tEND\n",
            encoding="ascii", newline="\n")
        (cwd / "l2.aii").write_text("\t\tMACHINE\tM65816\n" + "".join(
            routine(n) for n in ("ECHO", "HELPLO")) + "\t\tEND\n", encoding="ascii", newline="\n")
        (cwd / "Makefile").write_text(
            "app ƒ c.aii.obj lib.lib\n\tlinkIIGS -t $B3 c.aii.obj -lib lib.lib -o app\n"
            "c.aii.obj ƒ c.aii\n\tasmIIGS c.aii -o c.aii.obj\n"
            "l1.aii.obj ƒ l1.aii\n\tasmIIGS l1.aii -o l1.aii.obj\n"
            "l2.aii.obj ƒ l2.aii\n\tasmIIGS l2.aii -o l2.aii.obj\n"
            "lib.lib ƒ l1.aii.obj l2.aii.obj\n\tmakelibIIGS -l lib.lib -r l1.aii.obj l2.aii.obj\n",
            encoding="utf-8", newline="\n")
        r = subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                            "--target", "app", "--root", str(cwd),
                            "--asmiigs", str(a.asmiigs.resolve()),
                            "--linkiigs", str(a.linkiigs.resolve())],
                           cwd=cwd, capture_output=True, text=True, timeout=120)
        msg = (r.stderr + r.stdout).strip()[-220:]
        data = (cwd / "app").read_bytes() if (cwd / "app").is_file() else b""
        check("the link succeeds", r.returncode == 0 and bool(data), msg)
        at = {n: data.find(bytes([0xA9, 0xEE, v])) for n, v in ROUTINES.items()}
        check("every routine is linked", all(p >= 0 for p in at.values()), str(at))
        got = sorted(ROUTINES, key=lambda n: at[n])
        check("placement is MPW's hash order: " + ", ".join(EXPECTED), got == EXPECTED,
              "got " + ", ".join(got))
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
