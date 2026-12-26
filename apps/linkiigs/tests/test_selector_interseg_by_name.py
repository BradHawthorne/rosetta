#!/usr/bin/env python3
"""An INTERSEG into a segment an obj(SEG) selector dropped binds by name.  Ledger LNK-45.

GSToolbox/Patch/Patch2/makefile replaces Memory Manager routines by linking its own
:obj:mm.asm.obj (patched XSearch, ...) and selecting only some modules of the original,
`:::mm:mm.asm.obj(REALFREEMEM,SEARCHUPFAST,...)`.  A selected original module that calls
XSearch must reach the patched one.  asmiigs encodes a reference to another PROC of the same
file as an INTERSEG (cINTERSEG) naming that file's segment, so after the selector dropped
the original XSearch the link stopped: "INTERSEG relocation references unknown segment N"
(7 in Patch2: UserDummyTable, XSearch, ClearRecent; Patch3 the same).  The dropped
segment's exported name at that offset says what the reference meant; the placed
definition of that name is its target.

Checks (binary output):
  - `patch.omf mm.omf(SEARCH)`: links, no "unknown segment"; the original XSearch body
    (A9 11 11) is absent, the patched one (A9 22 22) present;
  - Search's `jsl XSearch` and `dc.l XSearch-1` target the patched body (and -1);
  - order reversed (`mm.omf(SEARCH) patch.omf`): the same;
  - the original a plain, file-private `XSearch PROC` (as MM/mm.asm:2755; ASM-77), its
    harvested copy scoped to mm's object: the patched public XSearch still wins;
  - `mm.omf(SEARCH)` alone (no definition of XSearch is placed): fails, naming XSearch;
  - the replacement an absolute exported equate (Patch2/tl.asm `UserDummyTable equ $FE01EF`):
    the field takes its value, with no relocation.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

MM = ("\t\tMACHINE\tM65816\n\t\tLONGA\tON\n"
      "Search\t\tPROC\tEXPORT\n\t\tjsl\tXSearch\n\t\trtl\n\t\tdc.l\tXSearch-1\n\t\tENDP\n"
      "XSearch\t\tPROC\tEXPORT\n\t\tlda\t#$1111\n\t\trtl\n\t\tENDP\n\t\tEND\n")
MMP = MM.replace("XSearch\t\tPROC\tEXPORT", "XSearch\t\tPROC")
PATCH = ("\t\tMACHINE\tM65816\n\t\tLONGA\tON\n"
         "XSearch\t\tPROC\tEXPORT\n\t\tlda\t#$2222\n\t\trtl\n\t\tENDP\n\t\tEND\n")
TL = ("\t\tMACHINE\tM65816\n\t\tLONGA\tON\n"
      "TLStart\t\tPROC\tEXPORT\n\t\tlda\t#UserDummyTable\n\t\tlda\t#^UserDummyTable\n\t\trtl\n\t\tENDP\n"
      "UserDummyTable\tPROC\tEXPORT\n\t\tdc.w\t$3333\n\t\tENDP\n\t\tEND\n")
TLP = ("\t\texport\tUserDummyTable:equ\nUserDummyTable\tequ\t$FE01EF\n"
       "\t\tMACHINE\tM65816\n\t\tLONGA\tON\nTLPatch\t\tPROC\tEXPORT\n\t\trtl\n\t\tENDP\n\t\tEND\n")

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
    with tempfile.TemporaryDirectory(prefix="lnk-sel-interseg-") as tmp:
        for name, src in (("mm", MM), ("mmp", MMP), ("patch", PATCH), ("tl", TL), ("tlp", TLP)):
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
            return r, (r.stdout + r.stderr).strip(), data

        def verify(tag, objs):
            r, msg, img = linked(*objs)
            check(f"{tag}: links, no 'unknown segment'", r.returncode == 0 and "unknown segment" not in msg, msg[-200:])
            check(f"{tag}: patched XSearch present, original absent",
                  bytes.fromhex("a92222") in img and bytes.fromhex("a91111") not in img, img.hex())
            # Search: jsl XSearch (22 llhhbb) / rtl (6B) / dc.l XSearch-1.  Not the 22 inside A9 22 22.
            s = next((i for i in range(len(img) - 4) if img[i] == 0x22 and img[i + 4] == 0x6B
                      and img[i:i + 3] != bytes.fromhex("222200")), -1)
            x = img.find(bytes.fromhex("a92222"))
            ok = s >= 0 and x >= 0 and len(img) >= s + 9
            check(f"{tag}: jsl XSearch and dc.l XSearch-1 target the patched body",
                  ok and img[s + 1:s + 4] == x.to_bytes(3, "little")
                  and img[s + 5:s + 9] == ((x - 1) & 0xFFFFFFFF).to_bytes(4, "little"),
                  img[s:s + 9].hex() if ok else img.hex())

        verify("patch first", ("patch.omf", "mm.omf(SEARCH)"))
        verify("patch after", ("mm.omf(SEARCH)", "patch.omf"))
        verify("private original", ("patch.omf", "mmp.omf(SEARCH)"))
        r, msg, img = linked("mm.omf(SEARCH)")
        check("no placed XSearch: fails, naming XSearch", r.returncode != 0 and "XSearch" in msg, msg[-200:])
        # Patch2/tl.asm: `export UserDummyTable:equ` / `UserDummyTable equ $FE01EF` replaces
        # tl/tl.asm's dropped `UserDummyTable PROC EXPORT`: the field takes the value.
        r, msg, img = linked("tlp.omf", "tl.omf(TLSTART)")
        check("absolute replacement: links; lda #UserDummyTable / #^ are A9 EF 01 / A9 FE 00",
              r.returncode == 0 and bytes.fromhex("a9ef01a9fe00") in img, msg[-200:] + " " + img.hex())
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
