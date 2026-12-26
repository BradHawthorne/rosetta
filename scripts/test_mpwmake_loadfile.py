#!/usr/bin/env python3
"""An MPW LinkIIGS step makes a load file.  GSOS61-65.

MPW LinkIIGS writes a GS/OS load file: Apple's network.Load, ReqProc.Load and the
other products in the GS/OS tree carry no GLOBAL ($E6), ENTRY ($F4) or EXPR ($EB)
records.  The makefiles say `linkiigs -x ...`, and in linkiigs `-x` only turns
ExpressLoad off, so mpwmake's link wrote a relinkable OMF that kept its symbol
records -- a file the System Loader rejects with $110A.  Every LinkIIGS output in the
GS/OS tree is a final load file (a load segment, tool, driver or CDEV); none is
linked again.

Checks (records of the first segment):
  - `LinkIIGS -x -lseg gen a.aii.obj -o p.Load` -> LCONST and relocation records only,
    no $E6/$F4/$EB;
  - the same without `-x` -> the same;
  - LOADNAME is zero, as a load file has (LNK-29).
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = ("         MACHINE 65816\nmain     PROC\n         JSL other\n         RTL\n"
       "         ENDP\nother    PROC\n         LDA #1\n         RTL\n         ENDP\n         END\n")
MAKE = (
    "nox ƒ a.aii.obj\n"
    "    LinkIIGS -x -lseg gen a.aii.obj -o x.Load\n"
    "plain ƒ a.aii.obj\n"
    "    LinkIIGS -lseg gen a.aii.obj -o p.Load\n"
    "a.aii.obj ƒ a.aii\n"
    "    AsmIIGS a.aii\n"
)
SYMBOL_OPS = {0xE6: "GLOBAL", 0xF4: "ENTRY", 0xEB: "EXPR", 0xE3: "INTERSEG?"}

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def first_segment(path: Path):
    """(opcodes of the first segment, LOADNAME)."""
    d = path.read_bytes()
    bc = struct.unpack_from("<I", d, 0)[0]
    dn, dd = struct.unpack_from("<HH", d, 0x28)
    ops, p = [], dd
    while p < bc:
        op = d[p]
        ops.append(op)
        if op == 0x00:
            break
        if op == 0xF2:
            p += 5 + struct.unpack_from("<I", d, p + 1)[0]
        elif op == 0xF5:
            p += 7
        elif op == 0xF6:
            p += 8
        elif op == 0xF7:
            p += 5 + struct.unpack_from("<I", d, p + 1)[0]
        elif op == 0xE2:
            p += 11
        else:
            break   # a record this load-file reader does not take: reported by op
    return ops, d[dn:dn + 10]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--linkiigs", type=Path, required=True)
    ap.add_argument("--mpwmake", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="mpwmake-loadfile-") as tmp:
        cwd = Path(tmp)
        (cwd / "a.aii").write_text(SRC, encoding="ascii", newline="\n")
        (cwd / "Makefile").write_text(MAKE, encoding="utf-8", newline="\n")
        for target, out in (("nox", "x.Load"), ("plain", "p.Load")):
            r = subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                                "--target", target, "--root", str(cwd),
                                "--asmiigs", str(a.asmiigs.resolve()),
                                "--linkiigs", str(a.linkiigs.resolve())],
                               cwd=cwd, capture_output=True, text=True, timeout=120)
            msg = (r.stderr + r.stdout).strip()
            check(f"{target}: the link runs", r.returncode == 0 and (cwd / out).is_file(), msg[-200:])
            if not (cwd / out).is_file():
                continue
            ops, loadname = first_segment(cwd / out)
            bad = sorted({SYMBOL_OPS.get(o, "$%02X" % o) for o in ops
                          if o not in (0xF2, 0xF5, 0xF6, 0xF7, 0xE2, 0x00)})
            check(f"  {out}: no symbol records (a load file)", not bad and ops[-1:] == [0x00],
                  " ".join("$%02X" % o for o in ops))
            check(f"  {out}: LOADNAME is zero", loadname == bytes(10), loadname)
    if failures:
        print(f"\nFAIL: {len(failures)} check(s)")
        return 1
    print("\nOK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
