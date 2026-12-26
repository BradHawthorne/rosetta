#!/usr/bin/env python3
"""The accumulator code generator: dereference and structure fields.  Ledger CG-acc-6.

Apple's FOLDERPRIV (MPW IIGS C; code resource $8018 id 1) reaches memory through a pointer
that is in the direct page, with the 65816's indirect long modes:

    $0855  ptr = *hndl                 LDY #$0002 / LDA [$EC],Y / TAX / LDA [$EC] / STX $F2 / STA $F0
    $0F08  a word through a pointer    LDA [$F2]
    $08CD  a word field at offset 2    LDY #$0002 / LDA [$F2],Y
    $004E  *data = 1                   LDA #$0001 / STA [$FB]
    $08C0  through a global pointer    LDA >g+2 / TAX / LDA >g / STA $F2 / STX $F4, then [$F2]
                                       (the pointer is copied to two scratch words; g is a
                                       field of privParms, an aggregate, so long: a scalar
                                       global pointer is absolute, ledger CG-mpw-data)
    $0430  a field of a global         LDA >field ... STA >field

Not yet measured, chosen here: a long stored through a pointer is STA [dp] / TXA / LDY #2 /
STA [dp],Y.

Checks:
  - each idiom above as an instruction sequence, and `ptr = *hndl` as bytes;
  - values, run in the simulator with --shape=mpw and without: word and long fields read and
    written through parameter, local and global pointers; fields of a global and of a local
    structure; an array element at a constant index; a pointer read through a pointer; a
    guard local in the caller.
"""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

failures = 0

IDIOMS = """struct P { int a; int d2; long b; char *c; };
struct P *gp;
struct P gs;
char *first(char **h) { char *p; p = *h; return p; }
int rd(int *w) { return *w; }
void wr(int *w) { *w = 5; }
int fld(struct P *p) { return p->d2; }
int gfld(void) { return gp->d2; }
int sfld(void) { return gs.a; }
void sset(void) { gs.d2 = 9; }
void lset(struct P *p, long v) { p->b = v; }
long lget(struct P *p) { return p->b; }
"""

VAL = """unsigned long *const o = (unsigned long *)0x14000;
struct P { int a; int d2; long b; char *c; int arr[4]; };
struct P one, two;
struct P *gp;
char text[4];
int rd(int *w) { return *w; }
void wr(int *w, int v) { *w = v; }
int sum(struct P *p) { return p->a + p->d2; }
void fill(struct P *p, int a, long b) { p->a = a; p->d2 = a + 1; p->b = b; p->c = text; }
long lget(struct P *p) { return p->b; }
char *cget(struct P *p) { char *q; q = p->c; return q; }
int viag(void) { return gp->d2 - gp->a; }
void setg(int v) { gp->a = v; gp->b = 0x55667788L; }
int direct(void) { return one.a + two.d2; }
void dset(long v) { two.b = v; two.a = 77; }
int elem(struct P *p) { return p->arr[2]; }
void eset(struct P *p, int v) { p->arr[3] = v; }
long hop(struct P **pp) { struct P *p; p = *pp; return p->b; }
int local(int v) { struct P s; s.a = v; s.d2 = v + v; return s.d2 - s.a; }
void main(void) {
    unsigned guard = 0x1234;
    int w;
    struct P *pp;
    w = 41;
    o[0] = (unsigned)rd(&w);
    wr(&w, 99);
    o[1] = (unsigned)w;
    fill(&one, 10, 0x12345678L);
    o[2] = (unsigned)sum(&one);
    o[3] = (unsigned long)lget(&one);
    o[4] = (unsigned long)(cget(&one) - text);
    gp = &one;
    o[5] = (unsigned)viag();
    setg(500);
    o[6] = (unsigned)one.a;
    o[7] = (unsigned long)one.b;
    fill(&two, 30, 5L);
    o[8] = (unsigned)direct();
    dset(0x0A0B0C0DL);
    o[9] = (unsigned long)two.b;
    o[10] = (unsigned)two.a;
    one.arr[2] = 1234;
    o[11] = (unsigned)elem(&one);
    eset(&one, 4321);
    o[12] = (unsigned)one.arr[3];
    pp = &two;
    o[13] = (unsigned long)hop(&pp);
    o[14] = (unsigned)local(21);
    o[15] = guard;
}
"""
ASSERTS = [(0x14000 + 4 * i, 32, v) for i, v in enumerate(
    [41, 99, 21, 0x12345678, 0, 1, 500, 0x55667788, 531, 0x0A0B0C0D, 77, 1234, 4321,
     0x0A0B0C0D, 21, 0x1234])]


