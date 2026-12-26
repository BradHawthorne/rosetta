#!/usr/bin/env python3
"""Synthetic census controls for GSOS61-48.

The controls always run.  They use owned bytes only.

- An identical pair has zero differing bytes.
- Flipping one byte makes the identity check fail.
- A pre-wave report is refused whether or not the bytes match.
- A re-bless with no byte or record explanation is refused.

The Apple census is not run.  There is no g61.py in this tree, and the
historical differing-byte budgets are not copied.  When GSOS_SRC,
ROSETTA_GSOS_REFERENCE, or ROSETTA_GSOS_CENSUS_BUDGET is absent, the
script exits 77 after the controls.  A budget file that is present must
be JSON with a non-empty "explanation".  It is not applied to a baseline.
"""
from __future__ import annotations

import json
import os
import sys
from pathlib import Path


def differing(left: bytes, right: bytes) -> int:
    width = max(len(left), len(right))
    count = 0
    for index in range(width):
        left_byte = left[index:index + 1]
        right_byte = right[index:index + 1]
        if left_byte != right_byte:
            count += 1
    return count


def accept_report(generation: str, left: bytes, right: bytes) -> bool:
    """A pre-wave tool matches neither identity nor bytes."""
    if generation == "pre-wave":
        return False
    return differing(left, right) == 0


def bless(explanation: str) -> None:
    text = explanation.strip()
    if not text:
        raise ValueError("re-bless rejected: no byte or record explanation")


def controls() -> list[str]:
    failures: list[str] = []
    base = bytes((0x00, 0x01, 0x02, 0x03))
    if differing(base, base) != 0:
        failures.append("identical bytes were counted as different")
    planted = bytearray(base)
    planted[2] ^= 0xFF
    if differing(base, bytes(planted)) != 1:
        failures.append("a planted byte was not counted")
    if accept_report("current", base, bytes(planted)):
        failures.append("a planted byte passed the identity check")
    if accept_report("pre-wave", base, base):
        failures.append("a pre-wave tool passed on identical bytes")
    if accept_report("pre-wave", base, bytes(planted)):
        failures.append("a pre-wave tool passed on differing bytes")
    if accept_report("current", base, base) is not True:
        failures.append("identical current bytes were refused")
    try:
        bless("")
    except ValueError:
        pass
    else:
        failures.append("a re-bless with no explanation was accepted")
    try:
        bless("GSOS61-44 SUPER changed records; this run does not re-bless")
    except ValueError:
        failures.append("a re-bless that names the record change was refused")
    return failures


def main() -> int:
    failures = controls()
    if failures:
        print("FAIL  census controls")
        for item in failures:
            print(f"  {item}")
        return 1
    print("PASS  census controls")
    source = os.environ.get("GSOS_SRC", "")
    reference = os.environ.get("ROSETTA_GSOS_REFERENCE", "")
    budget = os.environ.get("ROSETTA_GSOS_CENSUS_BUDGET", "")
    ready = (bool(source) and Path(source).is_dir()
             and bool(reference) and bool(budget) and Path(budget).is_file())
    if not ready:
        print("SKIP  GSOS_SRC, ROSETTA_GSOS_REFERENCE, or a re-measured "
              "budget is absent.  No Apple census was run.")
        return 77
    try:
        record = json.loads(Path(budget).read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        print(f"FAIL  census budget is not JSON  {exc}")
        return 1
    explanation = ""
    if isinstance(record, dict):
        explanation = str(record.get("explanation", ""))
    try:
        bless(explanation)
    except ValueError as exc:
        print(f"FAIL  {exc}")
        return 1
    print("PASS  census budget names its explanation.  Baselines were not rewritten.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
