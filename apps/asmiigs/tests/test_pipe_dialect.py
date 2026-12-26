#!/usr/bin/env python3
"""ASM-178: the `|` operator follows the dialect of the source file it is written in.

Dialects (docs/reference/ASM_DIALECTS.md):
  * ORCA/M and APW: `|` (or `!`) is the bit-shift operator at multiplication precedence, a|b = a*2^b
    (CPW/APW Assembler Reference 6/20/86 pp.4-8/4-9; ORCA/M FEval EV3A-EV3F).  ORCA's M16.Util writes the
    high word of a label as `(label)|-16`.
  * MPW IIGS: `|` is bitwise OR (shipped 6.0.1 System Tools 2 bytes for ATP_includes.aii:1819 `and #atpxobit|7`
    assemble to `29 27`, $20|7 = $27).
Each file is classified by its own statements (ingest_expr_dialect_file); a file with no deciding statements
inherits the dialect of its includer; the main input defaults to MPW.  A macro body uses the dialect of the file
that defined it.  --bind-pipe orca|mpw and --dialect-orca override every file.

Oracle: each case is assembled next to a reference source that spells the intended value without `|`
(an explicit constant or `>>N`); the two OMF objects must be byte-identical.
"""
from pathlib import Path
import argparse, json, os, subprocess, tempfile

ap = argparse.ArgumentParser()
ap.add_argument('--asmiigs', type=Path, required=True)
a = ap.parse_args()
ASM = str(a.asmiigs.resolve())
tmp = tempfile.TemporaryDirectory(prefix="asmiigs-pipe-dialect-")
W = Path(tmp.name)
ENV = {k: v for k, v in os.environ.items() if not k.startswith(('ROSETTA_', 'ASM_'))}
checks = failures = 0
n = 0


def build(files, flags=(), report=False):
    global n
    n += 1
    d = W / str(n)
    d.mkdir()
    for name, text in files.items():
        (d / name).write_text(text)
    cmd = [ASM, "main.s", "-o", "t.o", *flags] + (["--ingest-report", "m.json"] if report else [])
    r = subprocess.run(cmd, cwd=d, capture_output=True, text=True, env=ENV, timeout=30)
    out = (d / "t.o").read_bytes() if (d / "t.o").exists() and r.returncode == 0 else None
    man = json.loads((d / "m.json").read_text()) if report and (d / "m.json").exists() else None
    return out, r.stdout + r.stderr, man


def check(name, cond, detail=""):
    global checks, failures
    checks += 1
    if not cond:
        failures += 1
        print("FAIL", name, detail[:400])


def same(name, files, ref_files, flags=(), ref_flags=("--bind-pipe", "mpw")):
    o, msg, _ = build(files, flags)
    r, rmsg, _ = build(ref_files, ref_flags)
    check(name, o is not None and r is not None and o == r,
          f"case={'ok' if o else msg} ref={'ok' if r else rmsg}")


# ---- ORCA-classified file (ORCA-only directives: start, gequ, typed dc) ------------------------------
def orca(body):
    return ("         keep  t\nconst    gequ  $12345678\nMain     start\n         longa on\n"
            "         longi on\n" + body + "first    nop\n         rtl\n         end\n")


ORCA_CASES = [
    ("orca abs #$12345678|-16", "         lda   #$12345678|-16\n", "         lda   #$1234\n"),
    ("orca abs equate #const|-16", "         lda   #const|-16\n", "         lda   #$1234\n"),
    ("orca abs (x)|-8", "         lda   #($123456)|-8\n", "         lda   #$1234\n"),
    ("orca abs left shift 1|4", "         lda   #1|4\n", "         lda   #16\n"),
    ("orca precedence a*b|c (mult level, left to right)", "         lda   #2*3|1\n", "         lda   #12\n"),
    ("orca precedence a+b|-16 = a+(b|-16)", "         dc    i4'$10000+$20000|-16'\n", "         dc    i4'$10002'\n"),
    ("orca typed dc i4 shift", "         dc    i4'$12345678|-16'\n", "         dc    i4'$1234'\n"),
    ("orca reloc pea first|-16", "         pea   first|-16\n", "         pea   first>>16\n"),
    ("orca reloc pea +(first)|-16 (M16.Util form)", "         pea   +(first)|-16\n", "         pea   first>>16\n"),
    ("orca reloc lda #first|-8", "         lda   #first|-8\n", "         lda   #first>>8\n"),
    ("orca import pea helper|-16", "         pea   helper|-16\n", "         pea   helper>>16\n"),
]
for name, body, ref in ORCA_CASES:
    same(name, {"main.s": orca(body)}, {"main.s": orca(ref)})
    # explicit override: --bind-pipe mpw makes the same ORCA file an OR