def check(label, ok, detail=""):
    global failures
    failures += not ok
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + ("" if ok else f"   {detail}"))


def body(text, name):
    """The instructions of one function: mnemonic and operand, labels dropped."""
    part = text.split(f"--- Function: {name} (accumulator generator)")
    if len(part) < 2:
        return None
    out = []
    for ln in part[1].split("ENDP")[0].splitlines()[1:]:
        ln = ln.split(";")[0]
        if not ln.strip() or "PROC" in ln:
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

        names = ["first", "rd", "wr", "fld", "gfld", "sfld", "sset", "lset", "lget"]
        ins = {n: body(text, n) for n in names}
        check("all nine functions are generated by the accumulator generator",
              all(ins[n] is not None for n in names),
              [n for n in names if ins[n] is None])
        if any(ins[n] is None for n in names):
            print("\n".join(ln for ln in text.splitlines() if "generator" in ln))
            print(f"\n{failures} failure(s)")
            return 1

        check("p = *h: LDY #$0002 / LDA [$FD],Y / TAX / LDA [$FD] / STX $F0 / STA $EE",
              has_seq(ins["first"], ["LDY #$0002", "LDA [$FD],Y", "TAX", "LDA [$FD]",
                                     "STX $F0", "STA $EE"]), ins["first"])
        check("  bytes A0 02 00 B7 FD AA A7 FD 86 F0 85 EE (Apple's $0855 at its offsets)",
              bytes.fromhex("A00200B7FDAAA7FD86F085EE") in data)
        check("*w: LDA [$FD]", has_seq(ins["rd"], ["TCS", "LDA [$FD]", "TAY"]), ins["rd"])
        check("*w = 5: LDA #$0005 / STA [$FD]",
              has_seq(ins["wr"], ["LDA #$0005", "STA [$FD]"]), ins["wr"])
        check("p->d2: LDY #$0002 / LDA [$FD],Y",
              has_seq(ins["fld"], ["TCS", "LDY #$0002", "LDA [$FD],Y", "TAY"]), ins["fld"])
        check("gp->d2: LDA gp+2 / TAX / LDA gp / STA $F6 / STX $F8 / LDY #$0002 / LDA [$F6],Y",
              has_seq(ins["gfld"], ["LDA gp+2", "TAX", "LDA gp", "STA $F6", "STX $F8",
                                    "LDY #$0002", "LDA [$F6],Y"]), ins["gfld"])
        check("gs.a: LDA >gs", has_seq(ins["sfld"], ["TCS", "LDA >gs", "TAY"]), ins["sfld"])
        check("gs.d2 = 9: LDA #$0009 / STA >gs+2",
              has_seq(ins["sset"], ["LDA #$0009", "STA >gs+2"]), ins["sset"])
        check("p->b = v: LDX $FF / LDA $FD / LDY #$0004 / STA [$F9],Y / TXA / LDY #$0006 / STA [$F9],Y",
              has_seq(ins["lset"], ["LDX $FF", "LDA $FD", "LDY #$0004", "STA [$F9],Y", "TXA",
                                    "LDY #$0006", "STA [$F9],Y"]), ins["lset"])
        check("return p->b: LDY #$0006 / LDA [$FD],Y / TAX / LDY #$0004 / LDA [$FD],Y",
              has_seq(ins["lget"], ["LDY #$0006", "LDA [$FD],Y", "TAX", "LDY #$0004",
                                    "LDA [$FD],Y", "TAY"]), ins["lget"])

    case = {"name": "acc_deref_values", "lang": "c", "runtime": True, "load": 0x2000,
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
        check("every function but main is generated by the accumulator generator",
              took == ["rd", "wr", "sum", "fill", "lget", "cget", "viag", "setg", "direct",
                       "dset", "elem", "eset", "hop", "local"], took)
        tail = text.split("--- Function: main ---")[1][:200] if "--- Function: main ---" in text else ""
        check("main (the address of a local) is left to the stack generator, which says why",
              "; accumulator generator: " in tail, tail)
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
