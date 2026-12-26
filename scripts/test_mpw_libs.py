#!/usr/bin/env python3
"""The owned PLib and CLib resolve what MPW C and Pascal programs link against.  Ledger R-mpw-libs.

Past M-link-opts and PC-sym-tool, the six GS/OS 6.0.1 C/Pascal makefiles stopped at MPW's
libraries: `-lib "{PIIGSLibraries}PLib"`, `"{PIIGSLibraries}PLib"(@main,@PLib,@~globals)`
(SetStart), `"{CIIGSLibrary}"CLib(@main)` with `-lib "{CIIGSLibrary}"CLib` (Logon).  FindFileGS's
objects named pciigs's helpers (~STRASSIGN, ~CMP32, ...) and `_ToolErr`.

Checks:
  - build_mpw_libs.py wrote PLib and CLib, the same library, a LIBDICT naming _TOOLERR and
    the runtime helpers;
  - a Pascal program that uses Types, assigns a string and reads _toolErr links through mpwmake
    with `-lib "{PIIGSLibraries}PLib"`, with SetStart's `PLib(@main,@PLib,@~globals)` form and
    with Logon's `CLib(@main)` + `-lib CLib` form;
  - without the library the same link fails, naming ~STRASSIGN and _toolErr (the control);
  - R-pstart: PStart.obj exists and Teach's form, `"{PIIGSLibraries}"PStart.obj` first and
    `-lib "{PIIGSLibraries}"plib`, links with the startup first in the load file.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

PROG = """program P;
uses Types;
var s: string[20];
begin
  s := 'HI';
  if _toolErr <> 0 then s := 'NO'
end.
"""

failures: list[str] = []


def segments(data: bytes) -> list[tuple[str, str]]:
    """(LOADNAME, SEGNAME) of each OMF v2 segment in a file (BYTECNT at 0, LABLEN at $13,
    DISPNAME at $28: LOADNAME's 10 bytes, then SEGNAME)."""
    out, p = [], 0
    while p + 0x2C <= len(data):
        size = int.from_bytes(data[p:p + 4], "little")
        if size <= 0:
            break
        lablen, disp = data[p + 0x13], int.from_bytes(data[p + 0x28:p + 0x2A], "little")
        load = data[p + disp:p + disp + 10].decode("latin-1").rstrip(" \0")
        q = p + disp + 10
        n = lablen or data[q]
        name = data[q + (0 if lablen else 1):q + (0 if lablen else 1) + n].decode("latin-1").rstrip(" \0")
        out.append((load, name))
        p += size
    return out


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + ("" if ok else f"   {detail}"))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    for flag in ("--mpwmake", "--asmiigs", "--linkiigs", "--pciigs", "--libdir"):
        ap.add_argument(flag, type=Path, required=True)
    a = ap.parse_args()
    plib, clib = a.libdir / "PLib", a.libdir / "CLib"
    check("PLib and CLib exist", plib.is_file() and clib.is_file(), str(a.libdir))
    if not (plib.is_file() and clib.is_file()):
        print(f"\n{len(failures)} failure(s)")
        return 1
    pstart = a.libdir / "PStart.obj"
    check("PStart.obj exists (Teach's startup, R-pstart)", pstart.is_file())
    data = plib.read_bytes()
    check("PLib and CLib are the same library (one runtime, decision 9)", data == clib.read_bytes())
    for name in (b"_TOOLERR", b"~STRASSIGN", b"~CMP32", b"~MUL16", b"~SCMP"):
        check(f"the LIBDICT names {name.decode()}", name in data)
    # Ledger R-lib-main.  MPW LinkIIGS makes one load segment per LOADNAME (LNK-38), and the
    # runtime's ORCA objects name each routine its own LOADNAME, so GSCalc linked to 19 load
    # segments (~FDIV, Str2Num, ~CMP32, ...) where Apple's CALCULATOR has its library code in
    # `main`.  Every member segment (after the LIBDICT) is loaded into `main`.
    members = segments(data)[1:]
    off = [f"{n}:{ld}" for ld, n in members if ld != "main"]
    check(f"every library member's LOADNAME is main ({len(members)} segments)",
          bool(members) and not off, str(off[:8]))

    lib = str(a.libdir.resolve()) + "/"
    links = {
        "lib": '    LinkIIGS P.p.obj -lib "{PIIGSLibraries}PLib" -o p1',
        "setstart": '    LinkIIGS P.p.obj "{PIIGSLibraries}PLib"(@main,@PLib,@~globals) '
                    '-lib "{PIIGSLibraries}PLib" -o p2',
        "logon": '    LinkIIGS P.p.obj "{CIIGSLibrary}"CLib(@main) -lib "{CIIGSLibrary}"CLib -o p3',
        "none": "    LinkIIGS P.p.obj -o p4",
        # Teach: `"{PIIGSLibraries}"PStart.obj` first, then the program, then -lib plib.
        "pstart": '    LinkIIGS "{PIIGSLibraries}"PStart.obj P.p.obj -lib "{PIIGSLibraries}"plib -o p5',
    }
    with tempfile.TemporaryDirectory(prefix="mpwlibs-") as tmp:
        cwd = Path(tmp)
        (cwd / "P.p").write_text(PROG, encoding="ascii", newline="\n")
        for key, recipe in links.items():
            mk = f"{key} ƒ P.p.obj\n{recipe}\nP.p.obj ƒ P.p\n    PascalIIGS P.p\n"
            (cwd / "Makefile").write_text(mk, encoding="utf-8", newline="\n")
            r = subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                                "--target", key, "--root", str(cwd),
                                "--asmiigs", str(a.asmiigs.resolve()), "--linkiigs", str(a.linkiigs.resolve()),
                                "--pciigs", str(a.pciigs.resolve()),
                                "--var", "PIIGSLibraries=" + lib, "--var", "CIIGSLibrary=" + lib],
                               cwd=cwd, capture_output=True, text=True, timeout=120)
            out = (r.stdout + r.stderr).strip()
            if key == "none":
                check("control: without the library the link fails on ~STRASSIGN and _toolErr",
                      r.returncode != 0 and "~STRASSIGN" in out and "_toolErr".lower() in out.lower(),
                      out[-300:])
            else:
                check(f"links with the library ({key}: {recipe.strip()})", r.returncode == 0, out[-400:])
            if key == "lib" and r.returncode == 0:
                names = sorted({n for _ld, n in segments((cwd / "p1").read_bytes())})
                check("the runtime it pulls in is in the program's main load segment (R-lib-main)",
                      set(names) <= {"~ExpressLoad", "main"}, str(names))
            if key == "pstart" and r.returncode == 0:
                # The startup is the first segment and calls the program's `main`: the load file's
                # first code begins with crt0's CLC / XCE (native mode), not the program's code.
                img = (cwd / "p5").read_bytes()
                start = img.find(bytes([0x18, 0xFB]))          # CLC / XCE
                prog = img.find(bytes([0x3B, 0x38, 0xE9]))     # main's TSC / SEC / SBC #
                check("PStart's startup code comes before the program's main in the load file",
                      0 <= start and (prog < 0 or start < prog), f"startup at {start}, main at {prog}")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
