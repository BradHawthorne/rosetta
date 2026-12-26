#!/usr/bin/env python3
"""A selected segment's definition wins over a name harvested from an unselected one.  Ledger LNK-44.

GSToolbox/Patch/Patch2/makefile links (MPW LinkIIGS module selection)

    :::tl:tl.asm.obj(TLMEMROUTINES,TLSTARTANDSTOP)  ...  ::Patch3:obj:Locator.pch.obj(TLVERSION)

tl.asm and Locator.pch ("ROM 3 patch for TLVersion") both have `TLVersion proc export`; the
selectors take only Locator's.  linkiigs harvests the exported globals of an UNSELECTED
segment too (for make.os's scm.obj equates), first-come, so tl.asm's unselected TLVersion
was registered first and the selected Locator TLVersion was then refused: "symbol
'TLVersion' is defined twice (first at $000000, again at $000000)".  With the duplicate
allowed, references bound to the harvested definition, whose segment is never placed:
"OMF expression references unknown segment N".

Checks (`main.omf tl.omf(TLMEMROUTINES) loc.omf(TLVERSION)`, binary output):
  - links, with no "defined twice" and no "unknown segment";
  - the image holds Locator's TLVersion body (A9 02 03) and not tl's (A9 00 03);
  - main's `jsl TLVersion` targets Locator's body;
  - order reversed (loc.omf(TLVERSION) ahead of tl.omf(TLMEMROUTINES)): the same bodies and
    the jsl still targets Locator (an import, then the placed definition, then the harvest of
    tl's unselected TLVersion: the harvest must not replace a placed definition).
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

MAIN = ("\t\tMACHINE\tM65816\n\t\tLONGA\tON\n"
        "Caller\t\tPROC\tEXPORT\n\t\tIMPORT\tTLVersion\n\t\tIMPORT\tTLMemRoutines\n"
        "\t\tjsl\tTLVersion\n\t\tjsl\tTLMemRoutines\n\t\trtl\n\t\tENDP\n\t\tEND\n")
TL = ("\t\tMACHINE\tM65816\n\t\tLONGA\tON\n"
      "TLMemRoutines\tPROC\tEXPORT\n\t\tlda\t#$0001\n\t\trtl\n\t\tENDP\n"
      "TLVersion\tPROC\tEXPORT\n\t\tlda\t#$0300\n\t\trtl\n\t\tENDP\n\t\tEND\n")
LOC = ("\t\tMACHINE\tM65816\n\t\tLONGA\tON\n"
       "TLVersion\tPROC\tEXPORT\n\t\tlda\t#$0302\n\t\trtl\n\t\tENDP\n\t\tEND\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    asm, link = os.path.abspath(a.asmiigs), os.path.abspath(a.linkiigs)
    with tempfile.TemporaryDirectory(prefix="lnk-sel-harvest-") as tmp:
        for name, src in (("main", MAIN), ("tl", TL), ("loc", LOC)):
            with open(os.path.join(tmp, name + ".aii"), "w", encoding="ascii", newline="\n") as f:
                f.write(src)
            r = subprocess.run([asm, name + ".aii", "-o", name + ".omf"], cwd=tmp, capture_output=True, text=True)
            if r.returncode != 0:
                print(r.stdout + r.stderr)
                return 1

        def linked(*objs):
            out = os.path.join(tmp, "out.bin")
            if os.path.exists(out):
                os.remove(out)
            r = subprocess.run([link, *objs, "--format", "binary", "-o", "out.bin"],
                               cwd=tmp, capture_output=True, text=True)
            data = open(out, "rb").read() if r.returncode == 0 and os.path.isfile(out) else b""
            return r, data

        r, img = linked("main.omf", "tl.omf(TLMEMROUTINES)", "loc.omf(TLVERSION)")
        msg = (r.stdout + r.stderr).strip()
        check("links; no 'defined twice', no 'unknown segment'",
              r.returncode == 0 and "defined twice" not in msg and "unknown segment" not in msg, msg[-220:])
        check("Locator's TLVersion body (A9 02 03) is in the image, tl's (A9 00 03) is not",
              bytes.fromhex("a90203") in img and bytes.fromhex("a90003") not in img, img.hex())
        at = img.find(bytes.fromhex("a90203"))
        want = at.to_bytes(3, "little") if at >= 0 else b"?"
        check("main's jsl TLVersion targets Locator's body",
              len(img) >= 4 and img[0] == 0x22 and img[1:4] == want, img[:4].hex() + " want 22" + want.hex())
        r2, img2 = linked("main.omf", "loc.omf(TLVERSION)", "tl.omf(TLMEMROUTINES)")
        msg2 = (r2.stdout + r2.stderr).strip()
        check("order reversed: links, no 'unknown segment', same bodies",
              r2.returncode == 0 and "unknown segment" not in msg2 and bytes.fromhex("a90203") in img2
              and bytes.fromhex("a90003") not in img2, msg2[-160:])
        # main imports TLVersion before loc defines it, and tl's unselected TLVersion is
        # harvested after: the harvest must not replace the placed definition (Patch2's
        # InitSeg imports SetPort, qd.asm.obj places it, env.asm.obj's unselected SetPort follows).
        at2 = img2.find(bytes.fromhex("a90203"))
        want2 = at2.to_bytes(3, "little") if at2 >= 0 else b"?"
        check("order reversed: main's jsl TLVersion targets Locator's body",
              len(img2) >= 4 and img2[0] == 0x22 and img2[1:4] == want2, img2[:4].hex() + " want 22" + want2.hex())
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
