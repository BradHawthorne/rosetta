#!/usr/bin/env python3
"""MPW IIGS C's data layout under --shape=mpw.  Ledger CG-mpw-data.

Apple's FOLDERPRIV code resource (the only resource of the shipped CDEV the build did not yet
match) shows how MPW IIGS C lays out a unit's data and reaches it:

  - the code first, then the data (body $0000..$1037 FolderPriv's six functions);
  - a scalar in segment `~globals`, reached absolute through the data bank (fstActive at $1038:
    `LDA $1038`, `STA $1038`);
  - an aggregate in segment `~arrays`, reached long (ioParms at $103A: `STA >$103A`):
    the initialized ones in source order, a function's static data in place, a string literal
    after the data its function declared before it (":FolderPriv.data", used in getPath, sits
    between getPath's statics and OpenFile's), then the uninitialized ones in source order
    (privParms $113F, namebuf $1155);
  - LinkIIgs then merges the segments in that order under -lseg, before CLib's own.

cciigs put the data first in declaration order, in the code's segment, and the accumulator
generator reached every datum the unit defined long.  Under --shape=mpw it now emits MPW's
layout; the default shape is unchanged.  A string literal is labelled `S~n` under that shape:
asmiigs scopes a `_` label to its PROC, so a function's reference to `_S0` in the later SEG
was taken as external.

Checks: the order and segments in the assembly; a scalar absolute and an aggregate long; values
in the simulator with --shape=mpw and without.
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

FUNCS = """int s1 = 5;
struct { int a; int b; } st1 = { 1, 2 };
char buf[10];
int s2;
char *msg(void)
{
    static int cnt = 3;
    static char tab[3] = { 7, 8, 9 };
    cnt = cnt + tab[1];
    return "hi";
}
int arr[2] = { 4, 6 };
int use(void) { s2 = s1 + st1.b + arr[1]; buf[2] = 9; return s2 + buf[2]; }
"""

CASES = [("use()", 5 + 2 + 6 + 9), ("s2", 13), ("(msg(), msg()[1])", ord('i')),
         ("buf[2]", 9)]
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


def labels(block):
    """The data labels of an assembly block, in order (static names without their suffix)."""
    out = []
    for ln in block.splitlines():
        m = re.match(r"^([A-Za-z_~][\w~]*)\s+(DS|DC)\b", ln)
        if m:
            out.append(re.sub(r"_\d+~\w+$", "", m.group(1)))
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
        c, s = os.path.join(td, "dl.c"), os.path.join(td, "dl.s")
        open(c, "w", encoding="ascii", newline="\n").write(FUNCS)
        r = subprocess.run([cc, "-S", "--std=c89", "--shape=mpw", "-o", s, c],
                           capture_output=True, text=True)
        check("the source compiles with --shape=mpw", r.returncode == 0,
              (r.stdout + r.stderr)[-300:])
        if r.returncode:
            print(f"\n{failures} failure(s)")
            return 1
        text = open(s).read()
        last_endp = text.rfind("ENDP")
        g = text.find("SEG '~globals'")
        a = text.find("SEG '~arrays'")
        check("the code comes first: SEG '~globals' and then SEG '~arrays' after the last ENDP",
              last_endp >= 0 and last_endp < g < a, (last_endp, g, a))
        if 0 <= g < a:
            gl = labels(text[g:a])
            ar = labels(text[a:])
            check("~globals: the scalars, initialized in source order then the rest: "
                  "s1, msg_cnt, s2", gl == ["s1", "msg_cnt", "s2"], gl)
            check("~arrays: st1, msg_tab, the literal, arr, then the uninitialized buf",
                  ar == ["st1", "msg_tab", "S~0", "arr", "buf"], ar)
        body = text.split("--- Function: use")[1].split("ENDP")[0]
        check("use: the scalar s1 absolute (`ADC s1`, not `>s1`), the aggregates long "
              "(>st1, >arr)",
              re.search(r"\b[A-Z]{3} s1\b", body) is not None and ">s1" not in body and
              ">st1" in body and ">arr" in body,
              body)

        r = subprocess.run([cc, "-S", "--std=c89", "-o", s, c], capture_output=True, text=True)
        text = open(s).read()
        check("the default shape is unchanged: the data before the code, no SEG",
              "SEG '" not in text and text.find("=== Global Data ===") < text.find("PROC"))

    case = {"name": "mpw_data_layout_values", "lang": "c", "runtime": True, "load": 0x2000,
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
