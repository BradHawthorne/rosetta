#!/usr/bin/env python3
"""ORCA $84 Length / $85 Type attribute operators resolved at link time.  Ledger LNK-73.

Asm65816 2.1.0 FEval SATRB LB4 writes `L:name` / `T:name` of a label the
segment does not define as `$84`/`$85` + name (ASM-231).  ORCA Linker 2.2.0
exp.asm AttrLength/AttrType call GetSymbolValue as a strong reference and push
symbolLength/symbolType as a constant (relocation flag 0); an undefined name is
error 6.  The attributes are what Define stored from the defining record
(pass1.asm: GLOBAL/GEQU/LOCAL/EQU length and type fields; DefineSegment: a
segment name has length 0 and type 'N').  linkiigs refused every $84/$85 as an
invalid expression.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

A = ("main     start\n"
     "         using dat\n"
     "         dc    i2'L:cnt'\n"     # LOCAL in a data area, length 2
     "         dc    i1'T:cnt'\n"     # type 'I'
     "         dc    i2'L:str'\n"     # c'hello': length 5
     "         dc    i1'T:str'\n"     # type 'C'
     "         dc    i2'L:tbl'\n"     # ENTRY: length 0
     "         dc    i1'T:tbl'\n"     # type 'N'
     "         dc    i2'L:seg2'\n"    # segment name: DefineSegment 0
     "         dc    i1'T:seg2'\n"    # 'N'
     "         dc    i2'L:str+1'\n"   # an expression around the attribute
     "         rtl\n"
     "         end\n")
B = ("seg2     start\n"
     "         rtl\n"
     "tbl      entry\n"
     "         dc    i4'1,2,3'\n"
     "         end\n"
     "dat      data\n"
     "cnt      dc    i2'7'\n"
     "str      dc    c'hello'\n"
     "         end\n")
WANT = bytes([0x02, 0x00, 0x49, 0x05, 0x00, 0x43, 0x00, 0x00, 0x4E,
              0x00, 0x00, 0x4E, 0x06, 0x00, 0x6B])
UNDEF = "main     start\n         dc    i2'L:nope'\n         rtl\n         end\n"
NO_USING = "main     start\n         dc    i2'L:cnt'\n         rtl\n         end\n"


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, errors="replace", timeout=60)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    fails = 0

    def check(ok, what, detail=""):
        nonlocal fails
        fails += not ok
        print("%s  %s%s" % ("PASS" if ok else "FAIL", what, "" if ok else ": " + detail))

    with tempfile.TemporaryDirectory() as tmp:
        def asm(stem, src):
            s, o = os.path.join(tmp, stem + ".asm"), os.path.join(tmp, stem + ".omf")
            with open(s, "w", newline="\n") as f:
                f.write(src)
            r = run([a.asmiigs, "--dialect-orca", s, "-o", o])
            check(r.returncode == 0, "assemble " + stem, (r.stdout + r.stderr).strip()[:300])
            return o

        def link(objs, out):
            r = run([a.linkiigs] + objs + ["--format", "binary", "--base", "0x2000", "-o", out])
            return r.returncode == 0 and os.path.exists(out), (r.stdout + r.stderr).strip()

        oa, ob = asm("a", A), asm("b", B)
        out = os.path.join(tmp, "ab.bin")
        ok, msg = link([oa, ob], out)
        check(ok, "link resolves $84/$85", msg[:300])
        if ok:
            got = open(out, "rb").read()[:len(WANT)]
            names = ["L:cnt", "T:cnt", "L:str", "T:str", "L:tbl", "T:tbl", "L:seg2", "T:seg2", "L:str+1"]
            offs = [0, 2, 3, 5, 6, 8, 9, 11, 12]
            for n, off in zip(names, offs):
                w = 1 if n.startswith("T:") else 2
                check(got[off:off + w] == WANT[off:off + w], n, got.hex())

        ou = asm("u", UNDEF)
        ok, msg = link([ou], os.path.join(tmp, "u.bin"))
        check(not ok and "Undefined symbol 'nope'" in msg, "L: of an undefined name fails (error 6)", msg[:300])

        on = asm("n", NO_USING)
        ok, msg = link([on, ob], os.path.join(tmp, "n.bin"))
        check(not ok and "cnt" in msg, "L: of a data-area local without USING fails", msg[:300])
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())