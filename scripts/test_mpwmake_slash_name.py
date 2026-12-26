#!/usr/bin/env python3
"""An MPW name with `/` is the file the archive spells with `_`.  GSOS61-99.

`/` is an ordinary character in an HFS file name.  GS.OS/Drivers/SCSI.Drivers
holds `SCSI Get Vol_Disk` and `SCSI Set Vol_Disk` on disk, while
SCSIHD.Driver.make lists them as dependencies 'SCSI Get Vol/Disk' and 'SCSI
Set Vol/Disk'.  mpwmake took the `/` as a folder separator and stopped with
"missing dependency SCSI Get Vol/Disk"; make.hd.driver failed the same way.

Checks:
  - a rule depending on 'a Vol/Disk' (on disk `a Vol_Disk`) builds;
  - a name that exists with its `/` (a real sub/file) is still that file.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = "\t\tMACHINE\tM65816\n{0}\t\tPROC\tEXPORT\n\t\tRTL\n\t\tENDP\n\t\tEND\n"

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def run(a, root: Path, mk: str, target: str):
    (root / "Makefile").write_text(mk, encoding="utf-8", newline="\n")
    return subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                           "--target", target, "--root", str(root),
                           "--asmiigs", str(a.asmiigs.resolve()),
                           "--linkiigs", str(a.linkiigs.resolve())],
                          cwd=root, capture_output=True, text=True, timeout=120)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--linkiigs", type=Path, required=True)
    ap.add_argument("--mpwmake", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="mpwmake-slash-") as tmp:
        root = Path(tmp)
        (root / "a.aii").write_text(SRC.format("a"), encoding="ascii", newline="\n")
        (root / "a Vol_Disk").write_text("; included\n", encoding="ascii", newline="\n")
        r = run(a, root, "app ƒ a.aii 'a Vol/Disk'\n\tasmIIGS a.aii -o app\n", "app")
        check("a dependency 'a Vol/Disk' is the file `a Vol_Disk`",
              r.returncode == 0 and (root / "app").is_file(), (r.stderr + r.stdout).strip()[-200:])
        (root / "sub").mkdir()
        (root / "sub" / "f").write_text("; real\n", encoding="ascii", newline="\n")
        r = run(a, root, "app2 ƒ a.aii sub/f\n\tasmIIGS a.aii -o app2\n", "app2")
        check("an existing sub/f is still that file",
              r.returncode == 0 and (root / "app2").is_file(), (r.stderr + r.stdout).strip()[-200:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
