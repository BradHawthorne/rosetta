#!/usr/bin/env python3
"""MPW SetFile: a padded OSType file type, and the date options.  Ledger GSOS61-95.

GS.OS/MakeFiles/make.p8 ends `setfile -c pdos -t "FF  " -m . "{workfolder}"ProdosBIN`,
make.atinit `setfile -t 'E2  ' -c 'pdos' {SDsetupfiles}ATINIT`, and make.MSDos runs
`SetFile -m . "{MSDos}"MSDos.equ`.  `"FF  "` is the four-character OSType spelling, hex
padded with blanks (linkiigs reads it the same way, LNK-53); `-m .` sets the modification
date to now.  mpwmake stopped with "unknown file type FF  " and "unsupported SetFile flag -m".

Checks (the file type lands in the .rosetta-meta sidecar):
  - `-t "FF  "` is $FF, `-t 'E2  '` is $E2, `-t "10  "` is $10 (hex, not decimal);
  - `-t "S16 "` is the ProDOS name, $B3;
  - `-m .` and `-d .` are taken and change no byte of the file;
  - `-t "0G  "` is still refused, and so is `-m` with no value.
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
import tempfile
from pathlib import Path

F = "ƒ"
failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def file_type(path: Path):
    side = Path(str(path) + ".rosetta-meta")
    return json.loads(side.read_text(encoding="utf-8")).get("type") if side.is_file() else None


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--mpwmake", type=Path, required=True)
    a = ap.parse_args()

    def make(cwd: Path, recipe: str) -> subprocess.CompletedProcess[str]:
        (cwd / "Make").write_text(f"t {F}\n{recipe}", encoding="utf-8", newline="\n")
        return subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Make",
                               "--target", "t", "--root", str(cwd)],
                              cwd=cwd, capture_output=True, text=True, encoding="utf-8",
                              errors="replace", timeout=60)

    good = [('"FF  "', 0xFF, "make.p8"), ("'E2  '", 0xE2, "make.atinit"),
            ('"10  "', 0x10, "hex, not decimal"), ('"S16 "', 0xB3, "padded name")]
    with tempfile.TemporaryDirectory(prefix="mpwmake-setfile-") as tmp:
        cwd = Path(tmp)
        for i, (spelling, want, note) in enumerate(good):
            name = f"f{i}"
            (cwd / name).write_bytes(b"data")
            r = make(cwd, f"    setfile -c pdos -t {spelling} -m . {name}\n")
            got = file_type(cwd / name)
            check(f"-t {spelling} = ${want:02X} ({note})", r.returncode == 0 and got == want,
                  f"rc={r.returncode} type={got} {(r.stdout + r.stderr).strip()[-120:]}")
        (cwd / "d").write_bytes(b"\x01\x02\x03")
        r = make(cwd, "    SetFile -m . d\n    SetFile -d . -m . d\n")
        check("-m . and -d . run and leave the bytes", r.returncode == 0
              and (cwd / "d").read_bytes() == b"\x01\x02\x03", (r.stdout + r.stderr).strip()[-120:])
        (cwd / "e").write_bytes(b"x")
        r = make(cwd, '    setfile -t "0G  " e\n')
        check('-t "0G  " is refused', r.returncode != 0 and "unknown file type" in r.stdout + r.stderr,
              (r.stdout + r.stderr).strip()[-120:])
        r = make(cwd, "    setfile e -m\n")
        check("-m with no value is refused", r.returncode != 0, (r.stdout + r.stderr).strip()[-120:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
