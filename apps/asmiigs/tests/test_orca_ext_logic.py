#!/usr/bin/env python3
"""ORCA relational and logical operators on imports, and labels that stop at '.'.
Ledger ASM-230.

Asm65816 2.1.0 Forml.asm SANID: a label holds letters, digits, `_` and `~`, never
`.`, so `k.and.1` is k .AND. 1.  FEval SPOST writes an operand it cannot fix as a
postfix stack (Asm.asm TOKLIST/OPCODE: .NOT. $0B, .AND. $08, .OR. $09, .EOR. $0A,
<= $0C, >= $0D, <> $0E, < $0F, > $10, = $11) and the ORCA Linker 2.2.0 evaluates
it (exp.asm EQ..NE, And/Or/Eor/Not: NoRelocate, error 16 only for a relocatable
operand).  asmiigs read `ext.and.$ff` as a label `ext.and`, wrote `ext<5` as ext+1,
`ext=$1234` as ext and `.not.ext` as a constant: silent wrong code.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import tempfile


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
        n = [0]

        def assemble(text, orca=True):
            n[0] += 1
            src, obj = os.path.join(tmp, "t%d.asm" % n[0]), os.path.join(tmp, "t%d.obj" % n[0])
            with open(src, "w", newline="\n") as f:
                f.write(text)
            r = run([a.asmiigs] + (["--dialect-orca"] if orca else []) + [src, "-o", obj])
            d = open(obj, "rb").read() if r.returncode == 0 and os.path.exists(obj) else b""
            return r, d, obj

        def out(r):
            return (r.stdout + r.stderr).strip()[:300]

        def c(v):
            return b"\x81" + v.to_bytes(4, "little")

        ext = b"\x83\x03ext"
        src = ("main     start\n"
               "k        equ   3\n"
               "         dc    i'k.and.1'\n"
               "         dc    i'ext<5'\n"
               "         dc    i'ext=$1234'\n"
               "         dc    i'ext.and.0'\n"
               "         dc    i'.not.ext'\n"
               "         dc    i'2+ext>=3'\n"
               "         lda   #ext<>0\n"
               "         lda   #>ext\n"
               "         rtl\n"
               "         end\n")
        r, d, mobj = assemble(src)
        check(r.returncode == 0, "relational/logical operators on an import assemble", out(r))
        check(d.find(b"k.and") < 0 and d.find(b"ext.and") < 0, "no label holds a '.'", d.hex())
        recs = [
            ("ext<5", b"\xeb\x02" + ext + c(5) + b"\x0f\x00"),
            ("ext=$1234", b"\xeb\x02" + ext + c(0x1234) + b"\x11\x00"),
            ("ext.and.0", b"\xeb\x02" + ext + c(0) + b"\x08\x00"),
            (".not.ext", b"\xeb\x02" + ext + b"\x0b\x00"),
            ("2+ext>=3: + binds tighter", b"\xeb\x02" + c(2) + ext + b"\x01" + c(3) + b"\x0d\x00"),
            ("#ext<>0", b"\xed\x02" + ext + c(0) + b"\x0e\x00"),
        ]
        pos = 0
        for what, rec in recs:
            i = d.find(rec, pos)
            check(i >= 0, "postfix record, " + what, d.hex())
            if i >= 0:
                pos = i + len(rec)

        r, d, gobj = assemble("g        start\next      gequ  $1234\n         rtl\n         end\n")
        binf = os.path.join(tmp, "m.bin")
        r = run([a.linkiigs, mobj, gobj, "--format", "binary", "--base", "0x2000", "-o", binf])
        b = open(binf, "rb").read() if os.path.exists(binf) else b""
        want = bytes.fromhex("0100" "0000" "0100" "0000" "0000" "0100" "A90100" "A91200" "6B")
        check(r.returncode == 0 and b[:len(want)] == want,
              "linked against ext gequ $1234, every value is ORCA's",
              "rc %d %s %s" % (r.returncode, out(r), b.hex()))

        for e in ("lab<5", ".not.lab", "lab.and.1"):
            r, d, _ = assemble("main     start\nlab      dc    i'%s'\n         rtl\n         end\n" % e)
            check(r.returncode != 0 and "ASM-230" in out(r),
                  "a relocatable label under %s is refused" % e, "rc %d %s" % (r.returncode, out(r)))

        for e in ("#k.zz", "#1+k.zz", "#(k.zz)"):
            r, d, _ = assemble("main     start\nk        equ   3\n         lda   %s\n         rtl\n"
                               "         end\n" % e)
            check(r.returncode != 0 and "ASM-230" in out(r),
                  "a '.' that starts no dotted operator is operand syntax: " + e,
                  "rc %d %s" % (r.returncode, out(r)))
        r, d, _ = assemble("main     start\n         lda   #ext<5\n         rtl\n         end\n", orca=False)
        check(r.returncode != 0 and "ASM-230" in out(r),
              "non-ORCA output refuses an import under <", "rc %d %s" % (r.returncode, out(r)))
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    raise SystemExit(main())