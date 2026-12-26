#!/usr/bin/env python3
"""inline(code, address) calls under the MPW shape.  Ledger CG-acc-15.

MPW IIGS C's headers declare toolbox and GS/OS entries as
`extern pascal T name(...) inline(code, address);`.  The call is the Pascal frame (result space,
arguments left to right, the callee removes them) and LDX #code / JSL address.  Apple's compiled
code stores the error after every such call (FOLDERPRIV $0D2D, $0F6C):

    BCS +3 / LDA #$0000 / STA >_toolErr

Apple's LogonCDEV reaches GS/OS this way (`SysCall() inline(0x0000, stackEntry)`, 16 calls):
PEA ^block / PEA block / PEA $20xx / LDX #$0000 / JSL $E100B0, then the store.

Under --shape=mpw both generators store _toolErr after an inline call, and the accumulator
generator covers the call: result space PHA (or PHX / PHA), the result pulled PLA (/ PLX), or
left on the stack when it is itself an argument.  Without --shape=mpw nothing changes.

Checks: the forms as instruction sequences; a function left to the stack generator has the
store; values in the simulator through its toolbox model (MMStartUp, DisposeHandle): results, a
result in a condition and in a sum, and _toolErr (cleared by a call with --shape=mpw; untouched
without).  The simulator has no call that fails, so the carry-set path is checked as code only.
"""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

failures = 0

IDIOMS = """typedef unsigned Word;
#define dispatcher 0xE10000L
#define stackEntry 0xE100B0L
extern pascal void SysCall() inline(0x0000, stackEntry);
extern pascal Word Ver(void) inline(0x0404, dispatcher);
extern pascal long Get(Word a) inline(0x1234, dispatcher);
extern pascal void Put(Word a, long b) inline(0x0A0F, dispatcher);
struct P { int pCount; long x; } blk;
void gs(void) { SysCall(&blk, 0x2006); }
int ver(void) { return Ver(); }
long get(int a) { return Get(a); }
void put(int a) { Put(a, Get(Ver())); }
void drop(void) { Ver(); }
int fb(int a) { float f; f = (float)a; return Ver(); }
"""

STORE = ["BCS*", "LDA #$0000", "STA >_toolErr"]
SEQS = [
    ("gs", "SysCall(&blk, 0x2006): PEA ^blk / PEA blk / PEA $2006 / LDX #$0000 / JSL $E100B0, "
           "the store",
     ["PEA ^blk", "PEA blk", "PEA $2006", "LDX #$0000", "JSL $E100B0"] + STORE),
    ("ver", "a word result: PHA / LDX #$0404 / JSL $E10000, the store, PLA",
     ["PHA", "LDX #$0404", "JSL $E10000"] + STORE + ["PLA"]),
    ("get", "a long result: PHX / PHA / PEI ($FF) / LDX #$1234 / JSL $E10000, the store, "
            "PLA / PLX",
     ["PHX", "PHA", "PEI ($FF)", "LDX #$1234", "JSL $E10000"] + STORE + ["PLA", "PLX"]),
    ("put", "results as arguments stay on the stack",
     ["PEI ($FF)", "PHX", "PHA", "PHA", "LDX #$0404", "JSL $E10000"] + STORE +
     ["LDX #$1234", "JSL $E10000"] + STORE + ["LDX #$0A0F", "JSL $E10000"] + STORE),
    ("drop", "an unused result is pulled: PHA / LDX #$0404 / JSL $E10000, the store, PLA",
     ["PHA", "LDX #$0404", "JSL $E10000"] + STORE + ["PLA"]),
]

