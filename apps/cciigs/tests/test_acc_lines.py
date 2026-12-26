#!/usr/bin/env python3
"""The accumulator generator emits C source locations, and -g changes none of its instructions.
Ledger CG-acc-lines.

-g made cg_gen send every function to the stack generator (`acc_tried = mpw_shape &&
!debug_info`): the accumulator generator emitted no source markers, so a -g build was another
program, not the same program with line records.  cciigs_source_locations states the rule for the
default shape: -g must leave the executable assembly unchanged.  Under --shape=mpw it did not hold,
and it would not once the default shape uses the accumulator generator.

Now the accumulator generator writes a marker before each statement, from the statement's own IR
node (sema's location), and closes the range where a node has none; the prologue is the function's
line, the exit the last return's (an implicit one: the closing brace).  -g no longer keeps a
function from it.

Checks, under --shape=mpw at -O0 and -O2, on a fixture both functions of which the accumulator
generator covers: the same instructions with and without -g, from the accumulator generator both
times; every instruction has a C line; each call is on its statement's line (both calls of a
two-line return on the return's); the prologue on the function's line and vfun's implicit exit on
its closing brace; a for's, a while's and a do's back-edge on the condition's line; the jump over
an else on the if's.
"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

failures = 0

FIXTURE = r'''int c_top(void); int c_finit(void); int c_fcond(void); int c_fstep(void); int c_fbody(void);
int c_wcond(void); int c_wbody(void); int c_ifcond(void); int c_then(void); int c_else(void);
int c_last(void); int c_ret1(void); int c_ret2(void); int c_dobody(void); int c_docond(void);
int sink;
void
vfun(int c)
{
    int k;
    sink = c_top();
    for (k = c_finit();
         k < c_fcond();
         k += c_fstep()) {
        sink = c_fbody();
    }
    while (c_wcond())
        sink = c_wbody();
    do {
        sink = c_dobody();
    } while (c_docond());
    if (c_ifcond())
        sink = c_then();
    else
        sink = c_else();
    sink = c_last() + c;
} /* END-vfun */
int
ret(int a)
{
    if (a)
        return c_ret1();
    return c_ret2() +
           a;
}
'''

MARKER = re.compile(r'^;@rosetta-source-v1 line=(\d+) filehex=([0-9a-f]+|-)\s*$')
NON_INSN = {'LONGA', 'LONGI', 'DS', 'DC', 'ENDP', 'END', 'EXPORT', 'IMPORT',
            'EXTERN', 'ENTRY', 'ALIGN'}


def check(label, ok, detail=""):
    global failures
    failures += not ok
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + ("" if ok else f"   {detail}"))


def line_of(needle):
    hits = [i for i, t in enumerate(FIXTURE.splitlines(), 1) if needle in t]
    assert len(hits) == 1, (needle, hits)
    return hits[0]


def instruction_map(asm):
    """[(function, mnemonic, operand, c_line)] for every instruction in a PROC."""
    out, func, line = [], None, 0
    for raw in asm.splitlines():
        m = MARKER.match(raw)
        if m:
            line = int(m.group(1)) if m.group(2) != '-' else 0
            continue
        code = raw.split(';', 1)[0].rstrip()
        if not code.strip():
            continue
        if not raw[0].isspace():
            f = code.split()
            if len(f) >= 2 and f[1] == 'PROC':
                func = f[0]
            continue
        f = code.split(None, 1)
        mn = f[0].upper()
        if mn in NON_INSN:
            if mn == 'ENDP':
                func = None
            continue
        if func is not None:
            out.append((func, mn, f[1].strip() if len(f) > 1 else '', line))
    return out


def is_branch(mn):
    return mn in ('BRA', 'BRL', 'JMP', 'JML') or (len(mn) == 3 and mn[0] == 'B' and mn != 'BIT')


def main():
    if "--cc" not in sys.argv:
        print("ERROR: required tool argument missing: --cc")
        return 2
    cc = sys.argv[sys.argv.index("--cc") + 1]
    with tempfile.TemporaryDirectory() as td:
        src = Path(td) / "lines.c"
        src.write_text(FIXTURE)
        for opt in ("-O0", "-O2"):
            texts = []
            for debug in (False, True):
                out = Path(td) / f"l{opt}{debug}.s"
                r = subprocess.run([cc, "-S", "--std=c89", "--shape=mpw", opt,
                                    *(["-g"] if debug else []), "-o", str(out), str(src)],
                                   capture_output=True, text=True)
                texts.append(out.read_text() if r.returncode == 0 else "")
            both = all(t.count("(accumulator generator)") == 2 for t in texts)
            check(f"{opt}: both functions from the accumulator generator, with and without -g",
                  both, [re.findall(r"--- Function: .*", t) for t in texts])
            plain, dbg = instruction_map(texts[0]), instruction_map(texts[1])
            check(f"{opt}: -g changes no instruction", [i[:3] for i in plain] ==
                  [i[:3] for i in dbg] and plain, (len(plain), len(dbg)))
            unloc = [i for i in dbg if i[3] == 0]
            check(f"{opt}: every instruction has a C line", not unloc and dbg, unloc[:4])

            def call(name):
                k = [i for i, x in enumerate(dbg) if x[1] == "JSL" and x[2] == name]
                return k[0] if len(k) == 1 else None

            bad = []
            for name in ("c_top", "c_finit", "c_fcond", "c_fstep", "c_fbody", "c_wcond",
                         "c_wbody", "c_dobody", "c_docond", "c_ifcond", "c_then", "c_else",
                         "c_last", "c_ret1"):
                k = call(name)
                if k is None or dbg[k][3] != line_of(name + "()"):
                    bad.append((name, k is not None and dbg[k][3], line_of(name + "()")))
            k = call("c_ret2")
            if k is None or dbg[k][3] != line_of("return c_ret2("):
                bad.append(("c_ret2", k is not None and dbg[k][3], line_of("return c_ret2(")))
            check(f"{opt}: each call on its statement's line", not bad, bad)

            def first(func):
                return next((x for x in dbg if x[0] == func), None)
            check(f"{opt}: the prologues on the functions' lines",
                  first("vfun") and first("vfun")[3] == line_of("vfun(int c)") and
                  first("ret") and first("ret")[3] == line_of("ret(int a)"),
                  (first("vfun"), first("ret")))
            last = [x for x in dbg if x[0] == "vfun"][-1:] or [None]
            check(f"{opt}: vfun's implicit exit on its closing brace",
                  last[0] and last[0][3] == line_of("END-vfun"), last[0])

            def next_branch(after):
                k = call(after)
                if k is None:
                    return None
                k += 1
                while k < len(dbg) and not is_branch(dbg[k][1]):
                    k += 1
                return dbg[k][3] if k < len(dbg) else None
            edges = [("for back-edge", next_branch("c_fstep"), line_of("k < c_fcond(")),
                     ("while back-edge", next_branch("c_wbody"), line_of("while (c_wcond(")),
                     ("do back-edge", next_branch("c_docond"), line_of("} while (c_docond(")),
                     ("jump over the else", next_branch("c_then"), line_of("if (c_ifcond("))]
            check(f"{opt}: back-edges on their conditions' lines, the jump over the else on "
                  "the if's", all(g == w for _, g, w in edges), edges)
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
