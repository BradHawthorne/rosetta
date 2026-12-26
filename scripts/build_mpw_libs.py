#!/usr/bin/env python3
"""Build the owned MPW IIGS runtime libraries, PLib and CLib.  Ledger R-mpw-libs.

The GS/OS 6.0.1 C and Pascal makefiles link MPW's libraries by name:
`-lib "{PIIGSLibraries}PLib"` (SetStart, GSCalc, FindFileGS, Teach) and
`-lib "{CIIGSLibrary}CLib"` (FolderPriv, Logon), the same files also named as
inputs with a segment list (`"{CIIGSLibrary}Clib"(@main,@~globals,@~arrays)`).
Owner decision 9 replaces them with ONE owned runtime, extended from the
assembly modules, shared by C and Pascal.  This writes that runtime twice,
under both names, as a MakeLibIIGS library (Apple's LIBDICT, written by
mpwmake's own _make_library, GSOS61-79): the compiled runtime (rt.omf: the
~helpers cciigs and pciigs call) and _toolErr's storage (mpw_toolerr.omf).
A link pulls only the members it needs.

Ledger R-pstart.  Teach links `"{PIIGSLibraries}"PStart.obj` first, MPW Pascal's startup object.
The owned startup is crt0 (stdlib/runtime/crt0.s: MMStartUp, a 256-byte direct page from
NewHandle, SANEStartUp, `JSL main`, SANEShutDown, QuitGS; SysFailMgr if the page cannot be had),
the one startup cciigs and pciigs programs already share; it is written here as PStart.obj too.
Apple's PStart (Teach's `main` segment, read for diagnosis) also keeps the user ID and the
command-line pointer in its globals and reports a failed start with ErrWriteLine when run from a
shell; nothing in the corpus reads those, so the owned startup does not copy them.

usage: build_mpw_libs.py OUT_DIR RT_OMF TOOLERR_OMF CRT0_OMF
"""
from __future__ import annotations

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import mpwmake  # noqa: E402

NAMES = ("PLib", "CLib")


def load_into_main(obj: bytes) -> bytes:
    """Ledger R-lib-main: every segment's 10-byte LOADNAME (at DISPNAME, header offset $28) set
    to `main`.  The runtime is assembled ORCA style, each START naming its own load segment, and
    MPW LinkIIGS makes one load segment per LOADNAME (linkiigs --loadname-segments, LNK-38): GSCalc
    linked to 19 load segments (~FDIV, Str2Num, ~CMP32, ...) where Apple's CALCULATOR, linked
    with MPW's PLib, has its library code inside `main`, the segment PascalIIgs and CIIgs code
    is loaded into."""
    out, p = bytearray(obj), 0
    while p + 0x2C <= len(out):
        size = int.from_bytes(out[p:p + 4], "little")
        if size <= 0:
            break
        disp = int.from_bytes(out[p + 0x28:p + 0x2A], "little")
        out[p + disp:p + disp + 10] = b"main".ljust(10)
        p += size
    return bytes(out)


def main() -> int:
    if len(sys.argv) != 5:
        print(__doc__)
        return 2
    out_dir, rt, toolerr, crt0 = sys.argv[1:]
    members = [rt, toolerr]
    library = mpwmake._make_library(members, [load_into_main(open(m, "rb").read()) for m in members])
    os.makedirs(out_dir, exist_ok=True)
    for name in NAMES:
        with open(os.path.join(out_dir, name), "wb") as f:
            f.write(library)
    with open(crt0, "rb") as f:
        startup = f.read()
    with open(os.path.join(out_dir, "PStart.obj"), "wb") as f:
        f.write(startup)
    print(f"build_mpw_libs: {', '.join(NAMES)} ({len(library)} bytes), PStart.obj -> {out_dir}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
