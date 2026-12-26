#!/usr/bin/env python3
"""A BRL to a segment name of the same ORCA file is a RELEXPR.  Ledger ASM-223.

In an ORCA/APW object a segment name is resolved by the linker without a GLOBAL
(ORCA Linker 2.0.3 pass1 DefineSegment; ASM-221), a PRIVATE segment's name too
(ORCA/M 2.0 p. 332: global within the assembly).  asmiigs refused `brl priv`
("needs a target the linker can name") because priv was not EXPORTed; SysLib
does this.  The branch is now a RELEXPR ($EE) naming the segment, and links to
the right displacement.  A non-ORCA object keeps the EXPORT/ENTRY/IMPORT rule.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

ORCA = ("main     start\n         brl   priv\n         rtl\n         end\n"
        "priv     private\n         rtl\n         rtl\n         end\n"
        "pub      start\n         brl   priv+1\n         end\n")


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
        src, obj = os.path.join(tmp, "o.asm"), os.path.join(tmp, "o.omf")
        with open(src, "w", newline="\n") as f:
            f.write(ORCA)
        r = run([a.asmiigs, "--dialect-orca", src, "-o", obj])
        check(r.returncode == 0, "ORCA: brl to a PRIVATE segment's name assembles", (r.stdout + r.stderr).strip()[:300])
        d = open(obj, "rb").read() if r.returncode == 0 else b""
        check(d.count(b"\xee\x02") >= 2 and b"\x83\x04priv" in d,
              "ORCA: both branches are RELEXPR records naming priv")
        out = os.path.join(tmp, "o.s16")
        r = run([a.linkiigs, obj, "-o", out])
        ok = r.returncode == 0 and os.path.exists(out)
        img = open(out, "rb").read() if ok else b""
        # main: brl priv (82 01 00) rtl; priv: rtl rtl; pub: brl priv+1 -> priv+1 = 5, field end 9 -> -4
        check(ok and b"\x82\x01\x00\x6b\x6b\x6b\x82\xfc\xff" in img,
              "linked: brl priv = +1, brl priv+1 = -4", (r.stdout + r.stderr).strip()[:300])

        # Without --dialect-orca the object is not ORCA-shaped: the PRIVATE segment's
        # name has no GLOBAL, so the old rule (EXPORT/ENTRY/IMPORT) still applies.
        r = run([a.asmiigs, src, "-o", os.path.join(tmp, "n.omf")])
        check(r.returncode != 0 and "linker can name" in (r.stdout + r.stderr),
              "non-ORCA object: the same brl is still refused (unchanged)", (r.stdout + r.stderr).strip()[:200])
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