same("override --bind-pipe mpw on ORCA file is OR",
     {"main.s": orca("         lda   #$1200|$34\n")}, {"main.s": orca("         lda   #$1234\n")},
     flags=("--bind-pipe", "mpw"))


# ---- MPW-classified file (PROC/ENDP, DC.W) -------------------------------------------------------------
def mpw(body):
    return (" MACHINE 65816\n LONGA ON\n LONGI ON\nMain PROC\n" + body + "first NOP\n ENDP\n")


MPW_CASES = [
    ("mpw abs OR (ATP_includes and #atpxobit|7)", " AND #$20|7\n", " AND #$27\n"),
    ("mpw abs OR DC.W", " DC.W $1200|$34\n", " DC.W $1234\n"),
    ("mpw abs OR chain", " DC.W 1|2|4\n", " DC.W 7\n"),
    ("mpw |-16 stays OR", " DC.L $12345678|-16\n", " DC.L $FFFFFFF8\n"),
]
for name, body, ref in MPW_CASES:
    same(name, {"main.s": mpw(body)}, {"main.s": mpw(ref)})
same("override --bind-pipe orca on MPW file is shift",
     {"main.s": mpw(" DC.W $123456|-8\n")}, {"main.s": mpw(" DC.W $1234\n")}, flags=("--bind-pipe", "orca"))
# --dialect-orca also writes an ORCA/APW object (ASM-216/220/221: no ~MAIN, no GLOBAL for a
# segment's own name), so its reference is assembled the same way; the reference spells the
# value without `|` or `--`, so the dialect does not change it.
same("override --dialect-orca on MPW file is shift",
     {"main.s": mpw(" DC.W $123456|-8\n")}, {"main.s": mpw(" DC.W $1234\n")}, flags=("--dialect-orca",),
     ref_flags=("--dialect-orca",))

# ---- undecided include inherits its includer -----------------------------------------------------------
UND = "         lda   #$123456|-8\n"
same("undecided include inherits ORCA",
     {"main.s": orca("         copy  inc.s\n"), "inc.s": UND},
     {"main.s": orca("         lda   #$1234\n")})
same("undecided include inherits MPW",
     {"main.s": mpw(" INCLUDE 'inc.s'\n"), "inc.s": " DC.W $1200|$34\n"},
     {"main.s": mpw(" DC.W $1234\n")})

# ---- macros carry the dialect of the file that defined them --------------------------------------------
ORCA_MAC = ("         macro\n&lab     hiword &v\n&lab     dc    i2'(&v)|-16'\n         mend\n")
same("macro defined in ORCA include, expanded in MPW main = shift",
     {"main.s": " MACHINE 65816\n INCLUDE 'mac.s'\nMain PROC\n hiword $12345678\n ENDP\n",
      "mac.s": "xx       gequ  1\n" + ORCA_MAC},
     {"main.s": " MACHINE 65816\nMain PROC\n DC.W $1234\n ENDP\n"})
same("macro defined in MPW include, expanded in ORCA main = OR",
     {"main.s": "         keep  t\n         copy  mac.s\nMain     start\n         orw   $1200\n         end\n",
      "mac.s": " MACRO\n orw &v\n DC.W (&v)|$34\n ENDM\n"},
     {"main.s": "         keep  t\nMain     start\n         dc    i2'$1234'\n         end\n"})

