#!/usr/bin/env python3
"""linkiigs --orgmap.  Orchard 6.1 plan item GSOS61-49.

The origin MakeBinIIGS adds is the ORG stamped into each output segment
header.  --orgmap writes that value, one segment per line:

    name $XXXXXX

Zero is a real origin and is written.  The human -m link map is a
different file and is not this list.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

HDR = ("        MACHINE 65816\n"
       "        LONGA   ON\n"
       "        LONGI   ON\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    text = f"  {'PASS' if ok else 'FAIL'}  {label}"
    if detail:
        text += f"   {detail}"
    print(text)
    if not ok:
        failures.append(label)


def run(exe: Path, args: list[str], cwd: Path) -> subprocess.CompletedProcess[str]:
    return subprocess.run([str(exe), *args], cwd=cwd, capture_output=True,
                          text=True, timeout=120)


def assemble(asm: Path, cwd: Path, name: str, source: str) -> bool:
    (cwd / name).write_text(source, encoding="ascii", newline="\n")
    stem = name[:-2] if name.endswith(".s") else name
    result = run(asm, [name, "-o", stem + ".omf"], cwd)
    if result.returncode != 0:
        check(f"assemble {name}", False, (result.stdout + result.stderr)[-400:])
        return False
    return True


def parse_orgmap(text: str) -> list[tuple[str, int]]:
    rows = []
    for line in text.splitlines():
        part = line.split("#", 1)[0].strip()
        if not part:
            continue
        name, addr = part.split()
        if not addr.startswith("$"):
            raise AssertionError(f"origin is not $hex: {line!r}")
        rows.append((name, int(addr[1:], 16)))
    return rows


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--asmiigs", type=Path, required=True)
    parser.add_argument("--linkiigs", type=Path, required=True)
    args = parser.parse_args()

    with tempfile.TemporaryDirectory(prefix="orgmap-") as tmp:
        cwd = Path(tmp)
        ok = assemble(args.asmiigs, cwd, "a.s",
                      HDR + "A START\n        DC.B $11\n        END\n")
        ok = assemble(args.asmiigs, cwd, "b.s",
                      HDR + "B START\n        DC.B $22\n        END\n") and ok
        ok = assemble(args.asmiigs, cwd, "main.s",
                      HDR + "MAIN START\n        DC.B $33\n        END\n") and ok
        if not ok:
            print(f"\n{len(failures)} failure(s)")
            return 1

        linked = run(args.linkiigs, [
            "--load-file",
            "-lseg", "SegA", "-org", "$021000", "a.omf",
            "-lseg", "SegB", "b.omf",
            "--orgmap", "two.map",
            "-o", "two.omf",
        ], cwd)
        check("two load segments link with --orgmap", linked.returncode == 0,
              (linked.stderr or linked.stdout).strip()[:300])
        if linked.returncode == 0 and (cwd / "two.map").is_file():
            rows = parse_orgmap((cwd / "two.map").read_text(encoding="utf-8"))
            check("orgmap lists header ORG, including the unset zero",
                  rows == [("SegA", 0x021000), ("SegB", 0)],
                  rows)
            check("orgmap is not the human link map",
                  "Link Map" not in (cwd / "two.map").read_text(encoding="utf-8"))
        else:
            check("orgmap file was written", False,
                  "missing two.map" if linked.returncode == 0 else "link failed")

        single = run(args.linkiigs, [
            "--load-file", "--orgmap", "one.map", "-o", "one.omf", "main.omf",
        ], cwd)
        check("single segment with no -org links", single.returncode == 0,
              (single.stderr or single.stdout).strip()[:300])
        if single.returncode == 0 and (cwd / "one.map").is_file():
            rows = parse_orgmap((cwd / "one.map").read_text(encoding="utf-8"))
            check("default segment name and ORG 0 are both written",
                  rows == [("MAIN", 0)], rows)
        else:
            check("single-segment orgmap was written", False)

    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