# The simulator's toolbox model: MMStartUp ($0202) returns $1001, DisposeHandle ($1002) takes
# its argument off; every call returns with carry clear.
VAL = """unsigned long *const o = (unsigned long *)0x14000;
int _toolErr;
#define dispatcher 0xE10000L
extern pascal unsigned MMStartUp(void) inline(0x0202, dispatcher);
extern pascal void DisposeHandle(long h) inline(0x1002, dispatcher);
int one(void) { return MMStartUp(); }
int err(void) { _toolErr = 0x7777; MMStartUp(); return _toolErr; }
int cnd(int a) { if (MMStartUp() == a) return 1; return 2; }
int sum(int a) { return MMStartUp() + a; }
int two(void) { return MMStartUp() - MMStartUp() + 5; }
long dsp(long h) { DisposeHandle(h); DisposeHandle(h + 1L); return h; }
void main(void) {
    unsigned guard = 0x1234;
    o[0] = (unsigned)one();
    o[1] = (unsigned)err();
    o[2] = (unsigned)cnd(0x1001);
    o[3] = (unsigned)cnd(0x1002);
    o[4] = (unsigned)sum(0x0220);
    o[5] = (unsigned)two();
    o[6] = (unsigned long)dsp(0x00123456L);
    o[7] = guard;
}
"""
NAMES = ["one", "err", "cnd", "sum", "two", "dsp"]


def asserts(mpw):
    want = [0x1001, 0 if mpw else 0x7777, 1, 2, 0x1221, 5, 0x00123456, 0x1234]
    return [(0x14000 + 4 * i, 32, v) for i, v in enumerate(want)]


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
    cc = vh._explicit("--cc")
    runtime = vh._explicit("--rt")
    vh._runtime_obj = lambda tmp: (runtime, None)

    with tempfile.TemporaryDirectory() as td:
        c, s = os.path.join(td, "idioms.c"), os.path.join(td, "idioms.s")
        open(c, "w", encoding="ascii", newline="\n").write(IDIOMS)
        r = subprocess.run([cc, "-S", "--std=c89", "--shape=mpw", "-o", s, c],
                           capture_output=True, text=True)
        check("the idiom source compiles with --shape=mpw", r.returncode == 0,
              (r.stdout + r.stderr)[-300:])
        if r.returncode:
            print(f"\n{failures} failure(s)")
            return 1
        text = open(s).read()
        ins = {n: body(text, n) for n, _, _ in SEQS}
        check("five functions are generated by the accumulator generator",
              all(v is not None for v in ins.values()),
              "\n".join(ln for ln in text.splitlines() if "generator" in ln))
        for name, label, seq in SEQS:
            if ins[name] is not None:
                check(label, has_seq(ins[name], seq), ins[name])
        fb = body(text, "fb", tag=" ---")
        check("fb (it uses a float) is left to the stack generator", fb is not None,
              "\n".join(ln for ln in text.splitlines() if "generator" in ln))
        if fb is not None:
            check("  and stores _toolErr after its inline call",
                  has_seq(fb, ["LDX #$0404", "JSL $E10000"] + STORE), fb)
        lines = [" ".join(ln.split(";")[0].split()) for ln in text.splitlines()]
        n = sum(ln in ("EXTERN _toolErr", "IMPORT _toolErr") for ln in lines)
        check("_toolErr is imported once", n == 1, [ln for ln in lines if "_toolErr" in ln][:4])

        r = subprocess.run([cc, "-S", "--std=c89", "-o", s, c], capture_output=True, text=True)
        text = open(s).read() if r.returncode == 0 else "_toolErr"
        check("without --shape=mpw there is no _toolErr store", "_toolErr" not in text)

    # Ledger CG-acc-default: the default shape uses the accumulator generator
    # too, without the _toolErr store.
    for opt, label, mpw in (("--shape=mpw", "MPW shape", True),
                            (None, "default shape", False)):
        case = {"name": "acc_inline_values", "lang": "c", "runtime": True, "load": 0x2000,
                "src": VAL, "asserts": asserts(mpw)}
        ok, log = vh.run_case(case, opt=opt)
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
              [n for n in took if n != "main"] == NAMES,
              "\n".join(ln for ln in text.splitlines() if "generator" in ln))
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
