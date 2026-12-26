#!/usr/bin/env python3
"""ORCA/M quoted macro arguments.  Ledger ASM-205.

Asm65816 2.1.0 FMcro.asm EN7-EN15 read each actual parameter of a macro call
with STEVL -> STEV -> FSntx.asm SWORD2: a parameter that starts with ' or "
(SQUOT) is stored without its enclosing quotes, a doubled quote inside it
standing for one (W4-W6); a quote that does not start the parameter is kept
(WD1-WD6).  The Assembler Reference p. 344 expansion shows it:
`msg dw 'Hello, world.'` -> `dc c"Hello, world."`.

asmiigs applied that only under --dialect-orca, so in an ORCA file
`DW 'text'` stored the quote characters and Asm.mac PRINT's `DC C'&CHRS'`
became `DC C''text''`, which generates no bytes: every PRINT message in
ORCA's own assembler was missing, rc 0.  Silent wrong code: bytes compared.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

MACROS = ("         macro\n&lab     dw &str\n&lab     dc i1'l:~&syscnt'\n"
          "~&syscnt dc c\"&str\"\n         mend\n"
          "         MACRO\n&LAB     PRINT &CHRS\n&LAB     DC I1'L:SYSL&SYSCNT'\n"
          "SYSL&SYSCNT DC C'&CHRS'\n         MEND\n"
          "         macro\n&lab     imm &v\n&lab     lda &v\n         mend\n"
          "         macro\n&lab     two &x,&y\n&lab     dc c'&x'\n         dc c'&y'\n         mend\n")

CASES = [
    ("p. 344: dw 'Hello, world.' stores the text, not its quotes",
     "         dw 'Hello, world.'\n", "0D" + b"Hello, world.".hex().upper()),
    ("Asm.mac PRINT form: a doubled quote stands for one",
     "         print 'It''s'\n", "04" "49742773"),
    ("a double-quoted parameter is decoded the same way",
     "         dw \"ab\"\n", "02" "6162"),
    ("a quote that does not start the parameter is kept (#'A')",
     "         imm #'A'\n", "A94100"),
    ("a comma inside a quoted parameter does not split it",
     "         two 'a,b',c\n", "612C62" "63"),
]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    asm = os.path.abspath(ap.parse_args().asmiigs)
    fails = []
    for name, call, want in CASES:
        src = MACROS + "main     start\n" + call + "         end\n"
        with tempfile.TemporaryDirectory(prefix="asm205_") as td:
            path = os.path.join(td, "m.asm")
            with open(path, "w", newline="\n") as fh:
                fh.write(src)
            out = path + ".bin"
            r = subprocess.run([asm, "--format", "bin", path, "-o", out], capture_output=True,
                               text=True, timeout=120, errors="replace", cwd=td)
            o = r.stdout + r.stderr
            got = open(out, "rb").read().hex().upper() if os.path.isfile(out) else None
            bad = []
            if got != want:
                bad.append("bytes %s, want %s" % (got, want))
            if r.returncode != 0:
                bad.append("rc %d, want 0" % r.returncode)
            if "warning" in o.lower():
                bad.append("unexpected warning")
            if bad:
                fails.append("%s: %s\n      output: %s" % (name, "; ".join(bad), o.strip()[-400:]))
            else:
                print("  PASS  " + name)
    for f in fails:
        print("FAIL: " + f)
    if fails:
        return 1
    print("PASS: ORCA/M quoted macro arguments follow SWORD2 / p. 344 (bytes checked)")
    return 0


if __name__ == "__main__":
    sys.exit(main())