#!/usr/bin/env python3
"""MPW `AsmIIGS -c`: assemble for its side effects, write no object file.  Ledger GSOS61-83.

GSToolbox/TextEdit/MakeFile:66-70:

    Include.Symbols  ƒ  MakeFile GenerateDump {ToolIncludes}
    	AsmIIGS -c GenerateDump

GenerateDump is INCLUDEs, `DUMP 'Include.Symbols'` and END; the rule's product is the
dump, not an object.  MPW AsmIIGS `-c` checks syntax and writes no object.  asmiigs's own
`-c` means case-sensitive, so mpwmake refused the option and TextEdit's make stopped there
(after GSOS61-82 took it past `Set`).  asmiigs never reads a dump file -- a `LOAD
'Include.Symbols'` re-assembles the sibling GenerateDump -- so the step has to succeed and
leave no object; the dump it writes is asmiigs's own format.

Checks:
  - `AsmIIGS -c GenerateDump` succeeds, writes the DUMP file, and leaves no object file;
  - a `-c` source with an error fails the make;
  - without `-c` the object is still written (`AsmIIGS a.aii` gives a.aii.obj).
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

DUMP_SRC = "Width\tequ\t40\n\tDUMP\t'Include.Symbols'\n\tEND\n"
BAD_SRC = "\tINCLUDE\t'NoSuchFile'\n\tEND\n"   # TextEdit's GenerateDump fails this way
ASM_SRC = "        MACHINE 65816\nA START\n        DC.W $1234\n        END\n"
MAKE = (
    "all ƒ Include.Symbols a.aii.obj\n"
    "Include.Symbols ƒ GenerateDump\n"
    "    AsmIIGS -c GenerateDump\n"
    "a.aii.obj ƒ a.aii\n"
    "    AsmIIGS a.aii\n"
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

    def make(cwd: Path) -> subprocess.CompletedProcess[str]:
        return subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                               "--target", "all", "--root", str(cwd),
                               "--asmiigs", str(a.asmiigs.resolve()),
                               "--linkiigs", str(a.linkiigs.resolve())],
                              cwd=cwd, capture_output=True, text=True, timeout=120)

    for tag, src in (("good", DUMP_SRC), ("bad", BAD_SRC)):
        with tempfile.TemporaryDirectory(prefix="mpwmake-c-") as tmp:
            cwd = Path(tmp)
            (cwd / "GenerateDump").write_text(src, encoding="ascii", newline="\n")
            (cwd / "a.aii").write_text(ASM_SRC, encoding="ascii", newline="\n")
            (cwd / "Makefile").write_text(MAKE, encoding="utf-8", newline="\n")
            r = make(cwd)
            out = (r.stdout + r.stderr).strip()
            objs = sorted(p.name for p in cwd.iterdir()
                          if p.name.lower().startswith("generatedump") and p.name != "GenerateDump")
            if tag == "good":
                check("-c GenerateDump: the make succeeds", r.returncode == 0, out[-200:])
                dump = cwd / "Include.Symbols"
                check("-c GenerateDump: the DUMP file is written",
                      dump.is_file() and dump.read_bytes()[:4] == b"SYM1")
                check("-c GenerateDump: no object file is left", not objs, str(objs))
                check("without -c the object is written", (cwd / "a.aii.obj").is_file())
            else:
                check("-c with an assembly error fails the make (in asmiigs, not on the option)",
                      r.returncode != 0 and "asmiigs exited" in out and "unknown option" not in out,
                      out[-160:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
