#!/usr/bin/env python3
"""corpus_location.makefile_defines passes the makefiles' DebugSymbols=0.  Ledger GSOS61-69.

A.U.G/CtlPanel/AppleShareCDEV/MakeFile assembles each source with
`AsmIIGS -d DebugSymbols=0{ASCDEVSymFlag}` ({ASCDEVSymFlag} is empty unless a
developer sets it to 1), and A.U.G/Finder/EasyMount/EasyMount.make with
`asmiigs {Default}.aii -o {Default}.aii.obj -d DebugSymbols=0`.  Apple's
procname/name macros (M16.Debug, in A.U.G/Finder/all.macros) emit a debugger
name block -- BRL, $7771, the name -- only `if DebugSymbols<>0`; Apple's
shipped AppleShare CDEV holds none.  The define table had no entry for these
six files, so the corpus sweeps assembled them with DebugSymbols undefined.

Ledger GSOS61-80.  The GS.OS FST makefiles (MakeFiles/Make.DOS3.3.FST, make.pascal.fst,
make.hfs.fst, make.pro.fst) set `AOPTIONS = -D DEBUGSYMBOLS=0` and pass {AOptions} on each
AsmIIGS line; the sources include 'm16.debug' and use PROCNAME.  With Apple's M16.Debug in
the stand-in {AIIGSIncludes}, an undefined DebugSymbols gave the DOS3.3 and Pascal FST
objects name blocks (+631, +1335 bytes) that Apple's shipped FSTs do not hold.

Ledger GSOS61-81.  A.U.G/Finder/Finder.make:29 `AOPTIONS = -D DEBUGSYMBOLS=0 -D
AllowServerCopies=0 -D AllowSmartDesktop=0` for the 22 sources it assembles (`icons.obj` is
built from icons2.aii), and GSToolbox/TextEdit/MakeFile:74-78, whose `.aii.obj` rule does
`Set DebugSymbols 0` and passes ``-d DebugSymbols=`if {DebugSymbols};echo '1';else;echo
'0';end` `` for the 19 ToolObjects.  Both trees use PROCNAME and test the flags in `if`.

Checks:
  - makefile_defines gives each source its makefile's defines;
  - (GS/OS tree present) each makefile line that assembles a source passes them.
"""
from __future__ import annotations

import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import corpus_location  # noqa: E402

DS0 = ["-D", "DebugSymbols=0"]
FINDER = ["-D", "DEBUGSYMBOLS=0", "-D", "AllowServerCopies=0", "-D", "AllowSmartDesktop=0"]

FILES = {
    "A.U.G/CtlPanel/AppleShareCDEV/AppleShare.aii": ("A.U.G/CtlPanel/AppleShareCDEV/MakeFile", DS0),
    "A.U.G/CtlPanel/AppleShareCDEV/AutoLogon.aii": ("A.U.G/CtlPanel/AppleShareCDEV/MakeFile", DS0),
    "A.U.G/CtlPanel/AppleShareCDEV/globals.aii": ("A.U.G/CtlPanel/AppleShareCDEV/MakeFile", DS0),
    "A.U.G/CtlPanel/AppleShareCDEV/DES.aii": ("A.U.G/CtlPanel/AppleShareCDEV/MakeFile", DS0),
    "A.U.G/Finder/EasyMount/EasyMount.aii": ("A.U.G/Finder/EasyMount/EasyMount.make", DS0),
    "A.U.G/Finder/EasyMount/DES.aii": ("A.U.G/Finder/EasyMount/EasyMount.make", DS0),
    "GS.OS/FSTs/DOS3.3/DOS3.3.FST": ("GS.OS/MakeFiles/Make.DOS3.3.FST", DS0),
    "GS.OS/FSTs/Pascal/pascal.fst.aii": ("GS.OS/MakeFiles/make.pascal.fst", DS0),
    "GS.OS/FSTs/HFS/hfs.fst.main": ("GS.OS/MakeFiles/make.hfs.fst", DS0),
    "GS.OS/FSTs/HFS/hfs.fst.btree": ("GS.OS/MakeFiles/make.hfs.fst", DS0),
    "GS.OS/FSTs/ProDOS/ProDOS.FST": ("GS.OS/MakeFiles/make.pro.fst", DS0),
}
for _f in ("Main.aii", "request.aii", "icons2.aii", "menu.aii", "drives.aii", "util.aii",
           "data.aii", "Misc.aii", "verify.aii", "match.aii", "GetInfo.aii", "common.aii",
           "alert.aii", "buffers.aii", "GSOS.aii", "Utility.aii", "File.aii", "fififitwo.aii",
           "Strings.aii", "Help.aii", "fififione.aii", "About.aii"):
    FILES["A.U.G/Finder/" + _f] = ("A.U.G/Finder/Finder.make", FINDER)
for _f in ("highlevel", "block", "defproc", "draw", "entry", "fastdraw", "format", "idle", "key",
           "measure", "memory", "record", "scrap", "scroll", "selection", "super", "text",
           "width", "wrap"):
    FILES["GSToolbox/TextEdit/" + _f + ".aii"] = ("GSToolbox/TextEdit/MakeFile", DS0)

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def passes(text: str, line: str, args: list[str]) -> bool:
    """Does this AsmIIGS line pass every `-D name=value` of args?"""
    aopt = re.search(r"^AOPTIONS\s*=(.*)$", text, re.I | re.M)
    for name_value in args[1::2]:
        name, value = name_value.split("=")
        direct = rf"-d\s+{name}={value}\b"
        if re.search(direct, line, re.I):
            continue
        if aopt and re.search(r"\{AOptions\}", line, re.I) and re.search(direct, aopt.group(1), re.I):
            continue
        # TextEdit: ``-d DebugSymbols=`if {DebugSymbols};echo '1';else;echo '0';end` ``
        # after `Set DebugSymbols 0`.
        if (re.search(rf"-d\s+{name}=`if\s+\{{{name}\}};echo\s+'1';else;echo\s+'0';end`", line, re.I)
                and value == "0" and re.search(rf"^\s*Set\s+{name}\s+0\s*$", text, re.I | re.M)):
            continue
        return False
    return True


def main() -> int:
    root = corpus_location.find_corpus() or corpus_location.default_path()
    for rel, (_, want) in FILES.items():
        got = corpus_location.makefile_defines(os.path.join(root, *rel.split("/")))
        check(f"{rel}: {' '.join(want[1::2])}", got == want, got)
    if corpus_location.find_corpus():
        by_make: dict[str, list[str]] = {}
        for rel, (mk, want) in FILES.items():
            by_make.setdefault(mk, want)
        for mk, want in sorted(by_make.items()):
            text = open(os.path.join(root, *mk.split("/")), "rb").read().decode("mac_roman")
            text = text.replace("\r", "\n")
            lines = [l for l in text.split("\n")
                     if re.search(r"\basmiigs\b", l, re.I) and not l.lstrip().startswith("#")
                     and not l.lstrip().lower().startswith("echo")
                     and re.search(r"\.aii\b|\{Default\}|\.fst\b|\.FST\b|\.main\b|\.btree\b", l, re.I)]
            ok = bool(lines) and all(passes(text, l, want) for l in lines)
            check(f"{mk}: every AsmIIGS line passes {' '.join(want[1::2])}", ok, len(lines))
    else:
        print("  SKIP  makefile text (GS/OS tree absent)")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
