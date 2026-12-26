#!/usr/bin/env python3
"""MPW C's SaveDB and RestoreDB in the owned runtime.  Ledger R-savedb.

FolderPriv and Logon (decision 9's C control panels) declare `extern unsigned SaveDB();` and
`extern void RestoreDB();` and bracket their work with `oldDBR = SaveDB(); ... RestoreDB(oldDBR);`:
a CDEV is called with the Control Panel's data bank, so it sets its own.  MPW's CLib defined
them; the owned runtime did not, and both links reported SaveDB and RestoreDB undefined.

What they do is Apple's own code (ToolBoxMisc/Teach/MacRez.asm, the Pascal versions Teach
links): SaveDB "sets the data bank register to point to the ~globals data segment" and returns
the current one "in the high byte"; RestoreDB "sets the data bank register to the value of the
number passed.  The number is in the high byte."  The owned pair has C's ABI, as FolderPriv calls
them (result in A, the caller removes RestoreDB's argument word), and sets the data bank to the
program's: since R-lib-main the runtime loads into `main` with the program's data, so that is
the bank SaveDB's own code runs in.

Cases (at -O0 and -O2):
  - assembly loaded at $01/2000: with DBR = $05, SaveDB returns $0500 and leaves DBR = $01;
    RestoreDB($0700) leaves DBR = $07; the stack is where it started (Y holds the entry S);
  - C in FolderPriv's form: `oldDBR = SaveDB(); ... RestoreDB(oldDBR);` links and returns with
    the stack balanced (a guard and a later write).
"""
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

ASM = """        LONGA ON
        LONGI ON
main    START
        IMPORT SaveDB
        IMPORT RestoreDB
        TSC
        TAY
        PEA $0505
        PLB
        PLB
        JSL SaveDB
        STA >$020000
        PHB
        PHB
        PLA
        AND #$00FF
        STA >$020002
        PEA $0700
        JSL RestoreDB
        PLA
        PHB
        PHB
        PLA
        AND #$00FF
        STA >$020004
        PHK
        PLB
        TSC
        PHY
        SEC
        SBC 1,S
        PLY
        STA >$020006
        RTL
        END
"""

C_SRC = """extern unsigned SaveDB();
extern void RestoreDB();
unsigned long *const o = (unsigned long *)0x14000;
unsigned work;
void main(void) {
  unsigned guard = 0x1234;
  unsigned oldDBR;
  oldDBR = SaveDB();
  work = 7;
  RestoreDB(oldDBR);
  o[0] = work;
  o[1] = guard;
}
"""

CASES = [
    {"name": "savedb_restoredb_asm", "lang": "asm", "runtime": True, "load": 0x12000,
     "src": ASM,
     "asserts": [(0x20000, 16, 0x0500), (0x20002, 16, 0x01), (0x20004, 16, 0x07), (0x20006, 16, 0)]},
    {"name": "savedb_restoredb_c_folderpriv_form", "lang": "c", "runtime": True, "load": 0x2000,
     "src": C_SRC,
     "asserts": [(0x14000, 32, 7), (0x14004, 32, 0x1234)]},
]


def main():
    for flag in ("--cc", "--as", "--ln", "--sim", "--rt"):
        if flag not in sys.argv:
            print("ERROR: required tool/runtime argument missing: " + flag)
            return 2
    runtime = vh._explicit("--rt")
    vh._runtime_obj = lambda tmp: (runtime, None)
    failures = 0
    for opt in ("-O0", "-O2"):
        for item in CASES:
            ok, log = vh.run_case(item, opt=opt if item["lang"] == "c" else None)
            if ok is None:
                print(log)
                return 77
            print(f"{'PASS' if ok else 'FAIL'} {opt} {item['name']}")
            if not ok:
                failures += 1
                print(log)
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
