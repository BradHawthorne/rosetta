#!/usr/bin/env python3
"""`diskiigs add ... DIR/FILE --mkdirs` creates the parent directories.  Ledger DSK-17.

Reported by the gsos601 session: `diskiigs add DISK.po FILE OMF/OK.MIN B3 0000 --mkdirs`
failed with "libdisk: error: mkdir: '' is not a valid ProDOS name" and "Failed to create
parent directories" (rc 1); `/OMF/OK.MIN` failed the same way.  make_parent_dirs passed
the parent with its trailing separator (`OMF/`), and libdisk_make_dir validated only the
text after the last `/` -- the empty string -- and never the components before it.

Checks:
  - `OMF/OK.MIN --mkdirs` succeeds and `list -R` shows OMF/OK.MIN;
  - a second file into the existing OMF directory succeeds;
  - a nested `A/B/C --mkdirs` succeeds;
  - a leading `/` is accepted (`/LEAD/X`);
  - an invalid intermediate component (`1BAD/X`) is refused, naming it, and creates nothing.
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


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--diskiigs", required=True)
    a = ap.parse_args()
    dk = str(Path(a.diskiigs).resolve())
    with tempfile.TemporaryDirectory(prefix="dsk-mkdirs-") as t:
        tmp = Path(t)
        (tmp / "f.bin").write_bytes(b"x")
        img = str(tmp / "t.po")

        def run(*args: str) -> subprocess.CompletedProcess:
            return subprocess.run([dk, *args], capture_output=True, text=True, timeout=60, cwd=tmp)

        r = run("create", img, "800", "TEST")
        check("create the volume", r.returncode == 0, r.stderr.strip()[-200:])

        def add(path: str) -> subprocess.CompletedProcess:
            return run("add", img, str(tmp / "f.bin"), path, "B3", "0000", "--mkdirs")

        def listing() -> str:
            r = run("list", img, "-R")
            return (r.stdout + r.stderr).upper()

        r = add("OMF/OK.MIN")
        check("OMF/OK.MIN --mkdirs succeeds", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        r = add("OMF/TWO")
        check("a second file into the existing OMF directory", r.returncode == 0,
              (r.stdout + r.stderr).strip()[-200:])
        r = add("A/B/C")
        check("nested A/B/C --mkdirs succeeds", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        r = add("/LEAD/X")
        check("a leading / is accepted", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        ls = listing()
        for name in ("OK.MIN", "TWO", "C", "LEAD", "OMF"):
            check(f"  list -R shows {name}", name in ls)
        r = add("1BAD/X")
        msg = r.stdout + r.stderr
        check("an invalid intermediate component is refused", r.returncode != 0 and "1BAD" in msg,
              msg.strip()[-200:])
        check("  ...and creates nothing", "1BAD" not in listing())
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
