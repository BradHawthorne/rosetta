#!/usr/bin/env python3
"""&SysDate and &SysTime are MPW's built-in date and time strings.  Ledger ASM-143.

GS.OS/OS/GQuit/GQuit.Macros.src verDate is `dc.b '&SysDate'`; RAM5 and P8 use
`&SysDate` and `&SysTime` the same way ("the built in assembler variable
&SYSDATE", MliSrc.aii).  Apple's START.GS.OS and P8 hold "06-May-93", RAM5
"06-May-93 16:11:47".  asmiigs did not know the names, emitted the literal text
"&SysDate", and said nothing.

The value is the time of the build, as MPW gives it; SOURCE_DATE_EPOCH (seconds,
UTC; reproducible-builds.org) fixes it.

Checks:
  - SOURCE_DATE_EPOCH=736704707: `dc.b '&SysDate'` is "06-May-93", `dc.b '&SysTime'`
    "16:11:47", `dc.b '&Sysdate &SysTime'` (any case) "06-May-93 16:11:47";
  - with no SOURCE_DATE_EPOCH, &SysDate has the dd-Mon-yy shape (not the literal).
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

T = "\t"
SRC = "\n".join([T + T + "MACHINE" + T + "M65816",
                 T + T + "MACRO", T + T + "STAMP",
                 T + T + "DC.B" + T + "'&SysDate'", T + T + "DC.B" + T + "0",
                 T + T + "DC.B" + T + "'&SysTime'", T + T + "DC.B" + T + "0",
                 T + T + "DC.B" + T + "'&Sysdate &SYSTIME'", T + T + "DC.B" + T + "0",
                 T + T + "ENDM",
                 "X" + T + T + "PROC", T + T + "STAMP", T + T + "ENDP", T + T + "END", ""])

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def strings(a, tmp, epoch):
    env = {k: v for k, v in os.environ.items() if k != "SOURCE_DATE_EPOCH"}
    if epoch is not None:
        env["SOURCE_DATE_EPOCH"] = epoch
    for f in ("a.omf", "a.bin"):
        if os.path.exists(os.path.join(tmp, f)):
            os.remove(os.path.join(tmp, f))
    r = subprocess.run([a.asmiigs, "a.aii", "-o", "a.omf"], cwd=tmp, capture_output=True, text=True, env=env)
    subprocess.run([a.linkiigs, "a.omf", "--format", "binary", "-o", "a.bin"], cwd=tmp, capture_output=True)
    p = os.path.join(tmp, "a.bin")
    return r, (open(p, "rb").read().split(b"\x00") if os.path.isfile(p) else [])


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-sysdate-") as tmp:
        open(os.path.join(tmp, "a.aii"), "w", encoding="ascii", newline="\n").write(SRC)
        r, got = strings(a, tmp, "736704707")
        check("assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        want = [b"06-May-93", b"16:11:47", b"06-May-93 16:11:47"]
        for i, (lab, w) in enumerate(zip(["&SysDate", "&SysTime", "&Sysdate &SYSTIME"], want)):
            g = got[i] if i < len(got) else None
            check(f"SOURCE_DATE_EPOCH=736704707: '{lab}' is {w.decode()!r}", g == w, f"got {g!r}")
        r, got = strings(a, tmp, None)
        g = got[0] if got else b""
        check("no SOURCE_DATE_EPOCH: &SysDate is a dd-Mon-yy date",
              re.fullmatch(rb"[0-3][0-9]-(Jan|Feb|Mar|Apr|May|Jun|Jul|Aug|Sep|Oct|Nov|Dec)-[0-9]{2}", g) is not None,
              f"got {g!r}")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
