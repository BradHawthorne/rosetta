#!/usr/bin/env python3
"""An `org X,skip` guard does not move the labels before it.  Ledger ASM-87.

GS/OS SCM ends each load segment with an MPW overflow guard:

            SEG     'end_seg0'
    seg_0_end       proc
                    endp
    seg_0_overflow  proc   org   seg_0_max, skip ;error if the code overflows

`seg_0_end` has no ORG: it follows the segment's code, and Apple's header
`DC.W seg_0_end-seg_0_start` is $087B (the end of the oscall code, $A27B).
asmiigs gave an EMPTY segment the ORG of whichever PROC first set the PC, so
`end_seg0` took the guard's $A280 and `seg_0_end` landed at $A280.  A `,skip`
ORG is an assertion and emits nothing; once a PROC has placed a label in the
still-empty segment, it no longer relocates that segment.

Checks (OMF segment headers and GLOBAL records):
  - a guard after a labelled PROC leaves the segment relocatable (ORG 0);
  - the guard's PROC is a label at offset 0 of that segment, as `endlab` is;
  - a guard that is the FIRST PROC of an empty segment still sets its ORG;
  - a plain `org X` (no skip) as the first PROC still sets the segment ORG;
  - ROSETTA_ORG_SKIP_GUARD=0 changes nothing (the switch was removed, ASM-184).
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile
from pathlib import Path

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


SRC = """\t\tMACHINE\tM65816
\t\tSEG\t'codeA'
first\t\tproc\torg $1000
\t\tnop
\t\tnop
\t\tendp
\t\tSEG\t'endA'
endlab\t\tproc
\t\tendp
guard\t\tproc\torg $2000,skip
\t\tendp
\t\tSEG\t'guardfirst'
gf\t\tproc\torg $3000,skip
\t\tendp
\t\tSEG\t'plainorg'
po\t\tproc\torg $4000
\t\tnop
\t\tendp
\t\tEND
"""


def headers(path: Path) -> dict[str, int]:
    b = path.read_bytes()
    out, o = {}, 0
    while o < len(b):
        n = int.from_bytes(b[o:o + 4], "little")
        dn = int.from_bytes(b[o + 40:o + 42], "little")
        nm = b[o + dn + 10:o + dn + 11 + b[o + dn + 10]][1:].decode("latin-1")
        out[nm] = int.from_bytes(b[o + 24:o + 28], "little")
        if not n:
            break
        o += n
    return out


def globals_(dump: str, path: Path) -> dict[str, tuple[str, int]]:
    r = subprocess.run([dump, str(path)], capture_output=True, text=True, errors="replace")
    seg, out = None, {}
    for ln in r.stdout.splitlines():
        s = ln.strip()
        if s.startswith("segment ") and 'name="' in s:
            seg = s.split('name="', 1)[1].split('"', 1)[0]
        elif "GLOBAL" in s and "sym=" in s:
            sym = s.split("sym=", 1)[1].split()[0]
            val = int(s.split("val=$", 1)[1].split()[0], 16)
            out[sym] = (seg, val)
    return out


def build(asm: str, d: Path, env_val: str | None) -> Path:
    env = dict(os.environ)
    env.pop("ROSETTA_ORG_SKIP_GUARD", None)
    if env_val is not None:
        env["ROSETTA_ORG_SKIP_GUARD"] = env_val
    src = d / "t.asm"
    src.write_text(SRC, newline="\n")
    obj = d / ("t%s.obj" % (env_val or ""))
    r = subprocess.run([asm, str(src), "-o", str(obj)], capture_output=True, text=True, env=env)
    if r.returncode:
        print("FAIL: assemble\n" + r.stdout + r.stderr)
        sys.exit(1)
    return obj


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm87_") as td:
        td = Path(td)
        obj = build(a.asmiigs, td, None)
        h, g = headers(obj), globals_(a.dumpiigs, obj)
        check("guard after a labelled PROC leaves the segment relocatable (ORG 0)",
              h.get("endA") == 0, "endA org=$%X" % h.get("endA", -1))
        check("endlab and guard are labels at offset 0 of endA",
              g.get("endlab") == ("endA", 0) and g.get("guard") == ("endA", 0),
              "%s %s" % (g.get("endlab"), g.get("guard")))
        check("a guard that is the first PROC still sets the segment ORG",
              h.get("guardfirst") == 0x3000, "guardfirst org=$%X" % h.get("guardfirst", -1))
        check("a plain first `org X` still sets the segment ORG",
              h.get("plainorg") == 0x4000 and h.get("codeA") == 0x1000,
              "plainorg=$%X codeA=$%X" % (h.get("plainorg", -1), h.get("codeA", -1)))
        obj0 = build(a.asmiigs, td, "0")
        check("ROSETTA_ORG_SKIP_GUARD=0 changes nothing (switch removed, ASM-184)",
              obj0.read_bytes() == obj.read_bytes(), "endA org=$%X" % headers(obj0).get("endA", -1))
    print("FAIL" if failures else "PASS", f"({len(failures)} failure(s))" if failures else "")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