# ---- ASM-180: `++` / `--` -- MPW IIGS OR / XOR, ORCA/APW signs (A--B = A-(-B)) -------------------------------
same("orca 5--3 is 5-(-3)", {"main.s": orca("         dc    i2'5--3'\n")}, {"main.s": orca("         dc    i2'8'\n")})
same("orca 5++3 is 5+(+3)", {"main.s": orca("         dc    i2'5++3'\n")}, {"main.s": orca("         dc    i2'8'\n")})
same("mpw 5--3 is XOR (Installer A9 FF EF)", {"main.s": mpw(" DC.W 5--3\n DC.W $1000--$FFFF\n")},
     {"main.s": mpw(" DC.W 6\n DC.W $EFFF\n")})
same("mpw 5++3 is OR", {"main.s": mpw(" DC.W 5++3\n")}, {"main.s": mpw(" DC.W 7\n")})
same("--bind-pipe mpw leaves ORCA `--` as signs",
     {"main.s": orca("         dc    i2'5--3'\n")}, {"main.s": orca("         dc    i2'8'\n")}, flags=("--bind-pipe", "mpw"))
same("--dialect-orca makes MPW-file `--` signs",
     {"main.s": mpw(" DC.W 5--3\n")}, {"main.s": mpw(" DC.W 8\n")}, flags=("--dialect-orca",),
     ref_flags=("--dialect-orca",))   # same object form as the case (see above)
same("ORCA macro `--` expanded in MPW file keeps ORCA signs",
     {"main.s": " MACHINE 65816\n INCLUDE 'mac.s'\nMain PROC\n twoword 5\n ENDP\n",
      "mac.s": "xx       gequ  1\n         macro\n&lab     twoword &v\n&lab     dc    i2'&v--3'\n         mend\n"},
     {"main.s": " MACHINE 65816\nMain PROC\n DC.W 8\n ENDP\n"})

# ---- ASM-179: a bitwise or multiplicative operator on a relocatable/imported address is a located error -----
def refused(name, files, flags=()):
    o, msg, _ = build(files, flags)
    check(name, o is None and "ASM-179" in msg, msg)


for op in ["first|$8000", "first&$FF00", "first^1", "first++1", "first--1", "helper|1", "first*2", "first/256",
           "(first)&$FFFF"]:
    refused("mpw reloc refused: " + op, {"main.s": mpw(" IMPORT helper\n DC.W " + op + "\n")})
for op in ["first**$FF", "first*2"]:
    refused("orca reloc refused: " + op, {"main.s": orca("         dc    i2'" + op + "'\n")})
same("mpw allowed: label+(3&1), |label, (b-a)&$FF, label>>16",
     {"main.s": mpw(" DC.W first+(3&1)\n LDA |first\n DC.W (first-Main)&$FF\n DC.W first>>16\n")},
     {"main.s": mpw(" DC.W first+1\n LDA first\n DC.W first-Main\n DC.W first>>16\n")})

# A fixed-ORG segment's labels are known numbers (IIgs ROM MONITOR, `PROC ORG $FF7600`, builds a JML in a
# register as `LDA #ROMTOOL*256+$5C`): accepted, and the bytes carry the folded value (there = $FF7605).
o, msg, _ = build({"main.s": " MACHINE 65816\nMon PROC ORG $FF7600\n LONGA ON\n LDA #there*256+$5C\n"
                             " DC.W there&$FF00\nthere NOP\n ENDP\n"})
check("fixed-ORG segment: label*256+$5C and label&$FF00 are numbers",
      o is not None and "ASM-179" not in msg and bytes.fromhex("a95c050076ea") in o, msg)

# ---- classifier, reported per file in the ingest manifest ---------------------------------------------
_, msg, man = build({"main.s": mpw(" INCLUDE 'o.s'\n INCLUDE 'u.s'\n"),
                     "o.s": "x        gequ  1\ny        gequ  2\n", "u.s": " NOP\n"}, report=True)
votes = {Path(f["file"]).name.lower(): f.get("expr_dialect") for f in (man or {}).get("files", [])}
check("manifest per-file votes", votes.get("main.s") == "MPW" and votes.get("o.s") == "ORCA"
      and votes.get("u.s") == "undecided", f"{votes} {msg}")
pipe = (man or {}).get("toolchain_dialect", {}).get("bindings", {}).get("pipe", {})
check("manifest binding per_file/source", pipe.get("effective") == "per_file" and pipe.get("from") == "source", str(pipe))

print("checks", checks, "failures", failures)
raise SystemExit(bool(failures))
