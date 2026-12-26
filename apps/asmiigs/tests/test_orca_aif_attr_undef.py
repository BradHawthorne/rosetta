#!/usr/bin/env python3
"""ORCA/APW: an AIF on L: of a label not in the segment is 0, with no error.
Ledger SAFE-STRCPY-TLS.

Asm65816 2.1.0 FEval SATRB: a label SLCHK does not find goes to LB4-LB7,
which return the value 0 with TOK_ISP 2/3/4; SUSTN puts $8000 only for
TOK_ISP 1, a label, so the attribute stays 0.  FSntx AIF1 branches when the
value is not 0.

asmiigs's ASM-204 path reports such an L: as an undefined name.  The
thread-local copies that carried the name were miscompiled (GCC 16.1 ucrt64,
-O3 -flto, native TLS: the inlined copy read the .tls template), so the name
arrived empty, the AIF's unresolved check stayed quiet and the condition was
read as false: `AIF L:nowhere=0,.a` fell through where Asm65816 branches.
With the copy fixed, the AIF condition takes ORCA's 0 (ASM-232 does the
same for a label: $8000).
"""
from __future__ import annotations

import argparse
import os
import struct
import subprocess
import tempfile

HEAD = "main     start\n"
TAIL = "         dc    i1'1'\n.a\n         dc    i1'2'\n         end\n"
CASES = [
    ("AIF L:nowhere is 0: no branch", "         aif   l:nowhere,.a\n", b"\x01\x02"),
    ("AIF L:nowhere=0 branches", "         aif   l:nowhere=0,.a\n", b"\x02"),
    ("AIF L:nowhere<>0 does not branch", "         aif   l:nowhere<>0,.a\n", b"\x01\x02"),
]
# A label further down still has its length (ASM-232: decided again on the
# layout walk, as in Asm65816's pass 2).
FORWARD = ("main     start\n         aif   l:later=4,.a\n         dc    i1'1'\n.a\n"
           "         dc    i1'2'\nlater    lda   >$123456\n         end\n",
           b"\x02\xAF\x56\x34\x12")


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, errors="replace", timeout=60)


def const_bytes(path):
    b = open(path, "rb").read()
    disp = struct.unpack_from("<H", b, 42)[0]
    out, p = bytearray(), disp
    while p < len(b):
        op = b[p]
        if op == 0:
            break
        if 1 <= op <= 0xDF:
            out += b[p + 1:p + 1 + op]
            p += 1 + op
        elif op == 0xF2:
            n = struct.unpack_from("<I", b, p + 1)[0]
            out += b[p + 5:p + 5 + n]
            p += 5 + n
        else:
            return None
    return bytes(out)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    fails = 0

    def check(ok, what, detail=""):
        nonlocal fails
        fails += not ok
        print("%s  %s%s" % ("PASS" if ok else "FAIL", what, "" if ok else ": " + detail))

    cases = [(w, HEAD + aif + TAIL, want) for w, aif, want in CASES]
    cases.append(("AIF L: of a label further down", FORWARD[0], FORWARD[1]))
    with tempfile.TemporaryDirectory() as tmp:
        for i, (what, src, want) in enumerate(cases):
            s, o = os.path.join(tmp, "c%d.asm" % i), os.path.join(tmp, "c%d.omf" % i)
            with open(s, "w", newline="\n") as f:
                f.write(src)
            r = run([a.asmiigs, "--dialect-orca", s, "-o", o])
            out = r.stdout + r.stderr
            got = const_bytes(o) if r.returncode == 0 and os.path.exists(o) else None
            check(r.returncode == 0 and got == want, what,
                  "rc=%d bytes=%s want=%s %s" % (r.returncode, got.hex() if got else got,
                                                 want.hex(), out[:300]))
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    raise SystemExit(main())