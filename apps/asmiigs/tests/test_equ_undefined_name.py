#!/usr/bin/env python3
"""An EQU whose operand names an undefined symbol is reported, not silently 0.  Ledger ASM-134.

`X equ NoSuchName+1` assembled with no diagnostic and X = 1: the evaluator reads an unknown
name as 0, and the EQU took the value.  `--strict-symbols`, whose help promises an error on
unresolved expressions, accepted it too.  MPW AsmIIGS reports an undefined symbol.  Seen in
the wild: the gsos601 session's UTF-8 ProDOS.FST (ASM-133) built `dirEntry_clean equ
≈dirEntry_dirty` as 0 with no message, and GS.OS/NetBoot/IIeBlocks/reloc.aii, whose
`TotalSize equ P8Size+LogonSize` needs `-d P8Size=... -d LogonSize=...` (NetBoot/Makefile
computes them from file sizes), assembled CLEAN without them.  Measured over the corpus
(ASM_EQU_DBG): 89 final-pass EQU sites name an undefined symbol, in 39 files, 38 of them
include fragments assembled on their own; reloc.aii is the only root module.

Checks:
  - `X equ NoSuchName+1`: a warning naming NoSuchName and X; the object is still written
    and unchanged (X = 1, as before);
  - with --strict-symbols the same source fails, naming NoSuchName;
  - an EQU on an IMPORTed name (an external base, ASM-70) and on an EQU defined later
    give no such diagnostic;
  - `-d P8Size=16509 -d LogonSize=17744` on the reloc.aii pattern: no diagnostic.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

UNDEF = ("X\t\tequ\tNoSuchName+1\n"
         "\t\tMACHINE\tM65816\n\t\tLONGA\tON\n"
         "Code\t\tPROC\n\t\tlda\t#X\n\t\tENDP\n\t\tEND\n")
FINE = ("\t\tIMPORT\tFar\n"
        "Y\t\tequ\tFar+4\n"
        "Z\t\tequ\tLater+1\n"
        "Later\t\tequ\t5\n"
        "\t\tMACHINE\tM65816\n\t\tLONGA\tON\n"
        "Code\t\tPROC\n\t\tlda\t#Z\n\t\tjsl\tY\n\t\tENDP\n\t\tEND\n")
RELOC = ("TotalSize\tequ\tP8Size+LogonSize\n"
         "\t\tMACHINE\tM65816\n\t\tLONGA\tON\n"
         "Code\t\tPROC\n\t\tlda\t#TotalSize\n\t\tENDP\n\t\tEND\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    asm = os.path.abspath(a.asmiigs)
    with tempfile.TemporaryDirectory(prefix="asm-equ-undef-") as tmp:
        def run(name, src, *flags):
            path = os.path.join(tmp, name + ".aii")
            obj = os.path.join(tmp, name + ".obj")
            with open(path, "w", encoding="ascii", newline="\n") as f:
                f.write(src)
            if os.path.exists(obj):
                os.remove(obj)
            r = subprocess.run([asm, *flags, path, "-o", obj], capture_output=True, text=True)
            data = open(obj, "rb").read() if os.path.isfile(obj) else b""
            return r.returncode, r.stdout + r.stderr, data

        rc, out, data = run("undef", UNDEF)
        diag = [l for l in out.splitlines() if "NoSuchName" in l]
        check("X equ NoSuchName+1: a warning naming NoSuchName and X",
              rc == 0 and any("warning" in l.lower() and "X" in l for l in diag), out.strip()[-200:])
        check("X equ NoSuchName+1: the object is unchanged (lda #1)",
              data.endswith(bytes.fromhex("a90100") + b"\x00"), data[-6:].hex())
        rc, out, data = run("undef_strict", UNDEF, "--strict-symbols")
        check("--strict-symbols: the same source fails, naming NoSuchName",
              rc != 0 and "NoSuchName" in out, out.strip()[-200:])
        rc, out, data = run("fine", FINE)
        check("IMPORTed base and forward label: no undefined-name diagnostic",
              rc == 0 and "Far" not in out.replace("External reference", "") and "Later" not in out,
              out.strip()[-200:])
        rc, out, data = run("reloc", RELOC, "-D", "P8Size=16509", "-D", "LogonSize=17744")
        check("reloc.aii pattern with -D P8Size/LogonSize: no diagnostic",
              rc == 0 and "P8Size" not in out and "LogonSize" not in out, out.strip()[-200:])
        rc, out, data = run("reloc_bare", RELOC)
        check("reloc.aii pattern without -D: a warning naming P8Size",
              rc == 0 and "P8Size" in out, out.strip()[-200:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
