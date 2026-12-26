#!/usr/bin/env python3
"""`--interface-unit`: APW interface-only units compile to a .sym (missing-library audit).

Apple's APW Pascal interfaces (PIIGSIncludes/Memory.p, QuickDraw.p, ...; found
byte-identical on the APDA "APW IIgs Interfaces" disk) are

        UNIT MEMORY;  INTERFACE  USES TYPES,MISCTOOL;  ...
        PROCEDURE BlockMove(srcPtr:Ptr; dstPtr:Ptr; count:Longint);
        ...
        IMPLEMENTATION
        END.

Every routine is declared and none has a body: the code lives in the tool set
or a library and is bound at link time.  pciigs refuses such a unit ("interface
procedure has no implementation") -- correct for a user's own unit, and pinned
by test_e2e 194 -- so the 54 Pascal sources that `uses Types, Memory,
QuickDraw ...` could never get the `.sym` they need.

`--interface-unit` declares that the unit is an interface to external routines:
the "has no implementation" check is skipped and the declarations are written
to the .sym.  Without the flag the check is unchanged (asserted), and the flag
does not hide a real error elsewhere in the unit.
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile

PC = os.environ.get("PCIIGS_BIN")

UNIT = """unit Ifc;
interface
const kMax = 7;
type Ptr = ^integer;
procedure DoStuff(count : integer);
function Twice(x : integer) : integer;
implementation
end.
"""


def main() -> int:
    if not PC or not os.path.exists(PC):
        print("SKIP: PCIIGS_BIN not set or missing")
        return 77
    fails = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label, ("   " + detail) if detail else ""))
        if not ok:
            fails.append(label)

    with tempfile.TemporaryDirectory() as td:
        def run(args, src_name, src):
            p = os.path.join(td, src_name)
            with open(p, "w", newline="\n") as fh:
                fh.write(src)
            return subprocess.run([PC] + args + [p], capture_output=True, text=True, cwd=td)

        r = run(["-o", os.path.join(td, "ifc.s")], "Ifc.pas", UNIT)
        check("without the flag an unimplemented interface routine is still an error",
              r.returncode != 0 and "no implementation" in (r.stdout + r.stderr),
              "rc=%d" % r.returncode)

        r = run(["--interface-unit", "-o", os.path.join(td, "ifc.s")], "Ifc.pas", UNIT)
        sym = os.path.join(td, "Ifc.sym")
        symtxt = open(sym).read() if os.path.exists(sym) else ""
        check("with --interface-unit the unit compiles",
              r.returncode == 0, "rc=%d %s" % (r.returncode, (r.stdout + r.stderr).strip()[-80:]))
        check("  ...and the .sym carries the routines and the constant",
              "DoStuff" in symtxt and "Twice" in symtxt and "kMax" in symtxt,
              "sym=%d bytes" % len(symtxt))

        # a program that uses the unit compiles against that .sym
        prog = ("program P;\nuses Ifc;\nvar n : integer;\n"
                "begin n := Twice(kMax); DoStuff(n) end.\n")
        r = run(["-I", td, "-o", os.path.join(td, "p.s")], "P.pas", prog)
        asm = open(os.path.join(td, "p.s")).read() if os.path.exists(os.path.join(td, "p.s")) else ""
        check("a program that `uses Ifc` compiles and calls the external routines",
              r.returncode == 0 and "Twice" in asm and "DoStuff" in asm,
              "rc=%d %s" % (r.returncode, (r.stdout + r.stderr).strip()[-80:]))

        # the flag does not hide an unrelated error in the unit
        bad = UNIT.replace("const kMax = 7;", "var v : Poitn;")
        r = run(["--interface-unit", "-o", os.path.join(td, "bad.s")], "Ifc.pas", bad)
        check("--interface-unit still reports an unknown type in the unit",
              r.returncode != 0 and "Poitn" in (r.stdout + r.stderr),
              "rc=%d" % r.returncode)

    print()
    if fails:
        print("FAIL: pciigs_interface_unit - %d: %s" % (len(fails), fails))
        return 1
    print("PASS: pciigs_interface_unit")
    return 0


if __name__ == "__main__":
    sys.exit(main())