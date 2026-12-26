#!/usr/bin/env python3
"""GS/OS FSTSpecific ($2033) in the fact base.  Ledger C-fstspecific.

FolderPriv (decision 9's C control panel) asks the AppleShare FST about privileges with
`FSTSpecific(&privParms)`, MPW IIGS C's spelling, which its <GSOS.h> declared; the call is
GS/OS class 1 $2033 (A.U.G/CtlPanel/LogonCDEV/GSOS.c: `#define FSTSpecific(pBlockPtr)
SysCall(pBlockPtr,0x2033)`; AppleShare.aii: `dc.w $2033 ; FST specific`).  data/sigdb.tsv
listed $2032 and $2034 but not $2033, so cciigs compiled the call as `JSL FSTSpecific` and
FolderPriv's link reported FSTSpecific undefined.

Checks:
  - the owned <GSOS.h> declares FSTSpecificGS (ORCA/C's spelling) and FSTSpecific (MPW's);
  - FolderPriv's form and the ORCA spelling each compile to the class-1 dispatch,
    `JSL $E100A8` with selector $2033, and neither leaves a `JSL FSTSpecific`.
"""
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
HDR = os.path.join(ROOT, "apps", "cciigs", "include", "orca", "GSOS.h")
failures = []


def check(label, ok, detail=""):
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + ("" if ok else f"   {detail}"))
    if not ok:
        failures.append(label)


SRC = """#include <Types.h>
#include <GSOS.h>
struct { Word pCount; Word fileSysID; Word commandNum; } privParms;
Word r2;
void probe(void) {
    FSTSpecific(&privParms);
    r2 = FSTSpecificGS(&privParms);
}
"""


def main():
    cc = os.environ.get("CCIIGS_BIN") or (sys.argv[1] if len(sys.argv) > 1 else "")
    if not cc or not os.path.exists(cc):
        print("cciigs not given")
        return 77
    hdr = open(HDR, encoding="utf-8").read()
    for name in ("FSTSpecificGS", "FSTSpecific"):
        check(f"<GSOS.h> declares {name}", f" {name}(void *);" in hdr,
              [ln for ln in hdr.splitlines() if "FSTSpec" in ln])
    with tempfile.TemporaryDirectory() as td:
        c = os.path.join(td, "fp.c")
        s = os.path.join(td, "fp.s")
        open(c, "w", encoding="ascii", newline="\n").write(SRC)
        r = subprocess.run([cc, "-I", os.path.join(ROOT, "apps", "cciigs", "include", "orca"),
                            "-o", s, c], capture_output=True, text=True)
        check("FolderPriv's FSTSpecific form compiles", r.returncode == 0, (r.stdout + r.stderr)[-300:])
        if r.returncode == 0:
            asm = [ln.split(";")[0].strip() for ln in open(s, encoding="utf-8")]
            calls = [i for i, ln in enumerate(asm) if ln.replace(" ", "").upper() == "JSL$E100A8"]
            sels = [asm[i + 1] for i in calls if i + 1 < len(asm)]
            check("both calls are class-1 dispatches with selector $2033",
                  len(calls) == 2 and all("2033" in x for x in sels), sels)
            check("no JSL to a routine named FSTSpecific",
                  not any(ln.upper().startswith("JSL FSTSPECIFIC") for ln in asm),
                  [ln for ln in asm if "FSTSpec" in ln])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
