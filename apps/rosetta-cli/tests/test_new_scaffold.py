#!/usr/bin/env python3
r"""`rosetta new` must scaffold, and must refuse what it should.  Ledger CLI-01.

`rosetta new sys16 myproj` -- the exact command in `docs/REFERENCE.md` --
created nothing and printed `File not found - sys16 / 0 File(s) copied`.  Every
symptom came from shelling out to `xcopy`:

  * `find_rosetta_root` spliced FORWARD-SLASH segments ("..", "../..") onto a
    Windows backslash exe directory, and the mixed path reached xcopy unquoted,
    which parses `/..` as switches;
  * the template name was unvalidated, so with `ROSETTA_HOME` set,
    `new '..\scripts' trav` copied the repository's whole `scripts/` tree and
    exited **0**;
  * scaffolding into an existing directory made xcopy prompt, on a console
    nobody was watching.

The copy is done in-process now, which removes the class rather than the
instances.  The refusals are asserted alongside the successes: a `new` that
refuses everything would satisfy the traversal test on its own.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile
from pathlib import Path

failures: list[str] = []


def check(label: str, ok: bool, detail: str = "") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--rosetta", required=True)
    ap.add_argument("--source-root", required=True)
    args = ap.parse_args()
    if not Path(args.rosetta).exists():
        print("SKIP: rosetta not present")
        return 0

    tmp = Path(tempfile.mkdtemp(prefix="cli01_"))
    env = dict(os.environ)
    env["ROSETTA_HOME"] = args.source_root

    def new(*a):
        return subprocess.run([args.rosetta, "new", *a],
                              capture_output=True, text=True, cwd=tmp, env=env)

    print("CLI-01: scaffolding works")
    r = new("sys16", "proj1")
    check("`new sys16 proj1` exits 0", r.returncode == 0,
          (r.stdout + r.stderr).strip().splitlines()[:1])
    check("  ...and the template's files are there",
          (tmp / "proj1" / "main.s").exists(),
          sorted(p.name for p in (tmp / "proj1").iterdir())
          if (tmp / "proj1").is_dir() else "no directory")

    print("\nCLI-01: a path is not a template name")
    for bad in ("../scripts", ".." + chr(92) + "scripts", "..", "a/b"):
        r = new(bad, "trav")
        check(f"`new {bad!r}` is refused", r.returncode != 0, f"rc={r.returncode}")
    check("  ...and nothing was created", not (tmp / "trav").exists())

    print("\nCLI-01: an existing non-empty directory is not overwritten")
    r = new("sys16", "proj1")
    check("a second `new` into proj1 is refused", r.returncode != 0,
          f"rc={r.returncode}")
    check("  ...and says why", "already exists" in (r.stdout + r.stderr),
          (r.stdout + r.stderr).strip().splitlines()[:1])

    print("\nCLI-01: a missing template is a clear error, not a silent no-op")
    r = new("nosuchtemplate", "proj2")
    check("exits non-zero", r.returncode != 0, f"rc={r.returncode}")
    check("  ...and names the path it looked for",
          "no such template" in (r.stdout + r.stderr).lower(),
          (r.stdout + r.stderr).strip().splitlines()[:1])

    print("\nCLI-01: the tool locator finds a sibling in a single-config build")
    r = subprocess.run([args.rosetta, "asm", "--help"],
                       capture_output=True, text=True, cwd=tmp, env=env)
    check("`rosetta asm --help` reaches asmiigs",
          "Unable to locate tool" not in (r.stdout + r.stderr),
          (r.stdout + r.stderr).strip().splitlines()[:1])

    print()
    if failures:
        print(f"FAIL: new_scaffold - {len(failures)} assertion(s): {failures}")
        return 1
    print("PASS: new_scaffold - scaffolding works and refuses what it should")
    return 0


if __name__ == "__main__":
    sys.exit(main())
