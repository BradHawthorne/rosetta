#!/usr/bin/env python3
"""An asm statement that cannot see the frame does not keep it.  Ledger CG-acc-asmframe.

CG-acc-frameless kept MPW's frame (direct page, six scratch bytes, stack pointer moved) for every
function with an asm statement: its text may address the frame through the direct page or the
stack.  But most asm statements in the corpus are tool calls, which cannot: AppleShare's
cFIInstallTimer is `ldy #^parms / ldx #parms / jsl $E11014`.  At -O2 the stack generator won those
functions (CG-acc-pick).

Now, outside --shape=mpw, an asm statement keeps the frame only when its text could see it.  The
text cannot when it names no local or parameter and every line is a label, a comment, or an
instruction that is
  - without an operand, other than one that reads or sets D or S (TCD TDC PHD PLD TSC TCS TSX
    TXS) or returns (RTS RTL RTI);
  - immediate (`#...`), or PEA;
  - JSL or JML; or JSR or JMP to a name;
  - addressed long, to an address above $FFFF.
Anything else (a direct-page or stack-relative operand, an absolute name that could be a
direct-page equate, a directive) keeps MPW's frame.

Checks (--gen=acc -O2):
  - tc (a tool call), im (immediates and implied) and pe (PEA / PLB / PLB): no PHD / TCD / TCS;
  - dp (`sta $F0`), sr (`lda 3,s`), nm (`lda w1`), ld (`tcd`) and lc (a local named): MPW's
    prologue (PHD ... ADC / TCS);
  - the cFIInstallTimer shape (CG-acc-pick's t1): the accumulator generator's object is no
    larger than the stack generator's;
  - values in the simulator for the default, -O2, --gen=acc, --shape=mpw and --gen=stack.
"""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

failures = 0


def asm(*lines):
    return "    asm {\n" + "".join("        %s\n" % ln for ln in lines) + "    }\n"


FUNCS = ("int w1;\n"
         "struct T { int a, b, c; long d; int e; };\n"
         "int tc(void) {\n    static struct T p = { 1, 2, 0, 0L, 0 };\n    p.e = 8;\n" +
         asm("ldy #^p", "ldx #p", "nop") + "    return p.b;\n}\n"
         "int im(void) {\n" + asm("lda #$0007", "tax", "nop") + "    return w1 + 1;\n}\n"
         "int pe(void) {\n" + asm("phb", "pea 0x0000", "plb", "plb", "plb") + "    return w1 + 2;\n}\n"
         "int dp(void) {\n" + asm("lda #$0003", "sta $F0") + "    return w1;\n}\n"
         "int sr(void) {\n" + asm("lda 3,s") + "    return w1;\n}\n"
         "int nm(void) {\n" + asm("lda w1") + "    return w1;\n}\n"
         "int ld(void) {\n" + asm("tdc", "tcd") + "    return w1;\n}\n"
         "int lc(void) {\n    int t;\n    t = w1;\n" + asm("inc t") + "    return t;\n}\n")
FRAMELESS = ("tc", "im", "pe")
FRAMED = ("dp", "sr", "nm", "ld", "lc")

VAL = (FUNCS + "void main(void) {\n"
       "    unsigned long *o = (unsigned long *)0x14000;\n"
       "    w1 = 40;\n"
       "    o[0] = (unsigned long)tc(); o[1] = (unsigned long)im(); o[2] = (unsigned long)pe();\n"
       "    o[3] = (unsigned long)nm(); o[4] = (unsigned long)ld();\n"
       "    o[5] = (unsigned long)lc(); o[6] = 0x1234;\n}\n")   # dp is not called: it writes $F0 blindly
EXPECT = [2, 41, 42, 40, 40, 41, 0x1234]
ASSERTS = [(0x14000 + 4 * i, 32, v & 0xFFFFFFFF) for i, v in enumerate(EXPECT)]

T1 = ("struct T { int a, b, c; long d; int e; };\nint t1(void) {\n"
      "    static struct T p = { 1, 2, 0, 0L, 0 };\n    p.e = 8;\n" +
      asm("ldy #^p", "ldx #p", "nop") + "    return p.b;\n}\n")


def check(label, ok, detail=""):
    global failures
    failures += not ok
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + ("" if ok else f"   {detail}"))


def func(text, name):
    m = re.search(r"--- Function: %s\b.*?ENDP" % name, text, re.S)
    return m.group(0) if m else ""


def ops(text, name):
    return [ln.split()[0].upper() for ln in func(text, name).splitlines()
            if ln.startswith("        ") and ln.split() and not ln.strip().startswith(";")
            and ln.split()[0] not in ("EXPORT", "ENTRY", "ENDP", "IMPORT")]


def objsize(cc, asmb, td, src, flags):
    c, s, o = (os.path.join(td, x) for x in ("u.c", "u.s", "u.o"))
    open(c, "w", encoding="ascii", newline="\n").write(src)
    if subprocess.run([cc, "-S", "-o", s, c] + flags, capture_output=True).returncode:
        return None
    if subprocess.run([asmb, s, "-o", o], capture_output=True).returncode:
        return None
    return os.path.getsize(o)


def main():
    for flag in ("--cc", "--as", "--ln", "--sim", "--rt"):
        if flag not in sys.argv:
            print("ERROR: required tool/runtime argument missing: " + flag)
            return 2
    cc, asmb = vh._explicit("--cc"), vh._explicit("--as")
    runtime = vh._explicit("--rt")
    vh._runtime_obj = lambda tmp: (runtime, None)

    with tempfile.TemporaryDirectory() as td:
        c, s = os.path.join(td, "f.c"), os.path.join(td, "f.s")
        open(c, "w", encoding="ascii", newline="\n").write(FUNCS)
        r = subprocess.run([cc, "-S", "-O2", "--gen=acc", "-o", s, c], capture_output=True, text=True)
        t = open(s).read() if r.returncode == 0 else ""
        check("--gen=acc -O2 compiles", r.returncode == 0, r.stderr[:500])
        for n in FRAMELESS:
            o = ops(t, n)
            check(f"{n}: no direct page and no frame",
                  bool(o) and not [x for x in o[:4] if x in ("PHD", "TCD", "TCS")], o)
        for n in FRAMED:
            o = ops(t, n)
            check(f"{n}: MPW's frame", o[:7] == ["PHD", "TSC", "SEC", "SBC", "TCD", "ADC", "TCS"], o)
        acc = objsize(cc, asmb, td, T1, ["-O2", "--gen=acc"])
        stack = objsize(cc, asmb, td, T1, ["-O2", "--gen=stack"])
        check(f"t1 -O2: the accumulator generator's is no larger (acc {acc}, stack {stack})",
              None not in (acc, stack) and acc <= stack)

    case = {"name": "acc_asm_frameless_values", "lang": "c", "runtime": True, "load": 0x2000,
            "src": VAL, "asserts": ASSERTS}
    for opt, label in ((None, "default"), ("-O2", "-O2"), ("--gen=acc", "--gen=acc"),
                       ("--shape=mpw", "MPW shape"), ("--gen=stack", "stack generator")):
        ok, log = vh.run_case(dict(case), opt=opt)
        if ok is None:
            print(log)
            return 77
        check(f"values, {label}", bool(ok),
              "\n".join(ln for ln in log.splitlines()
                        if re.search(r"MISMATCH|REFUSED|violation|FAULT", ln))[:1500])
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
