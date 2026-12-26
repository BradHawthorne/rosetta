#!/usr/bin/env python3
"""The built-in PROCNAME means what Apple's procname macro means.  Ledger ASM-136.

MPW AsmIIGS has no PROCNAME directive: Apple's M16.Debug (Dave Lyons, 2 Dec 1990) defines
the macro, `&lab procname &x` -> `&lab proc &x` (plus a $7771 name block when DebugSymbols
<> 0).  A plain PROC is a private module, KIND bit $4000 and a private GLOBAL (ASM-77).
asmiigs's built-in PROCNAME, used when no macro defines it, kept a public meaning, so a
plain `name PROCNAME` gave a public module where Apple's macro gives a private one.
Measured over the corpus (a trace on the built-in path): only A.U.G/Finder/icons2.aii
reaches it, at `findOwnerIc PROCNAME EXPORT` and `openIcon PROCNAME EXPORT`, which are
public either way; so no corpus output moves.

Checks (each object equal byte for byte):
  - `main PROCNAME` and `main PROC`;
  - `main PROCNAME EXPORT` and `main PROC EXPORT`;
  - `main PROCNAME` and the same source with Apple's macro defined (DebugSymbols 0).
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

BODY = ("\t\tMACHINE\tM65816\nmain\t\t{op}\n\t\tLDA\t#1\n\t\tJSL\tmain\n"
        "\t\tRTL\n\t\tENDP\n\t\tEND\n")
MACRO = ("\t\tMACRO\n&lab\t\tprocname\t&x\n&lab\t\tproc\t&x\n\t\tMEND\n")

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
    with tempfile.TemporaryDirectory(prefix="asm-procname-") as tmp:
        def obj(name, src):
            path = os.path.join(tmp, name + ".aii")
            out = os.path.join(tmp, name + ".obj")
            with open(path, "w", encoding="ascii", newline="\n") as f:
                f.write(src)
            r = subprocess.run([asm, path, "-o", out], capture_output=True, text=True)
            data = open(out, "rb").read() if r.returncode == 0 and os.path.isfile(out) else b""
            return data, (r.stdout + r.stderr).strip()[-160:]

        pn, e1 = obj("pn", BODY.format(op="PROCNAME"))
        pr, e2 = obj("pr", BODY.format(op="PROC"))
        check("main PROCNAME == main PROC", pn and pn == pr, e1 or e2 or f"{len(pn)} vs {len(pr)} bytes")
        pne, e1 = obj("pne", BODY.format(op="PROCNAME\tEXPORT"))
        pre, e2 = obj("pre", BODY.format(op="PROC\tEXPORT"))
        check("main PROCNAME EXPORT == main PROC EXPORT", pne and pne == pre,
              e1 or e2 or f"{len(pne)} vs {len(pre)} bytes")
        check("control: PROC and PROC EXPORT objects differ", pr and pre and pr != pre)
        mac, e1 = obj("mac", MACRO + BODY.format(op="procname"))
        check("main PROCNAME == the same with Apple's procname macro", pn and pn == mac,
              e1 or f"{len(pn)} vs {len(mac)} bytes")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
