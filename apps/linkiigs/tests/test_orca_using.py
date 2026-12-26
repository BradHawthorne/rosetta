#!/usr/bin/env python3
"""ORCA data areas: LOCAL/EQU names reached through USING.  Ledger LNK-72.

ORCA Linker 2.2.0 defines a LOCAL ($EF) or EQU ($F0) name only inside a data
area (symbol.asm Define: no definition when dataNumber is 0; seg.asm numbers
only segments of type 1).  A segment reaches it only after a USING ($E4) names
the area (pass2.asm Using sets dataAreas[n]; cleared per segment); otherwise
GetSymbolValue reports "Unresolved reference".  A USING that names no data
area is error 8 "Data area not found" (level 2).  GetSymbolValue takes the
referencing file's own symbol first.  linkiigs ignored LOCAL and EQU records
and USING, so `using dat` / `lda val` did not link.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

BASE = 0x2000
DAT = ("dat      data\n"
       "val      dc    i'5'\n"
       "val2     dc    i'6'\n"
       "k        equ   7\n"
       "         end\n")
CASES = {
    # name: (files, expect_link_ok)
    "using": ({"a": "main     start\n         using dat\n         lda   val2\n         lda   #k\n"
                     "         rtl\n         end\n" + DAT}, True),
    "no_using": ({"a": "main     start\n         lda   val\n         rtl\n         end\n" + DAT}, False),
    "before_using": ({"a": "main     start\n         lda   val\n         using dat\n         rtl\n"
                            "         end\n" + DAT}, False),
    "using_code": ({"a": "main     start\n         using other\n         lda   val\n         rtl\n"
                          "         end\nother    start\n         rtl\n         end\n" + DAT}, False),
    "other_file": ({"a": "main     start\n         using dat\n         lda   val2\n         rtl\n         end\n",
                    "b": DAT}, True),
    "own_first": ({"a": "main     start\n         using dat\n         lda   val\n         rtl\n         end\n" + DAT,
                   "b": "other    start\n         rtl\nval      entry\n         dc    i'9'\n         end\n",
                   "c": "third    start\n         using dat\n         lda   val\n         rtl\n         end\n"}, True),
}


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
        for case, (files, want_ok) in CASES.items():
            objs = []
            for stem, src in files.items():
                s, o = os.path.join(tmp, case + stem + ".asm"), os.path.join(tmp, case + stem + ".omf")
                with open(s, "w", newline="\n") as f:
                    f.write(src)
                r = run([a.asmiigs, "--dialect-orca", s, "-o", o])
                if r.returncode != 0:
                    check(False, "%s: assemble %s" % (case, stem), (r.stdout + r.stderr).strip()[:300])
                objs.append(o)
            out = os.path.join(tmp, case + ".bin")
            r = run([a.linkiigs] + objs + ["--format", "binary", "--base", hex(BASE), "-o", out])
            msg = (r.stdout + r.stderr).strip()
            got_ok = r.returncode == 0 and os.path.exists(out)
            check(got_ok == want_ok, "%s: link %s" % (case, "succeeds" if want_ok else "fails"),
                  "rc %d %s" % (r.returncode, msg[:300]))
            if not got_ok:
                if case in ("no_using", "before_using"):
                    check("is a local of data area 'dat'" in msg, "%s: names the missing USING" % case, msg[:300])
                if case == "using_code":
                    check("USING 'other' in segment 'main' names no data area" in msg,
                          "using_code: Data area not found warning", msg[:300])
                continue
            b = open(out, "rb").read()

            def word_at(addr_field):
                return b[addr_field] | (b[addr_field + 1] << 8)

            def target(op_off):          # lda abs: AD lo hi -> value stored there
                ad = word_at(op_off + 1) - BASE
                return b[ad] if 0 <= ad < len(b) else None
            if case == "using":
                check(b[0] == 0xAD and target(0) == 6, "using: lda val2 reaches dat+2 (6)", b[:16].hex())
                check(b[3] == 0xA9 and b[4] == 7, "using: lda #k takes the EQU (7)", b[:16].hex())
            if case == "other_file":
                check(b[0] == 0xAD and target(0) == 6, "other_file: USING reaches another file's area", b[:16].hex())
            if case == "own_first":
                check(target(0) == 5, "own_first: a.omf's own data-area local over b.omf's global", b[:24].hex())
                # third (c.omf) has a USING, but its own file defines no `val`:
                # b.omf's global wins over a.omf's local (inference_only order).
                off = b.find(b"\xad", 4)
                check(off > 0 and target(off) == 9, "own_first: another file sees the global", b[:24].hex())
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())