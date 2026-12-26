#!/usr/bin/env python3
"""A unit's TOOL and PRODOS routines stay tool and GS/OS calls in the programs that use it.

Ledger PC-sym-tool.  FindFileGS's link, once its options were translated (M-link-opts), reported
51 undefined names, most of them toolbox and GS/OS routines (SysBeep2, LEIdle, PenNormal,
TaskMasterDA, GetSysPrefsGS): the ORCA/MPW interface units declare `Procedure SysBeep2(p1: UNIV
integer); TOOL ($38, $03);` and `Function GetSysPrefsGS(p1: UNIV Ptr): integer; PRODOS ($200F);`,
but the unit's `.sym` recorded only `PROC;SysBeep2;2;...`, so a program using the unit compiled
`JSL SysBeep2`.  A PRODOS routine was a JSL to its name even in the file that declared it.

Ledger PC-tool-num.  The Tool Locator takes the tool set in X's low byte and the function in its
high byte (Apple's FINDFILE: OpenResourceFile, function $0A of tool set $1E, is LDX #$0A1E;
data/sigdb.tsv callnum 0x0A1E).  pciigs stored (toolset << 8) | func, so `TOOL ($38, $03)` was
LDX #$0338; and in a unit's interface TOOL and PRODOS kept no number at all (LDX #$0000).

Checks:
  - in a program, a TOOL routine it declares is LDX #$3803 / JSL $E10000;
  - in the unit's own file, a TOOL call is LDX #$3803 / JSL $E10000 and a PRODOS call is the
    class-1 dispatch (JSL $E100A8, DC I2'$200F'), as in cciigs (one libcg emitter);
  - through `uses`, the same calls compile the same way, with no JSL to either name;
  - the `.sym` is format 5 and records TOOL and PRODOS with their numbers;
  - a format-4 `.sym` is refused, naming the rebuild;
  - the program assembles, and links with no undefined symbol.
"""
import os
import re
import subprocess
import sys
import tempfile

PC = os.environ.get("PCIIGS_BIN")
ASM = os.environ.get("ASMIIGS_BIN")
LNK = os.environ.get("LINKIIGS_BIN")
failures = []


def check(label, ok, detail=""):
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + ("" if ok else f"   {detail}"))
    if not ok:
        failures.append(label)


UT = """unit UT;
interface
type PB = ^integer;
procedure Beep2(n: integer); TOOL ($38, $03);
function Prefs(p: PB): integer; PRODOS ($200F);
procedure Own;
implementation
procedure Own;
var r: integer;
begin
  Beep2(1);
  r := Prefs(nil)
end;
end.
"""

PROG = """program P;
uses UT;
var r: integer;
begin
  Beep2(2);
  r := Prefs(nil);
  if Prefs(nil) <> 0 then Beep2(3)
end.
"""


PROG_OWN = """program Q;
procedure Beep2(n: integer); TOOL ($38, $03);
begin
  Beep2(1)
end.
"""


def pc(d, src, out):
    r = subprocess.run([PC, "-I", d, "-o", os.path.join(d, out), os.path.join(d, src)],
                       capture_output=True, text=True, cwd=d)
    return r.returncode, r.stdout + r.stderr


def calls_ok(s):
    tool = re.search(r"LDX #\$3803\s*\n\s*JSL \$E10000", s, re.I) is not None
    gsos = re.search(r"JSL \$E100A8\s*\n\s*DC I2'\$200F'", s, re.I) is not None
    jsl_name = re.search(r"JSL (Beep2|Prefs)\b", s) is not None
    return tool, gsos, jsl_name


def main():
    if not PC or not os.path.exists(PC):
        print("PCIIGS_BIN not set")
        return 77
    with tempfile.TemporaryDirectory() as td:
        open(os.path.join(td, "Q.p"), "w", newline="\n").write(PROG_OWN)
        rc, out = pc(td, "Q.p", "Q.s")
        s = open(os.path.join(td, "Q.s")).read() if rc == 0 else ""
        check("in a program: its own TOOL routine is LDX #$3803 / JSL $E10000",
              rc == 0 and calls_ok(s)[0], (out + s)[-400:])
        open(os.path.join(td, "UT.p"), "w", newline="\n").write(UT)
        open(os.path.join(td, "P.p"), "w", newline="\n").write(PROG)
        rc, out = pc(td, "UT.p", "UT.s")
        check("the unit compiles", rc == 0, out[-300:])
        s = open(os.path.join(td, "UT.s")).read() if rc == 0 else ""
        tool, gsos, jsl = calls_ok(s)
        check("in the unit: TOOL is LDX #$3803 / JSL $E10000", tool, s[-600:])
        check("in the unit: PRODOS is JSL $E100A8 / DC I2'$200F'", gsos, s[-600:])
        check("in the unit: no JSL to Beep2 or Prefs", not jsl)
        sym = open(os.path.join(td, "UT.sym")).read() if rc == 0 else ""
        check("the .sym is format 5", sym.startswith("PCSYM;5"), sym[:20])
        check("the .sym records TOOL and PRODOS",
              re.search(r"^TOOL;Beep2;\$3803$", sym, re.M) is not None and
              re.search(r"^PRODOS;Prefs;\$200F$", sym, re.M) is not None, sym)

        rc, out = pc(td, "P.p", "P.s")
        check("the program compiles", rc == 0, out[-300:])
        s = open(os.path.join(td, "P.s")).read() if rc == 0 else ""
        tool, gsos, jsl = calls_ok(s)
        check("through uses: TOOL is LDX #$3803 / JSL $E10000", tool, s[-600:])
        check("through uses: PRODOS is JSL $E100A8 / DC I2'$200F'", gsos, s[-600:])
        check("through uses: no JSL to Beep2 or Prefs", not jsl, s[-600:])

        if ASM and LNK and os.path.exists(ASM) and os.path.exists(LNK) and rc == 0:
            objs = []
            for n in ("UT", "P"):
                r = subprocess.run([ASM, os.path.join(td, n + ".s"), "-o", os.path.join(td, n + ".obj")],
                                   capture_output=True, text=True)
                check(f"{n}.s assembles", r.returncode == 0, (r.stdout + r.stderr)[-300:])
                objs.append(os.path.join(td, n + ".obj"))
            r = subprocess.run([LNK, objs[1], objs[0], "-o", os.path.join(td, "p.out")],
                               capture_output=True, text=True)
            err = r.stdout + r.stderr
            check("the program and unit link, neither name undefined",
                  r.returncode == 0 and "Beep2" not in err and "Prefs" not in err, err[-300:])

        # An older .sym (format 4) would compile these as JSLs again: refused.
        p = os.path.join(td, "UT.sym")
        if os.path.exists(p):
            body = open(p).read()
            open(p, "w", newline="\n").write(re.sub(r"^PCSYM;\d+", "PCSYM;4", body))
            rc, out = pc(td, "P.p", "P2.s")
            check("a format-4 .sym is refused, naming the rebuild",
                  rc != 0 and "format 4" in out and "rebuild unit 'UT'" in out, out[-300:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
