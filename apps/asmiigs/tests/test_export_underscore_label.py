#!/usr/bin/env python3
"""An EXPORTed label whose name starts with `_` is a public definition.  Ledger ASM-138.

A.U.G/Finder/Main.aii, inside handleEvent (a PROCNAME):

        EXPORT  _VolumeChange           ;19-Jan-93 JCM - for icons.aii magic routing code
_VolumeChange   NAME                    ; (all.macros: the NAME macro defines &lab)

and CheckVolumeChanged, a later PROC, does `jsr _VolumeChange`.  `_` is an
ordinary letter in MPW and ORCA (Forml.asm:120), and ASM-108 already made an
ENTRY-declared `_name` a file-scope entry.  EXPORT did not: the label stayed a
PROC-local `_` label, the object had no GLOBAL for it, the later PROC's jsr
became an unresolved external, and the Finder link failed
("Undefined symbol '_VolumeChange'").

Checks:
  - `EXPORT _VC` then a plain `_VC` label: GLOBAL _VC (public) in its segment;
    the other PROC's `jsr _VC` is an INTERSEG, not an expression record; no
    "treated as external" warning;
  - the same with the label defined by a macro (`_VC name`);
  - `_loop` labels without EXPORT in two PROCs stay PROC-local: each `bra _loop`
    lands in its own PROC and there is no MULTIDEF.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

HEAD = "\tMACHINE\tM65816\n"
MACRO = "\tmacro\n&lab\tname\n&lab\n\tendm\n"
PLAIN = HEAD + ("A\tPROCNAME EXPORT\n\tEXPORT\t_VC\n\tnop\n_VC\n\tlda #1\n\trts\n\tENDP\n"
                "B\tPROC\n\tjsr _VC\n\trts\n\tENDP\n\tEND\n")
BYMACRO = HEAD + MACRO + ("A\tPROCNAME EXPORT\n\tEXPORT\t_VC\n\tnop\n_VC\tname\n\tlda #1\n\trts\n\tENDP\n"
                          "B\tPROC\n\tjsr _VC\n\trts\n\tENDP\n\tEND\n")
LOCAL = HEAD + ("P\tPROC\n_loop\tnop\n\tbra _loop\n\tENDP\n"
                "Q\tPROC\n\tnop\n_loop\tnop\n\tbra _loop\n\tENDP\n\tEND\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-expu-") as tmp:
        def run(name, src):
            p = os.path.join(tmp, name + ".aii")
            o = os.path.join(tmp, name + ".omf")
            open(p, "w", encoding="ascii", newline="\n").write(src)
            r = subprocess.run([a.asmiigs, p, "-o", o], capture_output=True, text=True)
            d = subprocess.run([a.dumpiigs, o], capture_output=True, text=True).stdout if os.path.isfile(o) else ""
            return r, d

        for tag, src in (("plain label", PLAIN), ("macro-defined label", BYMACRO)):
            r, d = run(tag.split()[0], src)
            out = r.stdout + r.stderr
            check(f"{tag}: assembles without 'treated as external'",
                  r.returncode == 0 and "treated as external" not in out, out.strip()[-200:])
            check(f"{tag}: GLOBAL _VC public", re.search(r"GLOBAL\s+sym=_VC type=\S+ priv=0", d) is not None,
                  d[-400:])
            check(f"{tag}: B's jsr _VC is an INTERSEG, no expression record naming _VC",
                  "label=_VC" not in d and "INTERSEG" in d, d[-400:])

        r, d = run("local", LOCAL)
        out = r.stdout + r.stderr
        check("unexported _loop in two PROCs: no MULTIDEF, no GLOBAL", r.returncode == 0 and "MULTIDEF" not in out
              and "sym=_loop" not in d, out.strip()[-200:])
        lst = os.path.join(tmp, "local.lst")
        subprocess.run([a.asmiigs, os.path.join(tmp, "local.aii"), "-o", os.path.join(tmp, "l2.omf"), "-l", lst],
                       capture_output=True, text=True)
        text = open(lst, encoding="utf-8", errors="replace").read() if os.path.isfile(lst) else ""
        bras = re.findall(r"\b80 ([0-9A-Fa-f]{2})\s+bra\s+_loop", text)
        check("each bra _loop lands in its own PROC (FD, FD)", [b.upper() for b in bras] == ["FD", "FD"], str(bras))
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
