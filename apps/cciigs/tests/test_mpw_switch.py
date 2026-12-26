#!/usr/bin/env python3
"""MPW IIGS C's table switch under --shape=mpw: the dispatch after the case bodies.  Ledger
CG-mpw-switch.

Apple's FOLDERPRIV CDEV, `switch(message)` (cases 1..10, no default):

    LDA $FF / BRL dispatch              the selector, then on to the dispatch
    <the case bodies>                   each break: BRL end
  dflt: BRL end                         the slot for a value with no case
  table: DW case1 / DW case2 / DW dflt ... / DW dflt     one per value, then the default
  dispatch: DEC A / CMP #$000A / BCC ok / LDA #$000A / ok: ASL A / TAX / JMP (table,X)
  end:

and its `switch(ctlValue)` (cases $1002..$1005) the same with SEC / SBC #$1002.  cciigs put the
dispatch and the table first, the bodies after them, and a break was BRA.  Under --shape=mpw a
table switch is now laid out as Apple's, and a break out of it is BRL.  A sparse switch (the
compare chain) and the default shape are unchanged.

Checks: the order selector / BRL / bodies / dflt BRL / table / dispatch / end, BRL breaks, the
missing values' table entries on dflt; with a default label, the missing values go to it;
values in the simulator in both shapes, including fall-through, a nested switch and out-of-range
selectors.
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

FUNCS = """int g;
int sw(int m)
{
    int r = 0;
    switch (m) {
    case 1: r = 10; break;
    case 2: r = 20; break;
    case 4: r = 40; break;
    case 5: r = 50; break;
    }
    return r;
}
int swd(int m)
{
    int r;
    switch (m) {
    case 3: r = 30; break;
    case 4: r = 40;
    case 5: r += 5; break;
    case 7: r = 70; break;
    default: r = 99; break;
    }
    return r;
}
int nest(int m, int n)
{
    int r = 1;
    switch (m) {
    case 0: r = 2; break;
    case 1:
        switch (n) {
        case 6: r = 60; break;
        case 7: r = 70; break;
        case 8: r = 80; break;
        }
        r += 1;
        break;
    case 2: r = 3; break;
    }
    return r;
}
"""


def py_sw(m):
    return {1: 10, 2: 20, 4: 40, 5: 50}.get(m, 0)


def py_swd(m):
    if m == 3:
        return 30
    if m == 4:
        return 45
    if m == 5:
        return None             # r += 5 on an unset r: not checked
    if m == 7:
        return 70
    return 99


def py_nest(m, n):
    if m == 0:
        return 2
    if m == 1:
        return {6: 60, 7: 70, 8: 80}.get(n, 1) + 1
    if m == 2:
        return 3
    return 1


CASES = []
for m in (-1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 0x7FFF):
    CASES.append((f"sw({m})", py_sw(m)))
    if py_swd(m) is not None:
        CASES.append((f"swd({m})", py_swd(m)))
for m, n in ((0, 0), (1, 5), (1, 6), (1, 7), (1, 8), (1, 9), (2, 7), (3, 7), (-5, 6)):
    CASES.append((f"nest({m}, {n})", py_nest(m, n)))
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


def func(text, name):
    m = re.search(r"--- Function: %s\b.*?ENDP" % name, text, re.S)
    return m.group(0) if m else ""


def lines(block):
    out = []
    for ln in block.splitlines():
        code = ln.split(";")[0].rstrip()
        if code.strip():
            out.append(code.strip() if ln.startswith(" ") else code.split()[0] + ":")
            if not ln.startswith(" ") and len(code.split()) > 1:
                out.append(code.split(None, 1)[1].strip())
    return out


def main():
    for flag in ("--cc", "--as", "--ln", "--sim", "--rt"):
        if flag not in sys.argv:
            print("ERROR: required tool/runtime argument missing: " + flag)
            return 2
    cc = vh._explicit("--cc")
    runtime = vh._explicit("--rt")
    vh._runtime_obj = lambda tmp: (runtime, None)

    with tempfile.TemporaryDirectory() as td:
        c, s = os.path.join(td, "w.c"), os.path.join(td, "w.s")
        open(c, "w", encoding="ascii", newline="\n").write(FUNCS)
        r = subprocess.run([cc, "-S", "--std=c89", "--shape=mpw", "-o", s, c],
                           capture_output=True, text=True)
        t = open(s).read() if r.returncode == 0 else ""
        f = func(t, "sw")
        L = lines(f)
        try:
            k = next(i for i, x in enumerate(L) if x.startswith("LDA $") and
                     L[i + 1].startswith("BRL "))
            disp = L[k + 1].split()[1]
            body = L.index("LDA #$000A")                     # case 1's body
            jmp = next(i for i, x in enumerate(L) if x.startswith("JMP ("))
            tbl_lab = L[jmp].split("(")[1].split(",")[0]
            tl = L.index(tbl_lab + ":")
            dflt = L[tl - 2] if L[tl - 1].startswith("BRL ") else None
            entries = [x.split("'")[1] for x in L[tl + 1:tl + 7] if x.startswith("DC A2")]
            di = L.index(disp + ":")
            end = L[tl - 1].split()[1] if dflt else None
            ok = (k < body < tl < di < jmp and dflt is not None and
                  L[di + 1:di + 3] == ["DEC A", "CMP #$0005"] and len(entries) == 6 and
                  entries[2] == dflt[:-1] and entries[5] == dflt[:-1] and
                  L.index(end + ":") == jmp + 1)
        except (StopIteration, ValueError, IndexError):
            ok = False
        check("sw: selector / BRL dispatch / bodies / dflt BRL end / table / dispatch / end",
              ok, L)
        brks = [x for x in L if x.startswith(("BRA ", "BRL "))]
        check("sw: every break is BRL", "accumulator generator" in f and
              all(x.startswith("BRL ") for x in brks), brks)
        f = func(t, "swd")
        L = lines(f)
        jmp = next((i for i, x in enumerate(L) if x.startswith("JMP (")), -1)
        tl = L.index(L[jmp].split("(")[1].split(",")[0] + ":") if jmp > 0 else -1
        entries = [x.split("'")[1] for x in L[tl + 1:tl + 7] if x.startswith("DC A2")]
        default = L[L.index("LDA #$0063") - 1][:-1] if "LDA #$0063" in L else "?"
        check("swd: the missing value (6) and the default entry go to the default label",
              len(entries) == 6 and entries[3] == default and entries[5] == default,
              (entries, default))
        r = subprocess.run([cc, "-S", "--std=c89", "-o", s, c], capture_output=True, text=True)
        d = open(s).read() if r.returncode == 0 else ""
        # Ledger CG-acc-default: the default shape uses the accumulator
        # generator too, so the check is the layout itself.
        check("default shape: the switch is not laid out MPW's way (no BRL to the dispatch)",
              r.returncode == 0 and "accumulator generator" in d and
              not re.search(r"^\s+BRL\b", d, re.M))

    case = {"name": "mpw_switch_values", "lang": "c", "runtime": True, "load": 0x2000,
            "src": VAL, "asserts": ASSERTS}
    for opt, label in (("--shape=mpw", "MPW shape"), (None, "default shape")):
        ok, log = vh.run_case(dict(case), opt=opt)
        if ok is None:
            print(log)
            return 77
        check(f"values, {label}", bool(ok), log)
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
