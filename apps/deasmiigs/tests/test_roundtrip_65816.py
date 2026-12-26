#!/usr/bin/env python3
"""65816 binaries must round-trip byte-identically without `--native`.  Ledger DSM-01.

`MACHINE 65816` is not a width declaration.  asmiigs's DIR_MACHINE handler calls
`codegen_set_cpu()`, which pins 8-bit emulation for CPU_6502/CPU_65C02 -- the
reason the 6502 round trip has always held -- but for 65816 sets only the target,
leaving asmiigs where it starts: native, 16-bit A/X/Y.  deasmiigs emitted
`MACHINE 65816` and no LONGA/LONGI, so every immediate before the first REP/SEP
re-assembled one byte wider, with exit 0 from both tools.

The compounding half: while `e_flag` is set, `cpu_state_update()` ignores REP/SEP
for M/X, so deasmiigs emitted no width directives for the whole file while
asmiigs honoured every REP/SEP -- a divergence that grows rather than
self-corrects.  Both halves are needed; the pinned repro below only exercises the
first, which is why the random soak is here too.

The corpus is pseudo-random with a FIXED SEED: reproducible, and wide enough that
a regression in either half shows up as several failures rather than one.
"""
from __future__ import annotations

import argparse
import random
import subprocess
import sys
import tempfile
from pathlib import Path

# The ledger's own reproduction: LDA #$0001 / STA $C000 / RTS, decoded 8-bit.
PINNED = bytes([0xA9, 0x01, 0x00, 0x8D, 0x00, 0xC0, 0x60])
# Immediate, then a REP that asmiigs would honour and deasmiigs (in emulation)
# would not -- the second half of the defect.
PINNED_REP = bytes([0xA9, 0x01, 0xC2, 0x30, 0xA9, 0x02, 0xE2, 0x30, 0xA9, 0x03, 0x60])

failures: list[str] = []


def check(label: str, ok: bool, detail: str = "") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--deasmiigs", required=True)
    ap.add_argument("--count", type=int, default=60)
    args = ap.parse_args()
    if not Path(args.deasmiigs).exists():
        print("SKIP: deasmiigs not present")
        return 0

    tmp = Path(tempfile.mkdtemp(prefix="dsm01_"))

    def roundtrip(name: str, blob: bytes) -> tuple[int, str]:
        p = tmp / name
        p.write_bytes(blob)
        r = subprocess.run(
            [args.deasmiigs, name, "--validate", "--format", "binary",
             "--load", "0x0800", "--entry", "0x0800"],
            capture_output=True, text=True, cwd=tmp)
        return r.returncode, r.stdout + r.stderr

    print("DSM-01: the pinned reproductions")
    rc, out = roundtrip("pinned.bin", PINNED)
    check("immediate before the first REP/SEP round-trips", rc == 0,
          [l.strip() for l in out.splitlines() if "Size mismatch" in l or "VALIDATION" in l][:1])
    rc, out = roundtrip("pinned_rep.bin", PINNED_REP)
    check("immediates around REP/SEP round-trip", rc == 0,
          [l.strip() for l in out.splitlines() if "Size mismatch" in l or "VALIDATION" in l][:1])

    print(f"\nDSM-01: {args.count} pseudo-random 65816 binaries (seed 20260829)")
    rng = random.Random(20260829)
    bad = []
    for i in range(args.count):
        blob = bytes(rng.randrange(256) for _ in range(rng.randrange(8, 64)))
        rc, _ = roundtrip(f"r{i:03d}.bin", blob)
        if rc != 0:
            bad.append(i)
    check(f"all {args.count} round-trip byte-identically", not bad,
          f"{len(bad)} failed: {bad[:12]}")

    print()
    if failures:
        print(f"FAIL: roundtrip_65816 - {len(failures)} assertion(s): {failures}")
        return 1
    print("PASS: roundtrip_65816 - the 65816 path round-trips without --native")
    return 0


if __name__ == "__main__":
    sys.exit(main())
