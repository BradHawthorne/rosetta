#!/usr/bin/env python3
"""MakeBinIIGS takes APW's own command line.  GSOS61-53.

Every MakeBinIIGS line in the GS/OS 6.0.1 makefiles is in APW's syntax:
``-org ADDR`` sets the load address (16 lines, e.g. NetBoot/Boot
``MakeBinIIGS -org $800 boot``), ``-t TYPE`` sets the ProDOS file type
(4 lines, e.g. NetBoot/Selector ``MakeBinIIGS -t $FF Selector.System``),
and a single file with no ``-o`` is converted in place (8 lines; the
Boot rule's target is ``boot`` and MakeBinIIGS is its last step).
makebiniigs.py took only ``ORG=``, had no ``-t``, and required an
output, so ``-org $800`` read ``$800`` as the input file.

Checks, on a one-segment load file whose first word is the address of
its third byte:
  - ``-org $2000 one.lnk -o out`` writes 02 20 11;
  - ``-org $800 two.lnk`` rewrites two.lnk in place as 02 08 11;
  - ``-t $FF`` stamps the output's ``.rosetta-meta`` type 255, the record
    mpwmake's SetFile writes;
  - mpwmake runs the Boot rule's shape, LinkIIGS then
    ``MakeBinIIGS -org $800 boot``, and the target is that binary;
  - ``-org`` without a value, and an unparsable ``-t``, are errors.
"""
from __future__ import annotations

import argparse
import json
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HDR = ("        MACHINE 65816\n"
       "        LONGA   ON\n"
       "        LONGI   ON\n")
SOURCE = HDR + "A START\n        DC.W HERE\nHERE    DC.B $11\n        END\n"

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    text = f"  {'PASS' if ok else 'FAIL'}  {label}"
    if detail:
        text += f"   {detail}"
    print(text)
    if not ok:
        failures.append(label)


def run(argv: list[str], cwd: Path) -> subprocess.CompletedProcess[str]:
    return subprocess.run(argv, cwd=cwd, capture_output=True, text=True, timeout=120)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--asmiigs", type=Path, required=True)
    parser.add_argument("--linkiigs", type=Path, required=True)
    parser.add_argument("--makebin", type=Path, required=True)
    parser.add_argument("--mpwmake", type=Path, required=True)
    args = parser.parse_args()
    for name in ("asmiigs", "linkiigs", "makebin", "mpwmake"):
        setattr(args, name, getattr(args, name).resolve())

    def makebin(cwd: Path, argv: list[str]) -> subprocess.CompletedProcess[str]:
        return run([sys.executable, str(args.makebin), *argv], cwd)

    with tempfile.TemporaryDirectory(prefix="makebin-apw-") as tmp:
        cwd = Path(tmp)
        (cwd / "a.s").write_text(SOURCE, encoding="ascii", newline="\n")
        r = run([str(args.asmiigs), "a.s", "-o", "a.omf"], cwd)
        if r.returncode != 0:
            check("assemble a.s", False, (r.stdout + r.stderr)[-400:])
            return 1
        r = run([str(args.linkiigs), "--load-file", "-o", "one.lnk", "a.omf"], cwd)
        if r.returncode != 0:
            check("link one.lnk", False, (r.stdout + r.stderr)[-400:])
            return 1

        r = makebin(cwd, ["-org", "$2000", "one.lnk", "-o", "out"])
        check("-org $2000 with -o", r.returncode == 0, (r.stderr or "").strip()[:200])
        if r.returncode == 0:
            got = (cwd / "out").read_bytes()
            check("-org is the load address added", got == bytes([0x02, 0x20, 0x11]), got.hex())

        shutil.copy(cwd / "one.lnk", cwd / "two.lnk")
        r = makebin(cwd, ["-org", "$800", "two.lnk"])
        check("one file and no -o converts in place", r.returncode == 0,
              (r.stderr or "").strip()[:200])
        if r.returncode == 0:
            got = (cwd / "two.lnk").read_bytes()
            check("the input became the binary", got == bytes([0x02, 0x08, 0x11]), got.hex())

        r = makebin(cwd, ["-t", "$FF", "-org", "$2000", "one.lnk", "-o", "typed"])
        check("-t $FF", r.returncode == 0, (r.stderr or "").strip()[:200])
        meta = cwd / "typed.rosetta-meta"
        if r.returncode == 0:
            info = json.loads(meta.read_text(encoding="utf-8")) if meta.is_file() else {}
            check("-t stamps the file type", info.get("type") == 0xFF, str(info))
            got = (cwd / "typed").read_bytes()
            check("-t leaves the bytes alone", got == bytes([0x02, 0x20, 0x11]), got.hex())

        r = makebin(cwd, ["one.lnk", "-o", "x1", "-org"])
        check("-org without a value is an error", r.returncode != 0)
        r = makebin(cwd, ["-t", "BOGUS", "one.lnk", "-o", "x2"])
        check("an unparsable -t is an error", r.returncode != 0)

        (cwd / "Makefile").write_text(
            "boot ƒ a.omf\n"
            "    LinkIIGS --load-file -o boot a.omf\n"
            "    MakeBinIIGS -org $800 boot\n",
            encoding="utf-8", newline="\n")
        r = run([sys.executable, str(args.mpwmake), "--file", "Makefile", "--target", "boot",
                 "--root", str(cwd), "--asmiigs", str(args.asmiigs),
                 "--linkiigs", str(args.linkiigs), "--makebin", str(args.makebin)], cwd)
        check("mpwmake runs the NetBoot Boot rule shape", r.returncode == 0,
              (r.stderr or r.stdout).strip()[-300:])
        if r.returncode == 0:
            got = (cwd / "boot").read_bytes()
            check("the target is the binary at $800", got == bytes([0x02, 0x08, 0x11]), got.hex())

    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
