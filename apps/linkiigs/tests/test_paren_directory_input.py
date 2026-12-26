#!/usr/bin/env python3
"""Ledger LNK-62: a `(` in an input path's directory is not a segment selector.

LinkIIGS reads `obj(SYM1,SYM2)` as an object with a segment selector list.
linkiigs split every input at its first `(`, so the 1989
GS.OS/SupervisoryDrivers/SCSI.Manager(1meg)/SCSI.Manager.Make, which links
:Mgr.Obj:'SCSIM.Header.obj' from that folder, asked for the file `...SCSI.Manager`
("Cannot read input file").  The selector list is a final `(...)` with no path
separator in it.

Checks:
  - `dir(1meg)/a.o` (a directory with parentheses) links, and its bytes are there;
  - `dir(1meg)/b.o(KEEP)` still selects: KEEP's bytes are in, DROP's are not;
  - plain `b.o(KEEP)` selects the same way.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

T = "\t"
A_SRC = "\n".join([T + T + "MACHINE" + T + "M65816",
                   "amain" + T + T + "PROC" + T + "EXPORT",
                   T + T + "dc.b" + T + "$A1,$A2,$A3",
                   T + T + "ENDP", T + T + "END", ""])
B_SRC = "\n".join([T + T + "MACHINE" + T + "M65816",
                   "KEEP" + T + T + "PROC" + T + "EXPORT",
                   T + T + "dc.b" + T + "$B1,$B2,$B3",
                   T + T + "ENDP",
                   "DROP" + T + T + "PROC" + T + "EXPORT",
                   T + T + "dc.b" + T + "$D1,$D2,$D3",
                   T + T + "ENDP", T + T + "END", ""])

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def run(cmd, cwd):
    r = subprocess.run([str(c) for c in cmd], cwd=cwd, capture_output=True, text=True)
    return r.returncode, (r.stdout + r.stderr).strip()[-300:]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--linkiigs", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="lnk-paren-") as tmp:
        cwd = Path(tmp)
        d = cwd / "dir(1meg)"
        d.mkdir()
        (d / "a.aii").write_bytes(A_SRC.encode("ascii"))
        (d / "b.aii").write_bytes(B_SRC.encode("ascii"))
        (cwd / "b.aii").write_bytes(B_SRC.encode("ascii"))
        for src, obj in ((d / "a.aii", d / "a.o"), (d / "b.aii", d / "b.o"), (cwd / "b.aii", cwd / "b.o")):
            rc, out = run([a.asmiigs, src, "-o", obj], cwd)
            check(f"{src.name} assembles in {src.parent.name}", rc == 0, out)

        rc, out = run([a.linkiigs, str(d / "a.o"), "-o", "o1.omf"], cwd)
        data = (cwd / "o1.omf").read_bytes() if (cwd / "o1.omf").is_file() else b""
        check("dir(1meg)/a.o links", rc == 0, out)
        check("its bytes are in the output", b"\xa1\xa2\xa3" in data)

        for label, inp, out_name in (("dir(1meg)/b.o(KEEP)", str(d / "b.o") + "(KEEP)", "o2.omf"),
                                     ("b.o(KEEP)", "b.o(KEEP)", "o3.omf")):
            rc, out = run([a.linkiigs, inp, "-o", out_name], cwd)
            data = (cwd / out_name).read_bytes() if (cwd / out_name).is_file() else b""
            check(f"{label} links", rc == 0, out)
            check(f"{label} keeps KEEP and drops DROP",
                  b"\xb1\xb2\xb3" in data and b"\xd1\xd2\xd3" not in data)
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
