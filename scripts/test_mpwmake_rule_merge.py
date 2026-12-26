#!/usr/bin/env python3
"""A dependency line with no commands.  GSOS61-57.

MPW Make merges every single-ƒ line that names a target: their
dependencies add up, at most one of them carries commands, and a target
whose lines carry none is built by the suffix rule that matches it, or,
if none does, is up to date once its dependencies are.  The GS/OS
makefiles depend on all three:
  - GS.OS/Drivers/ATRam: `{Objects} ƒ MakeFile :atpatch:ASP:atp.equates.inc ...`
    adds dependencies to eighteen `.oii` objects whose commands are the
    suffix rule `.oii ƒ .aii`;
  - SD.ODDS.N.Ends/All.Macros.Make: `All.Macros ƒƒ "{AIIGSIncludes}"All.Macros`
    is an aggregate target with no commands.
mpwmake kept only the last line for a target (so a later dependency line
dropped an earlier line's commands) and refused a rule with no commands
("rule for header.oii has no commands").

Checks:
  - `x.oii ƒ x.aii` (commands) then `x.oii ƒ dep.inc` (none): both
    dependencies count, and the commands run;
  - `{Objects} ƒ Makefile` with no commands, plus `.oii ƒ .aii`: each
    object is assembled by the suffix rule;
  - `all ƒ a.oii` and `all ƒ b.oii x.oii`, no commands: one target whose
    dependencies add up, built by nothing more than its dependencies;
  - an aggregate `agg ƒƒ b.oii` with no commands: exit 0;
  - a missing extra dependency is still an error.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = "        MACHINE 65816\n{n} START\n        RTL\n        END\n"
MAKE = (
    "Objects = a.oii b.oii\n"
    "all ƒ a.oii\n"
    "all ƒ b.oii x.oii\n"
    "agg ƒƒ b.oii\n"
    "x.oii ƒ x.aii\n"
    "    asmiigs -o x.oii x.aii\n"
    "x.oii ƒ dep.inc\n"
    ".oii ƒ .aii\n"
    "    asmiigs -o {Default}.oii {Default}.aii\n"
    "{Objects} ƒ Makefile\n"
    "bad.oii ƒ nothere.inc\n"
)

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--linkiigs", type=Path, required=True)
    ap.add_argument("--mpwmake", type=Path, required=True)
    a = ap.parse_args()

    def make(cwd: Path, target: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                               "--target", target, "--root", str(cwd),
                               "--asmiigs", str(a.asmiigs.resolve()),
                               "--linkiigs", str(a.linkiigs.resolve())],
                              cwd=cwd, capture_output=True, text=True, timeout=120)

    with tempfile.TemporaryDirectory(prefix="mpwmake-merge-") as tmp:
        cwd = Path(tmp)
        for n in ("a", "b", "x", "bad"):
            (cwd / f"{n}.aii").write_text(SRC.format(n=n.upper()), encoding="ascii", newline="\n")
        (cwd / "dep.inc").write_text("; dependency\n", encoding="ascii", newline="\n")
        (cwd / "Makefile").write_text(MAKE, encoding="utf-8", newline="\n")
        r = make(cwd, "all")
        check("a target with no commands builds", r.returncode == 0,
              (r.stderr or r.stdout).strip()[-300:])
        check("{Objects} f Makefile: a.oii by the suffix rule", (cwd / "a.oii").is_file())
        check("all f b.oii x.oii adds to all f a.oii: b.oii built", (cwd / "b.oii").is_file())
        check("x.oii keeps its commands after a dependency-only line", (cwd / "x.oii").is_file())
        r = make(cwd, "agg")
        check("an aggregate ff target with no commands builds", r.returncode == 0,
              (r.stderr or r.stdout).strip()[-200:])

        (cwd / "dep.inc").unlink()
        (cwd / "x.oii").unlink(missing_ok=True)
        r = make(cwd, "x.oii")
        check("the dependency-only line counts: missing dep.inc is an error",
              r.returncode != 0 and "dep.inc" in (r.stderr + r.stdout), (r.stderr or r.stdout).strip()[-200:])
        r = make(cwd, "bad.oii")
        check("a missing extra dependency of a suffix-built target is an error",
              r.returncode != 0 and "nothere.inc" in (r.stderr + r.stdout), (r.stderr or r.stdout).strip()[-200:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
