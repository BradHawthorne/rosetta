#!/usr/bin/env python3
"""An IMPORTed name is not satisfied by another module's unexported label.  Ledger ASM-130.

A.U.G/Installer/Install.asm: a module declares `Import VolTotalBlocks ; from MainSub.asm` and
uses `lda >VolTotalBlocks` (line 598); a later module, CalcAndCopy, has its own parameter block
with a plain `VolTotalBlocks ds.l 1` (line 2779).  In MPW a module's labels are its own, so the
import is MainSub's exported VolTotalBlocks: Apple's Installer holds `8E 30 02`, a SUPER INTERSEG
to segment 2 (Main) offset $308E.  asmiigs bound the reference to CalcAndCopy's copy in segment
Install (`9C 11 00`), through the segment-scoped key every PROC-local label also takes.
Main.asm's `inControl` is the other order: defined in one module (line 895), imported by two
later ones (1272, 1710).

Checks (two files linked into one `Seg 'Code'` segment; b.aii exports VolX after a marker):
  - the importing module's `lda >VolX` reaches b.aii's VolX, with the definition after it and
    before it;
  - the defining module's own `lda >VolX` reaches its own label;
  - an EXPORTed definition in the same file still satisfies the import (ASM-72's class).
"""
from __future__ import annotations

import argparse
import os
import struct
import subprocess
import sys
import tempfile

B = ("\t\tMACHINE\tM65816\n\t\tSeg\t'Code'\n"
     "Data\t\tPROC\tEXPORT\n\t\tdc.w\t$BEEF\n\t\tEXPORT\tVolX\nVolX\t\tdc.w\t$1234\n\t\tENDP\n\t\tEND\n")
IMP = "First\t\tPROC\tEXPORT\n\t\tImport\tVolX\n\t\tlda\t>VolX\n\t\tlda\t>VolX+2\n\t\trtl\n\t\tENDP\n"
OWN = "Other\t\tPROC\n\t\tlda\t>VolX\n\t\trts\nVolX\t\tdc.w\t$5678\n\t\tENDP\n"
OWN_EXP = "Other\t\tPROC\n\t\tEXPORT\tVolX\n\t\trts\nVolX\t\tdc.w\t$5678\n\t\tENDP\n"
HEAD = "\t\tMACHINE\tM65816\n\t\tSeg\t'Code'\n"

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def linked_code(d: bytes) -> bytes:
    """The code of the segment that holds the $BEEF marker (LCONSTs concatenated)."""
    pos = 0
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        if bc < 0x2C or bc > len(d) - pos:
            break
        code, i, end = b"", pos + struct.unpack_from("<H", d, pos + 0x2A)[0], pos + bc
        while i < end and d[i] != 0:
            op = d[i]
            if op == 0xF2:
                n = struct.unpack_from("<I", d, i + 1)[0]
                code += d[i + 5:i + 5 + n]
                i += 5 + n
            elif 1 <= op <= 0xDF:
                code += d[i + 1:i + 1 + op]
                i += 1 + op
            elif op == 0xE6:
                n = d[i + 1]
                i += 2 + n + (4 if 0x41 <= d[i + 2 + n + 2] <= 0x5A else 5)
            elif op == 0xF5:
                i += 7
            elif op == 0xF6:
                i += 8
            elif op == 0xE2:
                i += 11
            elif op == 0xE3:
                i += 15
            elif op == 0xF7:
                i += 5 + struct.unpack_from("<I", d, i + 1)[0]
            else:
                break
        if b"\xef\xbe" in code:
            return code
        pos += bc
    return b""


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    asm, lnk = os.path.abspath(a.asmiigs), os.path.abspath(a.linkiigs)
    with tempfile.TemporaryDirectory(prefix="asm129-") as tmp:
        def build(a_src, b_src):
            for n, s in (("a", a_src), ("b", b_src)):
                with open(os.path.join(tmp, n + ".aii"), "w", encoding="ascii", newline="\n") as fh:
                    fh.write(s)
                r = subprocess.run([asm, n + ".aii", "-o", n + ".obj"], cwd=tmp, capture_output=True,
                                   text=True, timeout=60)
                if r.returncode:
                    return None, f"{n}.aii: " + (r.stderr + r.stdout).strip()[-200:]
            out = os.path.join(tmp, "app")
            if os.path.exists(out):
                os.remove(out)
            r = subprocess.run([lnk, "a.obj", "b.obj", "-o", "app"], cwd=tmp, capture_output=True,
                               text=True, timeout=60)
            if r.returncode or not os.path.exists(out):
                return None, "link: " + (r.stderr + r.stdout).strip()[-200:]
            return linked_code(open(out, "rb").read()), ""

        def targets(code):
            """Targets of each `AF lo hi bk` load, in order."""
            out, k = [], 0
            while True:
                k = code.find(b"\xaf", k)
                if k < 0 or k + 4 > len(code):
                    return out
                out.append(code[k + 1] | code[k + 2] << 8)
                k += 4

        for order, a_src in (("import first", HEAD + IMP + OWN + "\t\tEND\n"),
                             ("definition first", HEAD + OWN + IMP + "\t\tEND\n")):
            code, err = build(a_src, B)
            if code is None:
                check(f"{order}: builds", False, err)
                continue
            theirs, mine = code.find(b"\x34\x12"), code.find(b"\x78\x56")
            t = targets(code)
            if len(t) < 3:
                check(f"{order}: three loads", False, code.hex())
                continue
            imp_t, imp2_t, own_t = (t[0], t[1], t[2]) if order == "import first" else (t[1], t[2], t[0])
            check(f"{order}: the importing module reaches the exported VolX", imp_t == theirs,
                  f"lda -> {imp_t:#x}, b's VolX {theirs:#x}, a's {mine:#x}")
            check(f"{order}: and VolX+2 keeps its addend (Install.asm:598)", imp2_t == theirs + 2,
                  f"lda -> {imp2_t:#x}, b's VolX+2 {theirs + 2:#x}")
            check(f"{order}: the defining module reaches its own VolX", own_t == mine,
                  f"lda -> {own_t:#x}, a's VolX {mine:#x}")
        b_noexp = B.replace("\t\tEXPORT\tVolX\n", "")
        code, err = build(HEAD + IMP + OWN_EXP + "\t\tEND\n", b_noexp)
        if code is None:
            check("an EXPORTed definition in the same file satisfies the import", False, err)
        else:
            t, mine = targets(code), code.find(b"\x78\x56")
            check("an EXPORTed definition in the same file satisfies the import",
                  bool(t) and t[0] == mine, f"lda -> {t[0] if t else None}, a's VolX {mine:#x}")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
