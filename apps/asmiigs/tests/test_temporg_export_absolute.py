#!/usr/bin/env python3
"""A label inside `PROC temporg ADDR` is exported as a constant.  Ledger ASM-154.

GS.OS/Drivers/AppleDisk3.5/AD3.5.directRD assembles its bank-1 block at a fixed
address:

    read1to1    PROC    temporg  $01bc00
                export  beg_bank1
                ...
    Direct_read ...

and AD3.5.read calls into it from another PROC: `jsl Direct_read`.  Apple's
APPLEDISK3.5 (Disk_1 SYSTEM/DRIVERS) holds `22 18 BD 01` there, jsl $01BD18,
with no relocation record: the label is the fixed address.  asmiigs exported it
as a GEQU of SegDisp ($87) $0001BD18 (segment-relative), so linkiigs added the
block's offset in the load segment and wrote a RELOC: $01D4FA.  References inside
the block were already absolute (no relocation is emitted under temporg).

Checks: the object exports `target` as GEQU Value ($81) $0001BC02; linked, the
caller's `jsl target` is `22 02 BC 01` and the load file has no RELOC record for
it.  An ordinary exported label beside it is still relocatable.

ASM-154a: the PROC's own name is that address too, so `target-blk-1` (the shape
of NetBoot AristotlePatch `QuitEnd-Quit-1` and BASIC.SYSTEM BLaunch
`proglen-Launcher-1`) assembles to the constant 1.

ASM-154b: only from ANOTHER segment.  Inside its own segment a temporg label is
a same-bank label as before (16-bit absolute, no relocation): treating it as a
bank-$01 constant there made 17 of AD3.5.directRD's operands long.
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = ("\t\tMACHINE\tM65816\n"
       "caller\t\tPROC\tEXPORT\n\t\timport\ttarget\n\t\tJSL\ttarget\n\t\tRTL\n\t\tENDP\n"
       "blk\t\tPROC\ttemporg\t$01BC00\n\t\texport\ttarget\n\t\tNOP\n\t\tNOP\ntarget\t\tRTL\n\t\tLDA\ttarget\n\t\tENDP\n"
       "lens\t\tPROC\n\t\tdc.w\ttarget-blk-1\n\t\tENDP\n"
       "\t\tEND\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    a = ap.parse_args()
    a.asmiigs, a.linkiigs, a.dumpiigs = (str(Path(p).resolve()) for p in (a.asmiigs, a.linkiigs, a.dumpiigs))
    with tempfile.TemporaryDirectory(prefix="asm-temporg-") as t:
        tmp = Path(t)
        s, o, out = tmp / "t.aii", tmp / "t.obj", tmp / "t.Load"
        s.write_text(SRC, encoding="ascii", newline="\n")
        r = subprocess.run([a.asmiigs, str(s), "-o", str(o)], capture_output=True, text=True, timeout=60)
        check("fixture assembles", r.returncode == 0 and o.exists(), (r.stdout + r.stderr).strip()[-200:])
        dump = subprocess.run([a.dumpiigs, str(o)], capture_output=True, text=True).stdout
        m = re.search(r"sym=target\b.*?\n\s*\. (\S+)\s+\((\$[0-9A-F]{2})\)\s+value=\$([0-9A-F]+)", dump, re.S)
        got = m.groups() if m else None
        check("target is exported as Value ($81) $0001BC02", got is not None and got[1:] == ("$81", "0001BC02"), got)
        check("caller stays a relocatable label (not a constant)",
              not re.search(r"sym=caller\b.*?\n\s*\. Value", dump), "")
        r = subprocess.run([a.linkiigs, "-x", str(o), "-o", str(out)], capture_output=True, text=True, timeout=60)
        data = out.read_bytes() if r.returncode == 0 and out.exists() else b""
        check("linked: jsl target is 22 02 BC 01", bytes.fromhex("2202BC01") in data,
              (r.stdout + r.stderr).strip()[-200:] or data[:0].hex())
        ob = o.read_bytes() if o.exists() else b""
        check("inside the block, LDA target stays 16-bit absolute (AD 02 BC, not AF 02 BC 01)",
              bytes.fromhex("6bad02bc") in ob and bytes.fromhex("af02bc01") not in ob, "")
        check("target-blk-1 is the constant 1 (lens: CONST 01 00, END, no relocation)",
              ob.endswith(bytes.fromhex("02010000")), ob[-12:].hex())
        ldump = subprocess.run([a.dumpiigs, str(out)], capture_output=True, text=True).stdout if data else ""
        check("linked: no RELOC record", data != b"" and " RELOC" not in ldump,
              "\n".join(l for l in ldump.splitlines() if "RELOC" in l)[:200])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
