#!/usr/bin/env python3
"""The accumulator code generator: bytes.  Ledger CG-acc-10.

Apple's FOLDERPRIV (MPW IIGS C; code resource $8018 id 1) handles a char in the 16-bit
accumulator and narrows only the store:

    $0448  a byte loaded               LDA >field / AND #$00FF          (then AND #$00FE: `& 0xFE`)
    $0312  field = 7                   LDA #$0007 / SEP #$20 / STA >field / REP #$20
    $02FF  a = b = 0  (two bytes)      LDA #$0000 / SEP #$20 / STA >b / REP #$20
                                                    SEP #$20 / STA >a / REP #$20
                                       the value stored is still in A; it is not loaded again

Not yet measured, chosen here: a signed char is widened with CMP #$0080 / BCC +3 / ORA #$FF00.

Checks:
  - each idiom above as an instruction sequence; a byte through a pointer is LDA [dp] / AND
    #$00FF and SEP #$20 / STA [dp] / REP #$20;
  - a line-number marker in the p-code is ignored (it produced no code in either generator);
  - values, run in the simulator with --shape=mpw and without: signed and unsigned bytes read
    and written as parameters, locals, globals, structure fields and through pointers; sign and
    zero extension to int and to long; narrowing from int and long; a string walked to its end;
    a chained assignment; a guard local in the caller.
"""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

failures = 0

IDIOMS = """struct A { unsigned char seeFolders, seeFiles, makeChanges; };
struct A acc;
void set7(void) { acc.makeChanges = 7; }
void clr2(void) { acc.seeFolders = acc.seeFiles = 0; }
int bit(void) { int r; r = 2; if (acc.seeFiles & 0xFE) r = 1; return r; }
int get(char *p) { return *p; }
int uget(unsigned char *p) { return *p; }
void put(char *p, int v) { *p = v; }
"""

VAL = """unsigned long *const o = (unsigned long *)0x14000;
struct A { unsigned char a, b, c; char d; };
struct A rec;
char gs;
unsigned char gu;
char buf[8];
int sx(char c) { return c; }
int zx(unsigned char c) { return c; }
long lsx(char c) { return c; }
long lzx(unsigned char c) { return c; }
int slen(char *s) { int n; n = 0; while (*s) { s = s + 1; n = n + 1; } return n; }
int at(char *p, int i) { return p[i]; }
void cp(char *d, char *s) { *d = *s; }
void setg(int v) { gs = (char)v; gu = (unsigned char)v; }
int getg(void) { return gs + gu; }
int narrow(int v) { return (char)v; }
int lnarrow(long v) { return (unsigned char)v; }
void fill(struct A *p, int v) { p->a = v; p->b = v + 1; p->c = p->d = v + 2; }
int sum(struct A *p) { return p->a + p->b + p->c + p->d; }
void chain(void) { rec.a = rec.b = rec.c = 9; }
int local(int v) { char l; unsigned char u; l = (char)v; u = (unsigned char)v; return l + u; }
void main(void) {
    unsigned guard = 0x1234;
    buf[0] = 'h'; buf[1] = 'e'; buf[2] = 'y'; buf[3] = 0; buf[5] = (char)0x90;
    o[0] = (unsigned)sx(-128);
    o[1] = (unsigned)zx(200);
    o[2] = (unsigned long)lsx(-2);
    o[3] = (unsigned long)lzx(250);
    o[4] = (unsigned)slen(buf);
    o[5] = (unsigned)at(buf, 5);
    cp(buf + 6, buf + 1);
    o[6] = (unsigned)buf[6];
    setg(0x1F0);
    o[7] = (unsigned)getg();
    o[8] = (unsigned)narrow(0x17F);
    o[9] = (unsigned)narrow(0x180);
    o[10] = (unsigned)lnarrow(0x12345680L);
    fill(&rec, 0xFE);
    o[11] = (unsigned)sum(&rec);
    chain();
    o[12] = (unsigned)(rec.a + rec.b + rec.c);
    o[13] = (unsigned)local(0x2F0);
    o[14] = guard;
}
"""
# sx(-128) = 0xFF80.  lsx(-2) = 0xFFFFFFFE.  at(buf,5) = (char)0x90 = -112 = 0xFF90.
# getg: gs = (char)0xF0 = -16, gu = 240 -> 224.  narrow(0x180) = -128 = 0xFF80.
# fill(0xFE): a = 0xFE (254), b = 0xFF (255), c = d = 0x00 -> sum = 509.
# local(0x2F0): l = -16, u = 240 -> 224.
ASSERTS = [(0x14000 + 4 * i, 32, v) for i, v in enumerate(
    [0xFF80, 200, 0xFFFFFFFE, 250, 3, 0xFF90, ord("e"), 224, 0x7F, 0xFF80, 0x80, 509, 27, 224,
     0x1234])]


def check(label, ok, detail=""):
    global failures
    failures += not ok
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + ("" if ok else f"   {detail}"))


def body(text, name, tag=" (accumulator generator)"):
    """The instructions of one function: mnemonic and operand, labels dropped."""
    part = text.split(f"--- Function: {name}{tag}")
    if len(part) < 2:
        return None
    out = []
    for ln in part[1].split("ENDP")[0].splitlines()[1:]:
        ln = ln.split(";")[0]
        if not ln.strip() or "PROC" in ln or ln.split()[0] == "EXPORT":
            continue
        if not ln[0].isspace():                 # a label, perhaps with an instruction
            ln = ln.split(None, 1)[1] if len(ln.split(None, 1)) > 1 else ""
        if ln.strip():
            out.append(" ".join(ln.split()))
    return out


