#!/usr/bin/env python3
"""MPW `Echo`, `Quote` and the `dup` alias in a make recipe.  GSOS61-61.

Seven GS/OS makefiles stop at a console command after the link has already
written the product (GS.OS/Drivers/ATalk:
`echo "FileType = $BB  AuxType = $0110" >> {Worksheet}` then
`quote `directory`atalk`).  These print a note for the person running the
build and do not change it.  The eight GSFirmware `.make` files end with
`dup Applesoft ::bin:Applesoft.bin`, which copies the binary into the firmware
`bin` folder.  Apple's own Applesoft.makeout logs that line, and Animation's
makefile prints `Dup Tool037 'system/tools/Tool037'` as the copy command, so
`dup` is Apple's alias for `Duplicate`.

Checks:
  - the recipe runs past `echo` and `quote` to its last command (rc 0);
  - the echo text reaches stdout unchanged, including `$BB` and the two spaces;
  - `>> {Worksheet}` with Worksheet unset goes to stdout, not to a file;
  - `quote `directory`name` prints the working directory followed by the name;
  - `Echo -n` writes no newline;
  - `echo x > file` and `echo y >> file` create and append a file;
  - `dup prog ::bin:prog.bin` copies the bytes into the parent's bin folder;
  - a backquoted command mpwmake does not model is refused, not printed (GSOS61-82 models
    `Date`, `Echo` and `If`/`Else`/`End` besides `Directory`; `Files` stays refused).
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = "        MACHINE 65816\nA START\n        RTL\n        END\n"
MAKE = (
    "prog ƒ a.obj\n"
    "    LinkIIGS -o prog a.obj\n"
    "    echo \"FileType = $BB  AuxType = $0110\" >> {Worksheet}\n"
    "    quote `directory`prog\n"
    "    Echo -n \"no-newline\"\n"
    "    Echo \"|after\"\n"
    "    echo \"line one\" > log.txt\n"
    "    echo more >> log.txt\n"
    "    dup prog ::bin:prog.bin\n"
    "a.obj ƒ a.aii\n"
    "    AsmIIGS a.aii -o a.obj\n"
    "bad ƒ\n"
    "    echo `files`\n"
)

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def run(a, cwd: Path, target: str):
    return subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                           "--target", target, "--root", str(cwd),
                           "--asmiigs", str(a.asmiigs.resolve()),
                           "--linkiigs", str(a.linkiigs.resolve())],
                          cwd=cwd, capture_output=True, text=True, timeout=120)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--linkiigs", type=Path, required=True)
    ap.add_argument("--mpwmake", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="mpwmake-console-") as tmp:
        cwd = Path(tmp) / "work"
        cwd.mkdir()
        (cwd / "a.aii").write_text(SRC, encoding="ascii", newline="\n")
        (cwd / "Makefile").write_text(MAKE, encoding="utf-8", newline="\n")
        r = run(a, cwd, "prog")
        out = r.stdout
        check("the recipe runs to its last command", r.returncode == 0, (r.stderr or out).strip()[-300:])
        check("echo text reaches stdout unchanged", "FileType = $BB  AuxType = $0110\n" in out)
        check(">> {Worksheet} (unset) writes no file", not any(p.name.startswith(">") for p in cwd.iterdir())
              and sorted(p.name for p in cwd.iterdir()) == ["Makefile", "a.aii", "a.obj", "log.txt", "prog"],
              str(sorted(p.name for p in cwd.iterdir())))
        here = str(cwd.resolve())
        check("quote `directory`prog prints the directory then the name",
              any(line.rstrip("\n").endswith("prog") and line.startswith(here) for line in out.splitlines()),
              out[-300:])
        check("Echo -n writes no newline", "no-newline|after\n" in out, repr(out[-120:]))
        log = cwd / "log.txt"
        check("echo > and >> create and append a file",
              log.is_file() and log.read_text(encoding="utf-8") == "line one\nmore\n",
              repr(log.read_text(encoding="utf-8")) if log.is_file() else "missing")
        binf = Path(tmp) / "bin" / "prog.bin"
        check("dup copies the product to ::bin:",
              binf.is_file() and binf.read_bytes() == (cwd / "prog").read_bytes())
        r2 = run(a, cwd, "bad")
        check("a backquoted command mpwmake does not model is refused",
              r2.returncode != 0 and "files" in (r2.stderr + r2.stdout).lower(),
              (r2.stderr or r2.stdout).strip()[-200:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
