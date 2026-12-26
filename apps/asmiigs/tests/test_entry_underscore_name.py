#!/usr/bin/env python3
"""An ENTRY name that starts with `_` is a file-scope entry like any other.  Ledger ASM-108.

GSToolbox/MenuMgr/menumgr.asm defines the Apple logo in its staticRAM PROC:

    staticRAM PROC
        ENTRY _320_mask
    _320_mask DC.B $FF,$FF,...

and get_apple, an earlier PROC, does `lda #_320_mask`.  asmiigs treats a label
that starts with `_` as PROC-local (the `_loop` / `_1` locals of generated
sources, SIG-009), and only a letter-initial name could be a
file-scope ENTRY.  So the ENTRY was ignored, the reference went out as an
unresolved external, and the Menu Manager (TOOL015) link failed:
"Undefined symbol '_320_mask'" (also _320_data, _640_mask, _640_data).
MPW and ORCA both treat `_` as an ordinary letter (ORCA/M Forml.asm:120).

Checks:
  - `ENTRY _320_mask` in one PROC, referenced from an earlier PROC: no
    unresolved-reference warning, and the reference is a cINTERSEG to the
    defining segment (no PushLabel);
  - the same for a module-level ENTRY of the name in another case
    (`ENTRY _320_MASK`, as menumgr.asm:754 has);
  - a plain `_loop` in two PROCs still resolves within each PROC.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def entry_src(module_entry: str) -> str:
    return ("\tMACHINE\tM65816\n" + (f"\tENTRY\t{module_entry}\n" if module_entry else "") +
            "user\tPROC\n\tLDA\t#_320_mask\n\tRTL\n\tENDP\n"
            "data\tPROC\n\tENTRY\t_320_mask\n_320_mask\tDC.B\t1\n\tENDP\n\tEND\n")


LOOP = ("\tMACHINE\tM65816\n"
        "a\tPROC\n\tLDX\t#2\n_loop\tDEX\n\tBNE\t_loop\n\tRTL\n\tENDP\n"
        "b\tPROC\n\tNOP\n\tNOP\n\tLDX\t#2\n_loop\tDEX\n\tBNE\t_loop\n\tRTL\n\tENDP\n\tEND\n")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm108-") as tmp:
        cwd = Path(tmp)
        for label, mod in (("in-PROC ENTRY _320_mask", ""), ("plus module-level ENTRY _320_MASK", "_320_MASK")):
            (cwd / "e.aii").write_text(entry_src(mod), encoding="ascii", newline="\n")
            r = subprocess.run([str(a.asmiigs), "e.aii", "-o", "e.obj"], cwd=cwd, capture_output=True, text=True)
            msg = (r.stdout + r.stderr).strip()
            check(f"{label}: assembles with no unresolved reference",
                  r.returncode == 0 and "nresolved" not in msg and "xternal reference" not in msg, msg[-160:])
            obj = (cwd / "e.obj").read_bytes() if (cwd / "e.obj").exists() else b""
            # user's LCONST is A9 00 00 6B; the reference must be a cINTERSEG ($F6) to data, not an expression
            check(f"{label}: the reference is a cINTERSEG, not an external label",
                  b"\xF6\x02\x00\x01\x00" in obj and b"\x83\x09_320_mask" not in obj.replace(b"\x83\x09_320_MASK", b""))
        (cwd / "l.aii").write_text(LOOP, encoding="ascii", newline="\n")
        r = subprocess.run([str(a.asmiigs), "l.aii", "-o", "l.obj", "-l", "l.lst"], cwd=cwd, capture_output=True,
                           text=True)
        lst = (cwd / "l.lst").read_text(encoding="latin-1") if (cwd / "l.lst").exists() else ""
        # BNE _loop is D0 FD in both PROCs (back to the DEX one byte before it)
        check("plain _loop in two PROCs: each BNE goes to its own PROC's _loop",
              r.returncode == 0 and lst.count("D0 FD") == 2, (r.stdout + r.stderr).strip()[-160:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
