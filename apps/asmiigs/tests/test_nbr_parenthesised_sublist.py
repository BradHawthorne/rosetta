#!/usr/bin/env python3
"""&NBR of a parenthesised sublist counts the items inside the parentheses (BasicLib `subroutine (4:from,2:len,4:to),0`).

First-principles unit A6 (gsos61 blocker register).

The ORCA `subroutine` macro walks its first parameter with `&i seta &NBR(&parms)` and `&p setc &parms[&i]`, defining one
frame-offset equate per `size:name` item.  Called as `subroutine (4:from,2:len,4:to),0` the parameter is the sublist
`(4:from,2:len,4:to)`; `&parms[i]` already indexes inside the parentheses, but &NBR counted the whole sublist as ONE item,
so only the first name (`from`) was ever defined and every later one (`len`, `to`, `str2`, `len1`, `len2` in
Apple.Bowl/Compiler/BasicLib.aii) stayed an unresolved external.  A list that is one parenthesised group counts what is in it;
`((a,b),c)` still has two items; `()` has none.

usage: ASMIIGS_BIN=... test_nbr_parenthesised_sublist.py
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
from corpus_roundtrip import segment_code  # noqa: E402

ASM = os.environ.get("ASMIIGS_BIN")

SRC = """\
\tmachine m65816
\tlongi on
\tlonga on
\tmacro
\tprobe &parms
\tlcla &i
&i\tseta &nbr(&parms)
\tdc.w &i
\tmend
\tmacro
\tfixed
\tdc.w &nbr((a,b,c,d))
\tmend
\tmacro
\tnames &parms
\tlcla &i
\tlclc &p
&i\tseta &nbr(&parms)
.b
&p\tsetc &parms[&i]
&p\tsetc &substr(&p,3,&len(&p)-2)
&p\tequ &i
&i\tseta &i-1
\tif &i goto .b
\tmend
p\tproc
\tprobe (4:from,2:len,4:to)
\tprobe (a)
\tprobe ((a,b),c)
\tprobe ()
\tprobe ((x))
\tfixed
\tnames (4:from,2:len,4:to)
\tdc.w from,len,to
\tendp
\tend
"""
# 3, 1, 2, 0, 1 (a one-item list whose item is parenthesised), 4, then from=1, len=2, to=3
WANT = b"".join(v.to_bytes(2, "little") for v in (3, 1, 2, 0, 1, 4, 1, 2, 3))


def main():
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    with tempfile.TemporaryDirectory(prefix="nbr_") as td:
        p = os.path.join(td, "n.aii")
        with open(p, "w", newline="\n", encoding="ascii") as f:
            f.write(SRC)
        out = os.path.join(td, "n.omf")
        r = subprocess.run([ASM, p, "-o", out], capture_output=True, text=True, timeout=120)
        code = {n: bytes(d) for n, d in segment_code(out)} if r.returncode == 0 and os.path.exists(out) else None
        ok = code is not None and code.get("p") == WANT and "Unresolved" not in (r.stdout + r.stderr)
        print("%s &NBR counts the items inside a parenthesised sublist%s" % (
            "PASS" if ok else "FAIL", "" if ok else "\n  rc=%d code=%r\n  want=%r\n%s" % (
                r.returncode, code, WANT, (r.stdout + r.stderr)[:600])))
        return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
