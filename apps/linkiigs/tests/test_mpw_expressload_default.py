#!/usr/bin/env python3
"""MPW-mode linkiigs should write ExpressLoad by default; -x is the opt-out.

Ledger LNK-77. Apple's LinkIIGS command reference in the APDA MPW IIgs tools
(StuffIt 5 archive `MPW IIgs.sit`, extracted with unar 1.10.8) documents the
default by documenting the opt-out:

  MPW IIGS Tools/Installation/MPWIIGS.Help, LinkIIGS section:
    -x    # output Load File will not be in ExpressLoad format

The same archive's ExpressIIGS help line is "converts files from OMF to
ExpressLoad format" (a post-link tool, not required when LinkIIGS already
writes ExpressLoad).

Decided 2026-12-15 (ledger LNK-77, option B): MPW LinkIIGS behaviour is a
linker mode, `--mpw` (final load file, ExpressLoad unless -x, one load
segment per LOADNAME, MPW library order), which mpwmake passes for every
LinkIIGS line.  A link without `--mpw` stays Rosetta's relinkable OMF, which
the simulator, the value harness and dozens of byte-level gates rely on; a
global flip measured 45 other failing gates.

Checks:
  - `linkiigs --mpw -o out obj` (no -E) writes a ~ExpressLoad first segment;
  - `linkiigs --mpw -x -o out obj` does not;
  - `linkiigs --mpw -E -o out obj` still does;
  - a bare `linkiigs -o out obj` stays plain OMF (no ~ExpressLoad).

usage: test_mpw_expressload_default.py --asmiigs PATH --linkiigs PATH
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = (
    "        LONGA ON\n"
    "        LONGI ON\n"
    "MAIN    START\n"
    "        LDA #$1234\n"
    "        RTL\n"
    "        END\n"
)

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def run(exe, *a, cwd=None):
    return subprocess.run([str(exe), *a], capture_output=True, text=True,
                          cwd=cwd, timeout=60)


def has_express(data: bytes) -> bool:
    return b"~ExpressLoad" in data or b"~Expressload" in data


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    args = ap.parse_args()
    asm = Path(args.asmiigs).resolve()
    link = Path(args.linkiigs).resolve()
    with tempfile.TemporaryDirectory(prefix="lnk77_eldef_") as t:
        tmp = Path(t)
        (tmp / "m.s").write_text(SRC, encoding="ascii")
        r = run(asm, "m.s", "-o", "m.obj", cwd=tmp)
        check("assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        if r.returncode != 0:
            print("FAIL: " + "; ".join(failures))
            return 1

        def link_to(name, *flags):
            out = tmp / name
            if out.exists():
                out.unlink()
            rr = run(str(link), *flags, "-o", str(out), str(tmp / "m.obj"), cwd=tmp)
            data = out.read_bytes() if out.exists() else b""
            return rr, data

        print("LNK-77: MPW LinkIIGS mode (--mpw) defaults to ExpressLoad; -x opts out")
        print("  cite: APDA MPW IIgs.sit / MPW IIGS Tools/Installation/MPWIIGS.Help:")
        print("        -x  # output Load File will not be in ExpressLoad format")
        r0, mpw = link_to("mpw.omf", "--mpw")
        check("linkiigs --mpw -o out obj succeeds", r0.returncode == 0,
              (r0.stdout + r0.stderr).strip()[-200:])
        check("--mpw link (no -E) writes ~ExpressLoad",
              r0.returncode == 0 and has_express(mpw),
              f"{len(mpw)} bytes, ~ExpressLoad={'yes' if has_express(mpw) else 'no'}")
        rv = run(str(link), "--verify", str(tmp / "mpw.omf"), cwd=tmp)
        check("--mpw output passes --verify", rv.returncode == 0,
              (rv.stdout + rv.stderr).strip()[-200:])
        rx, xout = link_to("x.omf", "--mpw", "-x")
        check("linkiigs --mpw -x succeeds", rx.returncode == 0,
              (rx.stdout + rx.stderr).strip()[-200:])
        check("linkiigs --mpw -x does not write ~ExpressLoad",
              rx.returncode == 0 and not has_express(xout),
              f"{len(xout)} bytes, ~ExpressLoad={'yes' if has_express(xout) else 'no'}")
        re_, eout = link_to("e.omf", "--mpw", "-E")
        check("linkiigs --mpw -E succeeds", re_.returncode == 0,
              (re_.stdout + re_.stderr).strip()[-200:])
        check("linkiigs --mpw -E still writes ~ExpressLoad",
              re_.returncode == 0 and has_express(eout),
              f"{len(eout)} bytes, ~ExpressLoad={'yes' if has_express(eout) else 'no'}")
        rb, bare = link_to("bare.omf")
        check("bare linkiigs -o out obj succeeds", rb.returncode == 0,
              (rb.stdout + rb.stderr).strip()[-200:])
        check("bare link stays relinkable OMF (no ~ExpressLoad)",
              rb.returncode == 0 and not has_express(bare),
              f"{len(bare)} bytes, ~ExpressLoad={'yes' if has_express(bare) else 'no'}")

    if failures:
        print("FAIL: " + "; ".join(failures))
        return 1
    print("all checks passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