def has_seq(ins, seq):
    """`seq` occurs in order and adjacent; an item ending in '*' matches by prefix."""
    def m(a, b):
        return a.startswith(b[:-1]) if b.endswith("*") else a == b
    return any(all(m(ins[i + k], s) for k, s in enumerate(seq))
               for i in range(len(ins) - len(seq) + 1))


def main():
    for flag in ("--cc", "--as", "--ln", "--sim", "--rt"):
        if flag not in sys.argv:
            print("ERROR: required tool/runtime argument missing: " + flag)
            return 2
    cc, asm = vh._explicit("--cc"), vh._explicit("--as")
    runtime = vh._explicit("--rt")
    vh._runtime_obj = lambda tmp: (runtime, None)

    with tempfile.TemporaryDirectory() as td:
        c, s, obj = (os.path.join(td, "idioms" + x) for x in (".c", ".s", ".obj"))
        open(c, "w", encoding="ascii", newline="\n").write(IDIOMS)
        r = subprocess.run([cc, "-S", "--std=c89", "--shape=mpw", "-o", s, c],
                           capture_output=True, text=True)
        check("the idiom source compiles with --shape=mpw", r.returncode == 0,
              (r.stdout + r.stderr)[-300:])
        if r.returncode:
            print(f"\n{failures} failure(s)")
            return 1
        text = open(s).read()
        ra = subprocess.run([asm, s, "-o", obj], capture_output=True, text=True)
        check("and assembles", ra.returncode == 0 and os.path.exists(obj),
              (ra.stdout + ra.stderr)[-300:])
        data = open(obj, "rb").read() if os.path.exists(obj) else b""

        names = ["set7", "clr2", "bit", "get", "uget", "put"]
        ins = {n: body(text, n) for n in names}
        check("all six functions are generated by the accumulator generator",
              all(ins[n] is not None for n in names),
              "\n".join(ln for ln in text.splitlines() if "generator" in ln))
        if any(ins[n] is None for n in names):
            print(f"\n{failures} failure(s)")
            return 1

        check("field = 7: LDA #$0007 / SEP #$20 / STA >acc+2 / REP #$20",
              has_seq(ins["set7"], ["LDA #$0007", "SEP #$20", "STA >acc+2", "REP #$20"]),
              ins["set7"])
        check("  bytes A9 07 00 E2 20 8F (Apple's $0312)",
              bytes.fromhex("A90700E2208F") in data)
        check("a = b = 0: LDA #$0000 / SEP / STA >acc+1 / REP / SEP / STA >acc / REP, no reload",
              has_seq(ins["clr2"], ["LDA #$0000", "SEP #$20", "STA >acc+1", "REP #$20",
                                    "SEP #$20", "STA >acc", "REP #$20"]), ins["clr2"])
        # Ledger CG-acc-andtest: a tested `&` ends with TAY, as Apple's ten (FOLDERPRIV
        # $00C3 ...); Apple's $0448 is a store (`&= 0xfe`), not a test.
        check("field & 0xFE: LDA >acc+1 / AND #$00FF / AND #$00FE / TAY / BEQ",
              has_seq(ins["bit"], ["LDA >acc+1", "AND #$00FF", "AND #$00FE", "TAY", "BEQ*"]),
              ins["bit"])
        check("a signed char through a pointer: LDA [$FD] / AND #$00FF / CMP #$0080 / BCC / ORA #$FF00",
              has_seq(ins["get"], ["LDA [$FD]", "AND #$00FF", "CMP #$0080", "BCC*", "ORA #$FF00"]),
              ins["get"])
        check("an unsigned char through a pointer: LDA [$FD] / AND #$00FF, then the exit",
              has_seq(ins["uget"], ["LDA [$FD]", "AND #$00FF", "TAY"]), ins["uget"])
        check("*p = v: LDA $FF / SEP #$20 / STA [$FB] / REP #$20",
              has_seq(ins["put"], ["LDA $FF", "SEP #$20", "STA [$FB]", "REP #$20"]), ins["put"])

    case = {"name": "acc_byte_values", "lang": "c", "runtime": True, "load": 0x2000,
            "src": VAL, "asserts": ASSERTS}
    for opt, label in (("--shape=mpw", "accumulator generator"), (None, "stack generator")):
        ok, log = vh.run_case(dict(case), opt=opt)
        if ok is None:
            print(log)
            return 77
        check(f"values, {label}", bool(ok), log)

    with tempfile.TemporaryDirectory() as td:
        c, s = os.path.join(td, "val.c"), os.path.join(td, "val.s")
        open(c, "w", encoding="ascii", newline="\n").write(VAL)
        subprocess.run([cc, "-S", "--std=c89", "--shape=mpw", "-o", s, c], capture_output=True)
        text = open(s).read() if os.path.exists(s) else ""
        took = [ln.split()[3] for ln in text.splitlines()
                if "--- Function:" in ln and "(accumulator generator)" in ln]
        want = ["sx", "zx", "lsx", "lzx", "slen", "at", "cp", "setg", "getg", "narrow",
                "lnarrow", "fill", "sum", "chain", "local"]
        check("every function but main is generated by the accumulator generator",
              [t for t in took if t != "main"] == want,
              "\n".join(ln for ln in text.splitlines() if "generator" in ln))
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
