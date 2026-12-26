#!/usr/bin/env python3
"""A shifted relocatable BKEXPR is checked as ORCA Linker checks it.  Ledger LNK-71.

`lda #^Other` in an ORCA object is a BKEXPR ($ED, ASM-220) of Other>>16.  ORCA
Linker 2.0.3 BExpr compares the record PC's bank with loadOrg + value, the value
shifted relative to the load segment (exp.asm Shift keeps the relocatable flag),
so the reference links at any base.  linkiigs compared the bank byte of the
placed address and refused it whenever the base was outside bank 0.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

SRC = ("main     start\n         lda   #^other\n         lda   #other\n         rts\n         end\n"
       "other    start\n         dc    i2'5'\n         end\n")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    fails = 0
    with tempfile.TemporaryDirectory() as tmp:
        src, obj = os.path.join(tmp, "t.asm"), os.path.join(tmp, "t.omf")
        with open(src, "w", newline="\n") as f:
            f.write(SRC)
        r = subprocess.run([a.asmiigs, "--dialect-orca", src, "-o", obj],
                           capture_output=True, text=True, errors="replace", timeout=60)
        ok = r.returncode == 0 and b"\xed\x02" in open(obj, "rb").read()
        fails += not ok
        print("%s  assemble: `lda #^other` is a BKEXPR%s" % ("PASS" if ok else "FAIL",
              "" if ok else ": rc %d %s" % (r.returncode, (r.stdout + r.stderr).strip())))
        for base in (0x0000, 0x2000, 0x231200, 0xE10000):
            for extra in ([], ["--load-file"]):
                out = os.path.join(tmp, "l.omf")
                if os.path.exists(out):
                    os.remove(out)
                r = subprocess.run([a.linkiigs, obj, "--base", hex(base), "-o", out] + extra,
                                   capture_output=True, text=True, errors="replace", timeout=60)
                ok = r.returncode == 0 and os.path.exists(out)
                fails += not ok
                print("%s  link at base $%06X%s%s" % ("PASS" if ok else "FAIL", base, " --load-file" if extra else "",
                      "" if ok else ": rc %d %s" % (r.returncode, (r.stdout + r.stderr).strip()[:200])))
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())