#!/usr/bin/env python3
"""ORCA expression records carry multiply, divide and bitwise operators on imports.
Ledger ASM-229.

Asm65816 2.1.0 FEval SPOST turns an operand into a postfix token stack with the
TOKLIST/ICP/NSP precedence tables, and FKeep SKEXP/SKEXP2 writes that stack verbatim
into the $EB/$ED expression record ($83 label, $81 constant, operators through the
OPCODE table: * = $03, / = $04, unary minus = $06).  The assembler does not judge
the operands; the ORCA Linker 2.2.0 exp.asm Mul/Div call NoRelocate2 and give error
16 "Invalid operation on relocatable expression" only when an operand is
relocatable.  asmiigs refused `ext*2` at assembly time (ASM-179), which is inference:
`ext` may be a GEQU constant in another file.  A relocatable label of this file still
draws the assembler refusal, and output other than an ORCA/APW object still refuses.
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
        main_src = ("main     start\n"
                    "         lda   #ext*2\n"
                    "         lda   ext/2\n"
                    "         dc    a'ext*3'\n"
                    "         dc    i4'ext/256'\n"
                    "         dc    i'2+ext*3'\n"
                    "         dc    i'(2+ext)*3'\n"
                    "         dc    i'-ext/2'\n"
                    "         rtl\n"
                    "         end\n")
        r, d, mobj = assemble(main_src)
        check(r.returncode == 0, "imports under * and / assemble for an ORCA object", out(r))
        recs = [
            ("lda #ext*2", b"\xed\x02" + ext + c(2) + b"\x03\x00"),
            ("lda ext/2", b"\xed\x02" + ext + c(2) + b"\x04\x00"),
            ("dc a'ext*3'", b"\xeb\x02" + ext + c(3) + b"\x03\x00"),
            ("dc i4'ext/256'", b"\xeb\x04" + ext + c(256) + b"\x04\x00"),
            ("2+ext*3: * binds tighter", b"\xeb\x02" + c(2) + ext + c(3) + b"\x03\x01\x00"),
            ("(2+ext)*3: parentheses", b"\xeb\x02" + c(2) + ext + b"\x01" + c(3) + b"\x03\x00"),
            ("-ext/2: unary minus binds tighter", b"\xeb\x02" + ext + b"\x06" + c(2) + b"\x04\x00"),
        ]
        pos = 0
        for what, rec in recs:
            i = d.find(rec, pos)
            check(i >= 0, "postfix record, " + what, d.hex())
            if i >= 0:
                pos = i + len(rec)

        r, d, gobj = assemble("g        start\next      gequ  $1234\n         rtl\n         end\n")
        check(r.returncode == 0, "GEQU constant assembles", out(r))
        binf = os.path.join(tmp, "m.bin")
        r = run([a.linkiigs, mobj, gobj, "--format", "binary", "--base", "0x2000", "-o", binf])
        b = open(binf, "rb").read() if os.path.exists(binf) else b""
        want = bytes.fromhex("A96824" "AD1A09" "9C36" "12000000" "9E36" "A236" "E6F6" "6B")
        check(r.returncode == 0 and b[:len(want)] == want,
              "linker evaluates the records against the GEQU constant",
              "rc %d %s %s" % (r.returncode, out(r), b.hex()))

        r, d, robj = assemble("ext      start\n         rtl\n         end\n")
        binr = os.path.join(tmp, "r.bin")
        r = run([a.linkiigs, mobj, robj, "--format", "binary", "--base", "0x2000", "-o", binr])
        check(r.returncode != 0 and not os.path.exists(binr),
              "a relocatable import under * is refused by the linker (ORCA error 16)",
              "rc %d %s" % (r.returncode, out(r)))

        r, d, _ = assemble("main     start\nlab      lda   #lab*2\n         rtl\n         end\n")
        check(r.returncode != 0 and "ASM-179" in out(r),
              "a relocatable label of this file is still refused", "rc %d %s" % (r.returncode, out(r)))

        r, d, _ = assemble("main     start\n         lda   #ext*2\n         rtl\n         end\n", orca=False)
        check(r.returncode != 0 and "ASM-229" in out(r),
              "non-ORCA output still refuses an import under *", "rc %d %s" % (r.returncode, out(r)))
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    raise SystemExit(main())