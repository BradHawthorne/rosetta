#!/usr/bin/env python3
"""`--compare` must compare segment content, not realloc slack.  Ledger DSM-04.

`omf_segment_t` carries `data_len` (bytes actually in the segment) and
`data_size` (the capacity `omf_segment_append` doubles, and never zero-fills).
Every comparison site in `compare.c` used the capacity, so the tool compared
uninitialised heap past the end of the content.

That produced a NON-DETERMINISTIC wrong answer, which is the part worth pinning:
two 140-byte OMFs with 0- and 7-byte segments reported 20 and 33 differing bytes
at $0178 and $0FE8, and two identical consecutive runs disagreed.  A test that
only checked "reports some differences" would have passed throughout.

So the assertions are: a file compared with itself is identical, twice running
and with identical output; and two files differing by exactly one instruction
byte report exactly one differing byte -- an exact count the capacity read could
not produce.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

failures: list[str] = []

BASE = ("        LONGA OFF\n        LONGI OFF\n"
        "A       START\n        LDA   #${imm}\n        STA   $C000\n"
        "        RTS\n        END\n")


def check(label: str, ok: bool, detail: str = "") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    args = ap.parse_args()
    for t in ("asmiigs", "deasmiigs"):
        if not Path(getattr(args, t)).exists():
            print(f"SKIP: {t} not present")
            return 0

    tmp = Path(tempfile.mkdtemp(prefix="dsm04_"))

    def run(exe, *a):
        return subprocess.run([exe, *a], capture_output=True, text=True, cwd=tmp)

    for name, imm in (("a", "01"), ("b", "02")):
        (tmp / f"{name}.s").write_text(BASE.replace("{imm}", imm))
        r = run(args.asmiigs, f"{name}.s", "-o", f"{name}.omf")
        if r.returncode != 0:
            print(f"FAIL: assembling {name} -> rc={r.returncode}\n{r.stdout}{r.stderr}")
            return 1

    def compare(x: str, y: str) -> str:
        return run(args.deasmiigs, x, "--compare", y).stdout

    print("DSM-04: a file compared with itself is identical, and stays identical")
    outs = [compare("a.omf", "a.omf") for _ in range(3)]
    check("self-compare reports IDENTICAL", all("IDENTICAL" in o for o in outs),
          [l.strip() for l in outs[0].splitlines() if "differ" in l.lower()][:2])
    check("three consecutive runs agree byte for byte",
          outs[0] == outs[1] == outs[2],
          "runs differ" if not (outs[0] == outs[1] == outs[2]) else "")

    print("\nDSM-04: two files differing by one byte report exactly one")
    out = compare("a.omf", "b.omf")
    check("reports a difference at all", "IDENTICAL" not in out)
    check("reports exactly 1 differing byte",
          "Data differences: 1 byte(s) differ" in out,
          [l.strip() for l in out.splitlines() if "Data differences" in l][:1])
    check("and no size difference", "size diff: +0 bytes" in out,
          [l.strip() for l in out.splitlines() if "size diff" in l][:1])

    print()
    if failures:
        print(f"FAIL: compare_determinism - {len(failures)} assertion(s): {failures}")
        return 1
    print("PASS: compare_determinism - --compare reads content, not capacity")
    return 0


if __name__ == "__main__":
    sys.exit(main())
