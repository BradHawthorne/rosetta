#!/usr/bin/env python3
"""ASM-182/183: literals and constants per dialect (docs/reference/ASM_DIALECTS.md).

ORCA/M and APW files: every example of the ORCA/M 2.0 Assembler Reference, chapter 18 (pp. 312-315) -- comparisons,
.AND./.OR./.EOR./.NOT. (logical, 0 or 1), precedence, % binary, @ octal, $ hex, and character constants delimited
by ' or " with the FIRST four characters kept ('This is a character constant' = 1416128883).
Every dialect: an operand the parser cannot read is a located error, never a silent 0 (ASM-183):
EQU/GEQU and the data directives used to define or emit the fabricated value.

Oracle: each ORCA case `val equ EXPR` / `dc i4'val'` must be byte-identical to the same file with the manual's
stated value; each refusal must fail with the ledger tag in its message.
"""
from pathlib import Path
import argparse, os, subprocess, tempfile

ap = argparse.ArgumentParser()
ap.add_argument('--asmiigs', type=Path, required=True)
a = ap.parse_args()
ASM = str(a.asmiigs.resolve())
tmp = tempfile.TemporaryDirectory(prefix="asmiigs-dialect-literals-")
W = Path(tmp.name)
ENV = {k: v for k, v in os.environ.items() if not k.startswith(('ROSETTA_', 'ASM_'))}
checks = failures = n = 0


def build(text):
    global n
    n += 1
    d = W / str(n)
    d.mkdir()
    (d / "main.s").write_text(text, encoding="latin-1")
    r = subprocess.run([ASM, "main.s", "-o", "t.o"], cwd=d, capture_output=True, text=True, env=ENV, timeout=30)
    out = (d / "t.o").read_bytes() if r.returncode == 0 and (d / "t.o").exists() else None
    return out, r.stdout + r.stderr


def check(name, cond, detail=""):
    global checks, failures
    checks += 1
    if not cond:
        failures += 1
        print("FAIL", name, detail[:400])


def orca(body):
    return ("         keep  t\nLOOPCOUNT equ 5\nMain     start\n         longa on\n         longi on\n" + body +
            "         rtl\n         end\n")


ORCA_MANUAL = [  # (page, expression, value stated by the manual)
    (312, "2<4", 1), (312, "2+1<>$FFF", 1), (312, "LOOPCOUNT=LOOPCOUNT+1", 0),
    (312, "5+6", 11), (312, "-3+2", -1), (312, "1.OR.0", 1), (312, "3/4+6*2", 12),
    (312, "3", 3), (312, "3/4", 0), (312, "1+2*3", 7),
    (313, "6*7=42", 1), (313, ".NOT.(4+6=10)", 0),
    (314, "%0", 0), (314, "%1", 1), (314, "%10", 2), (314, "%10100101", 165),
    (314, "@6", 6), (314, "@7", 7), (314, "@10", 8), (314, "3", 3), (314, "457", 457),
    (315, "$9", 9), (315, "$A", 10), (315, "$B", 11), (315, "$89ABCD", 9022413),
    (315, "'a'", 97), (315, '"A"', 65), (315, "'This is a character constant'", 1416128883), (315, "''''", 39),
]
for pg, e, v in ORCA_MANUAL:
    o, msg = build(orca(f"val      equ   {e}\n         dc    i4'val'\n"))
    r, rmsg = build(orca(f"val      equ   {v & 0xFFFFFFFF}\n         dc    i4'val'\n"))
    check(f"ORCA/M 2.0 p.{pg}: {e} = {v}", o is not None and o == r, msg if o is None else rmsg if r is None else "bytes differ")

# ORCA: " and ' are the same delimiter; a doubled delimiter is the character itself.
for e, v in [('"AB"', 0x4142), ("'AB'", 0x4142), ('""""', 0x22), ('"it""s"', 0x69742273)]:
    o, msg = build(orca(f"val      equ   {e}\n         dc    i4'val'\n"))
    r, _ = build(orca(f"val      equ   {v}\n         dc    i4'val'\n"))
    check(f"ORCA char constant {e} = ${v:X}", o is not None and o == r, msg)


def mpw(body):
    return " MACHINE 65816\n LONGA ON\n LONGI ON\n" + body + "Main PROC\n DC.L val\n ENDP\n"


def refused(name, text):
    o, msg = build(text)
    check(name, o is None and "ASM-183" in msg, msg)


refused('MPW EQU "A" (one char between double quotes)', mpw('val EQU "A"\n'))
refused("MPW EQU 'abc (unterminated)", mpw("val EQU 'abc\n"))
refused("MPW EQU 5+ (dangling operator)", mpw("val EQU 5+\n"))
refused("ORCA gequ 5* (dangling operator)", "         keep  t\nval      gequ  5*\nMain     start\n         rtl\n         end\n")
refused("MPW DC.W 3* (dangling operator)", " MACHINE 65816\nMain PROC\n DC.W 3*\n ENDP\n")
refused('MPW DC.W "A"', ' MACHINE 65816\nMain PROC\n DC.W "A"\n ENDP\n')
o, msg = build(" MACHINE 65816\nMain PROC\n LDA #5+\n ENDP\n")
check("MPW LDA #5+ (dangling operator) refused", o is None, msg)
# MPW single-quoted constants are unchanged: first character most significant.
o, msg = build(mpw("val EQU 'AB'\n"))
r, _ = build(mpw("val EQU $4142\n"))
check("MPW 'AB' = $4142", o is not None and o == r, msg)

print(f"checks {checks} failures {failures}")
raise SystemExit(1 if failures else 0)
