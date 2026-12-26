#!/usr/bin/env python3
"""The accumulator code generator: a switch through a jump table.  Ledger CG-acc-17.

Apple's MPW C dispatch (FOLDERPRIV $07C8, cases 1..10; $041F, cases $1002..$1005):

    DEC A                      ; or SEC / SBC #lowest; nothing when the lowest case is 0
    CMP #count
    BCC +3
    LDA #count                 ; out of range: the entry after the last
    ASL A
    TAX
    JMP (table,X)

and the table has one entry per value from the lowest case to the highest, then the default.

The same instructions are generated here.  Apple's code has the table and the dispatch after the
case bodies, reached by BRL from the selector; so do these under --shape=mpw since ledger
CG-mpw-switch.

Checks: the dispatch as an instruction sequence, the table's length; values in the simulator with
--shape=mpw and without (in range, below, above, fall through, break and continue in a loop, no
default, negative cases).
"""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

failures = 0

FUNCS = """int s1(int a) {
    switch (a) {
    case 1: return 10;
    case 2: return 20;
    case 3: return 30;
    case 4: return 40;
    case 5: return 50;
    default: return 99;
    }
}
int s2(int a) {
    int r;
    r = 0;
    switch (a) {
    case 0x1002: r = 1; break;
    case 0x1003: r = 2; break;
    case 0x1004: r = 3;
    case 0x1005: r = r + 4; break;
    case 0x1006: r = 9; break;
    }
    return r;
}
int s3(int a) {
    switch (a) {
    case -2: return 1;
    case -1: return 2;
    case 0: return 3;
    case 1: return 4;
    case 2: return 5;
    }
    return 0;
}
int s4(int n) {
    int i;
    int t;
    t = 0;
    for (i = 0; i < n; i++) {
        switch (i) {
        case 0: t = t + 1; break;
        case 1: t = t + 10; break;
        case 2: continue;
        case 3: t = t + 100; break;
        case 4: t = t + 1000; break;
        default: t = t + 3; break;
        }
    }
    return t;
}
"""
NAMES = ["s1", "s2", "s3", "s4"]


def s1(a):
    return {1: 10, 2: 20, 3: 30, 4: 40, 5: 50}.get(a, 99)


def s2(a):
    return {0x1002: 1, 0x1003: 2, 0x1004: 7, 0x1005: 4, 0x1006: 9}.get(a, 0)


def s3(a):
    return {-2: 1, -1: 2, 0: 3, 1: 4, 2: 5}.get(a, 0)


CASES = ([(f"s1({a})", s1(a)) for a in (0, 1, 2, 3, 4, 5, 6, -1, 0x4001)] +
         [(f"s2(0x{a:X})", s2(a)) for a in (0x1001, 0x1002, 0x1003, 0x1004, 0x1005, 0x1006,
                                             0x1007, 2)] +
         [(f"s3({a})", s3(a)) for a in (-3, -2, -1, 0, 1, 2, 3)] +
         [("s4(8)", 1 + 10 + 100 + 1000 + 9), ("s4(2)", 11), ("s4(0)", 0)])
VAL = ("unsigned long *const o = (unsigned long *)0x14000;\n" + FUNCS +
       "void main(void) {\n    unsigned guard = 0x1234;\n" +
       "".join(f"    o[{i}] = (unsigned)({c});\n" for i, (c, _) in enumerate(CASES)) +
       f"    o[{len(CASES)}] = guard;\n}}\n")
ASSERTS = [(0x14000 + 4 * i, 32, v & 0xFFFF) for i, (_, v) in enumerate(CASES)]
ASSERTS.append((0x14000 + 4 * len(CASES), 32, 0x1234))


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
        c, s = os.path.join(td, "sw.c"), os.path.join(td, "sw.s")
        open(c, "w", encoding="ascii", newline="\n").write(FUNCS)
        r = subprocess.run([cc, "-S", "--std=c89", "--shape=mpw", "-o", s, c],
                           capture_output=True, text=True)
        check("the source compiles with --shape=mpw", r.returncode == 0,
              (r.stdout + r.stderr)[-300:])
        if r.returncode:
            print(f"\n{failures} failure(s)")
            return 1
        text = open(s).read()
        ins = {n: body(text, n) for n in NAMES}
        check("all four functions are generated by the accumulator generator",
              all(v is not None for v in ins.values()),
              "\n".join(ln for ln in text.splitlines() if "generator" in ln))
        if any(v is None for v in ins.values()):
            print(f"\n{failures} failure(s)")
            return 1
        # Ledger CG-mpw-switch: under --shape=mpw the selector is followed by BRL to the
        # dispatch, and the table (six entries) then the dispatch come after the bodies, as
        # Apple's ($07B2 table, $07C8 dispatch; $0415 table, $041F dispatch).
        table = ["DC A2*"] * 6
        tail = ["BCC*", "LDA #$0005", "ASL A", "TAX", "JMP (*"]
        check("cases 1..5: LDA $FF / BRL; six entries; DEC A / CMP #$0005 / BCC / "
              "LDA #$0005 / ASL A / TAX / JMP (table,X)",
              has_seq(ins["s1"], ["LDA $FF", "BRL *"]) and
              has_seq(ins["s1"], table + ["DEC A", "CMP #$0005"] + tail) and
              sum(i.startswith("DC A2") for i in ins["s1"]) == 6, ins["s1"])
        check("cases $1002..$1006: SEC / SBC #$1002 / CMP #$0005 (Apple's $041F)",
              has_seq(ins["s2"], ["LDA $FF", "BRL *"]) and
              has_seq(ins["s2"], table + ["SEC", "SBC #$1002", "CMP #$0005"] + tail), ins["s2"])
        check("cases -2..2: SEC / SBC #$FFFE / CMP #$0005",
              has_seq(ins["s3"], ["LDA $FF", "BRL *"]) and
              has_seq(ins["s3"], table + ["SEC", "SBC #$FFFE", "CMP #$0005"] + tail), ins["s3"])
        check("cases 0..4: no subtraction",
              has_seq(ins["s4"], ["LDA*", "BRL *"]) and
              has_seq(ins["s4"], table + ["CMP #$0005"] + tail), ins["s4"])

    case = {"name": "acc_switch_values", "lang": "c", "runtime": True, "load": 0x2000,
            "src": VAL, "asserts": ASSERTS}
    for opt, label in (("--shape=mpw", "accumulator generator"), (None, "stack generator")):
        ok, log = vh.run_case(dict(case), opt=opt)
        if ok is None:
            print(log)
            return 77
        check(f"values, {label}", bool(ok), log)
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
