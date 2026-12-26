#!/usr/bin/env python3
"""A tab inside an open parenthesis, after an operator, does not end the operand.  Ledger ASM-157.

Apple's GS.OS/FSTs/HFS/hfs.fst.btree continues its register masks with a
backslash:

    lda  #(f_d0+f_d1+f_d3+f_a3+<TAB>\\
            f_a4) << 2

The joined operand is `(f_d0+f_d1+f_d3+f_a3+<TAB>f_a4) << 2`.  asmiigs read a
tab followed by a name as the start of a comment, so it assembled
`(f_d0+f_d1+f_d3+f_a3+` = $080B.  Apple's Disk_3 SYSTEM/FSTS/HFS.FST holds
$602C, ($180B) << 2.  Eighteen such words differed; with this and LNK-52
the make output is byte-identical to Apple's HFS.FST.

Checks (one PROC, f_d0 = $0001, f_a4 = $1000):
  * `#(f_d0+<TAB>f_a4) << 2` on one line is $4004;
  * the same continued with a backslash is $4004;
  * three continued lines, as hfs.fst.btree's longest, are $405C;
  * two tabs before the backslash (`f_d3+<TAB><TAB>\\`, ct_delete_rec) are $4004:
    two tabs start a comment only after a complete operand;
  * a complete parenthesized operand followed by one or two tabs and a word
    is still operand plus comment: `#(f_d0+f_a4)<TAB>mask` is $1001;
  * a name after a tab with no open parenthesis is still a comment:
    `#f_d0<TAB>f_a4` is $0001.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

LINES = [
    b"\t\tMACHINE\tM65816",
    b"f_d0\t\tequ\t$0001",
    b"f_d4\t\tequ\t$0010",
    b"f_a4\t\tequ\t$1000",
    b"A\t\tPROC",
    b"\t\tlda  #(f_d0+\tf_a4) << 2",
    b"\t\tlda  #(f_d0+\t\\",
    b"\t\t\tf_a4) << 2\t\t; restore registers",
    b"\t\tlda  #(f_d0+\t\\",
    b"\t\t\tf_d4+\t\\",
    b"\t\t\tf_a4+$0004+$0002) << 2\t; registers",
    b"\t\tlda  #(f_d0+\t\t\\",
    b"\t\t\tf_a4) << 2",
    b"\t\tlda  #(f_d0+f_a4)\tmask",
    b"\t\tlda  #(f_d0+f_a4)\t\tmask",
    b"\t\tlda  #f_d0\tf_a4",
    b"\t\tENDP",
    b"\t\tEND",
]
WANT = [0x4004, 0x4004, 0x405C, 0x4004, 0x1001, 0x1001, 0x0001]
LABELS = ["one line, tab after +", "backslash-continued", "three lines",
          "two tabs before the backslash (hfs.fst.btree ct_delete_rec)",
          "complete operand, tab, comment word", "complete operand, two tabs, comment word",
          "no open paren: tab, name is a comment"]

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    asm = str(Path(a.asmiigs).resolve())
    with tempfile.TemporaryDirectory(prefix="asm-tabparen-") as t:
        tmp = Path(t)
        (tmp / "t.aii").write_bytes(b"\r".join(LINES) + b"\r")
        r = subprocess.run([asm, "t.aii", "-o", "t.obj"], cwd=tmp, capture_output=True,
                           text=True, timeout=60)
        check("assembles", r.returncode == 0, (r.stdout + r.stderr)[-300:])
        obj = (tmp / "t.obj").read_bytes() if (tmp / "t.obj").is_file() else b""
        i = obj.find(b"\xa9")
        code = obj[i:i + 3 * len(WANT)] if i >= 0 else b""
        for k, (want, label) in enumerate(zip(WANT, LABELS)):
            got = struct.unpack_from("<H", code, 3 * k + 1)[0] if len(code) >= 3 * k + 3 else -1
            check(f"{label}: ${want:04X}", code[3 * k:3 * k + 1] == b"\xa9" and got == want,
                  f"${got:04X}" if got >= 0 else code.hex())
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
