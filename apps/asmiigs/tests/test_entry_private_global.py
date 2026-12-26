#!/usr/bin/env python3
"""ENTRY makes a code label a private GLOBAL at its definition, as MPW AsmIIGS does.  Ledger ASM-124.

A.U.G/Installer/GString.lib declares `Entry GStrCompareNoCase1` inside `GStrCompareNoCase Proc
Export`, and `Entry EmptyTheSet` / `Entry IncludeRangeInSet` inside GStrRemovePunctuation.
Apple's object (the members of A.U.G/Installer/Objects/GSOString.lib) records each as a GLOBAL
with type $4D and private 1, at the label's offset ($0C, $EC, $115).  Its library dictionary
lists them with the private flag.  asmiigs wrote nothing for them (GSOS61-39: "a code label is not
an OMF GLOBAL").  So GSTRCOMPARE's reference had no label to name, and MPW library order (LNK-41)
put GSTRCOMPARENOCASE in the wrong place in Installer's `main`.  A private GLOBAL is file scope
(LNK-26), so another file's public definition of the same name, GSOS61-39's windmgr/WDefProc
case, does not clash with it.

Checks, on a source whose module `first` declares `ENTRY second` and defines `second` 3 bytes in:
  - the object has a GLOBAL `second` with private 1, type $4D, value 3, in segment `first`;
  - linked with a caller in the same file, and with another object that defines a public
    `second PROC EXPORT`, the link succeeds (the private name does not clash);
  - a label that ENTRY does not name gets no GLOBAL.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = ("\t\tMACHINE\tM65816\n"
       "first\t\tPROC\tEXPORT\n\t\tENTRY\tsecond\n\t\tLDA\t#$1234\n"
       "second\t\tNOP\nplain\t\tRTL\n\t\tENDP\n"
       "caller\t\tPROC\tEXPORT\n\t\tJSL\tsecond\n\t\tRTL\n\t\tENDP\n\t\tEND\n")
OTHER = ("\t\tMACHINE\tM65816\n"
         "second\t\tPROC\tEXPORT\n\t\tLDA\t#$5678\n\t\tRTL\n\t\tENDP\n\t\tEND\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def globals_by_segment(d: bytes):
    """{segment name: [(name, type, private, value)]}, value from the GLOBAL's position."""
    from_segments = {}
    pos = 0
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        if bc < 0x2C or bc > len(d) - pos:
            break
        dn = struct.unpack_from("<H", d, pos + 0x28)[0]
        dd = struct.unpack_from("<H", d, pos + 0x2A)[0]
        n = pos + dn + 10
        segname = d[n + 1:n + 1 + d[n]].decode("latin-1")
        out = []
        i, pc, end = pos + dd, 0, pos + bc
        while i < end:
            op = d[i]
            if op == 0:
                break
            if 1 <= op <= 0xDF:
                pc += op; i += 1 + op
            elif op == 0xF2:
                ln = struct.unpack_from("<I", d, i + 1)[0]; pc += ln; i += 5 + ln
            elif op == 0xE6:
                ln = d[i + 1]
                out.append((d[i + 2:i + 2 + ln].decode("latin-1"), d[i + 4 + ln],
                            d[i + 5 + ln], pc))
                i += 6 + ln
            elif op in (0xE2, 0xF5):
                i += 11 if op == 0xE2 else 7
            elif op == 0xE3:
                i += 15
            elif op == 0xF6:
                i += 8
            elif op == 0xF7:
                i += 5 + struct.unpack_from("<I", d, i + 1)[0]
            else:
                break   # expression records: positions past here are not needed
        from_segments[segname] = out
        pos += bc
    return from_segments


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--linkiigs", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm124-") as tmp:
        cwd = Path(tmp)
        (cwd / "a.aii").write_text(SRC, encoding="ascii", newline="\n")
        (cwd / "b.aii").write_text(OTHER, encoding="ascii", newline="\n")
        for src in ("a", "b"):
            r = subprocess.run([str(a.asmiigs), f"{src}.aii", "-o", f"{src}.obj"], cwd=cwd,
                               capture_output=True, text=True, timeout=60)
            if r.returncode != 0:
                check(f"{src}.aii assembles", False, (r.stderr + r.stdout).strip()[-200:])
                return 1
        g = globals_by_segment((cwd / "a.obj").read_bytes())
        first = {name.lower(): (t, p, v) for name, t, p, v in g.get("first", [])}
        check("GLOBAL second: private 1, type $4D, value 3, in segment first",
              first.get("second") == (0x4D, 1, 3), f"{g}")
        check("the plain label (not named by ENTRY) has no GLOBAL", "plain" not in first, f"{g}")
        r = subprocess.run([str(a.linkiigs), "a.obj", "b.obj", "-o", "app"], cwd=cwd,
                           capture_output=True, text=True, timeout=60)
        check("links beside another file's public `second`",
              r.returncode == 0 and (cwd / "app").is_file(),
              (r.stderr + r.stdout).strip()[-200:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
