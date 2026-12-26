#!/usr/bin/env python3
"""A deeply nested flow graph must not kill the process.  Ledger DSM-06.

`trace_code_flow()` recursed on every branch, jump and call target, bounded only
by the number of distinct (address, state) pairs.  4,000 nested branches
survived; 12,000 -- 24 KB of `10 00` -- overflowed the stack and the process
died with exit 127, a zero-byte `.s` on disk and no diagnostic at all.

Two assertions, because "does not crash" is only half of it:

  * the deep input completes and writes output;
  * its output is ~3x the 4,000-branch output, which is what proves the deferred
    targets were actually traced rather than quietly dropped.  A depth cap that
    just gave up would pass the first assertion and fail this one.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

LOAD = 0x0800


def fixture(path: Path, branches: int) -> None:
    # BPL +0, repeated -- each is a distinct branch target, then RTS.
    path.write_bytes(b"\x10\x00" * branches + b"\x60")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--deasmiigs", required=True)
    args = ap.parse_args()
    if not Path(args.deasmiigs).exists():
        print("SKIP: deasmiigs not present")
        return 0

    tmp = Path(tempfile.mkdtemp(prefix="dsm06_"))
    failures: list[str] = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    sizes = {}
    for n in (4000, 12000):
        src = tmp / ("b%d.bin" % n)
        out = tmp / ("b%d.s" % n)
        fixture(src, n)
        r = subprocess.run(
            [args.deasmiigs, str(src), "--cpu", "6502", "--format", "binary",
             "--load", hex(LOAD), "--entry", hex(LOAD), "--clean",
             "-o", str(out)],
            capture_output=True, text=True, cwd=tmp)
        size = out.stat().st_size if out.exists() else 0
        sizes[n] = size
        check("%d nested branches exit 0" % n, r.returncode == 0,
              "rc=%d" % r.returncode)
        check("  ...and write output", size > 0, "%d bytes" % size)

    if sizes.get(4000):
        ratio = sizes[12000] / sizes[4000]
        check("the deep run traced every branch (3x the output, not a cap)",
              2.8 <= ratio <= 3.2, "ratio %.2f" % ratio)

    print()
    if failures:
        print("FAIL: deasmiigs_deep_flow - %d assertion(s): %s"
              % (len(failures), failures))
        return 1
    print("PASS: deasmiigs_deep_flow - deep recursion is bounded, not truncated")
    return 0


if __name__ == "__main__":
    sys.exit(main())
