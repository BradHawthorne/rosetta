#!/usr/bin/env python3
"""Every template must scaffold and then build.  Ledger CLI-02, TST-08.

Each template shipped as a bare `main.s` with repo-root-relative includes and no
build file, so from a generated project directory all four failed -- and even
from the repository root with the include path supplied, two of them failed on
their own contents:

  * `sys16` named `controls.macros.asm` where the file is `control.macros.asm`,
    and never included `toollocator.macros.asm`, where `_TLStartUp` /
    `_TLShutDown` live -- three errors.
  * `nda` used long (`>`) addressing on `STY`, `STX`, `STZ` and `LDX`, none of
    which have an absolute-long form on the 65816 -- five invalid instructions.

The test scaffolds each template into a temporary directory with `rosetta new`
and builds it there, which is the only arrangement that catches a
repo-root-relative include: building from the repository root would pass with
the defect still present.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile
from pathlib import Path

TEMPLATES = ("sys16", "cda", "nda", "tool")

failures: list[str] = []


def check(label: str, ok: bool, detail: str = "") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    for t in ("rosetta", "asmiigs", "linkiigs"):
        ap.add_argument(f"--{t}", required=True)
    ap.add_argument("--source-root", required=True)
    args = ap.parse_args()
    for t in ("rosetta", "asmiigs", "linkiigs"):
        if not Path(getattr(args, t)).exists():
            print(f"SKIP: {t} not present")
            return 0

    tmp = Path(tempfile.mkdtemp(prefix="cli02_"))
    env = dict(os.environ)
    env["ROSETTA_HOME"] = args.source_root

    for name in TEMPLATES:
        print(f"CLI-02: {name}")
        r = subprocess.run([args.rosetta, "new", name, name],
                           capture_output=True, text=True, cwd=tmp, env=env)
        check(f"  scaffolds", r.returncode == 0,
              (r.stdout + r.stderr).strip().splitlines()[:1])
        proj = tmp / name
        if not (proj / "main.s").exists():
            check(f"  has a main.s", False)
            continue
        check(f"  ships a build script",
              (proj / "build.sh").exists() and (proj / "build.cmd").exists(),
              sorted(p.name for p in proj.iterdir()))

        # Build the way the shipped script does: include root = ROSETTA_HOME.
        r = subprocess.run([args.asmiigs, "main.s", "-o", "main.omf",
                            "-I", args.source_root],
                           capture_output=True, text=True, cwd=proj)
        errs = [l for l in (r.stdout + r.stderr).splitlines()
                if l.lower().startswith("error") or ": error" in l.lower()]
        check(f"  assembles from its own directory", r.returncode == 0,
              errs[:2] if errs else f"rc={r.returncode}")
        if r.returncode == 0:
            r = subprocess.run([args.linkiigs, "main.omf", "-o", f"{name}.out"],
                               capture_output=True, text=True, cwd=proj)
            check(f"  links", r.returncode == 0,
                  (r.stdout + r.stderr).strip().splitlines()[-1:]
                  if r.returncode else "")

    print()
    if failures:
        print(f"FAIL: template_build - {len(failures)} assertion(s): {failures}")
        return 1
    print("PASS: template_build - every template scaffolds and builds where it lands")
    return 0


if __name__ == "__main__":
    sys.exit(main())
