#!/usr/bin/env python3
"""Entry-point for CTest + CLI: run every registered differential scenario.

Usage:
  python scripts/differential/run_all.py           # run, report, exit 0/1/3/77
  python scripts/differential/run_all.py --verbose # detailed diff output
  python scripts/differential/run_all.py --discover-emulators
  python scripts/differential/run_all.py --list

CTest integration: a top-level CTest entry invokes this script and
asserts zero failures, with exit 77 when optional behavioral evidence is absent.
Explicit configuration errors and missing required proofs fail. When scenarios
(from M1 round-trips or community bug reports), they register here
and become automatic CI gates.
"""

from __future__ import annotations

import argparse
import os
import sys
from pathlib import Path

# Ensure the parent directory is on sys.path when invoked as a script
if __package__ is None:
    sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
    from differential.scenario import (
        run_all, run_all_with_proof_summary, registered_scenarios, ProofLevel,
    )
    from differential.emulator import (describe_discovery, EmulatorConfigError,
                                       GssquaredDriver, require_gssquared)
    from differential.scenarios_smoke import register_smoke_scenarios
else:
    from .scenario import (
        run_all, run_all_with_proof_summary, registered_scenarios, ProofLevel,
    )
    from .emulator import (describe_discovery, EmulatorConfigError, GssquaredDriver,
                           require_gssquared)
    from .scenarios_smoke import register_smoke_scenarios


def main() -> int:
    ap = argparse.ArgumentParser(description="Rosetta differential test harness")
    ap.add_argument("--verbose", "-v", action="store_true",
                    help="Emit per-scenario detail output")
    ap.add_argument("--discover-emulators", action="store_true",
                    help="Report detected emulators and exit")
    ap.add_argument("--list", action="store_true",
                    help="List registered scenarios and exit")
    ap.add_argument("--require-proofs", metavar="LEVEL=N", action="append",
                    default=[],
                    help=("Require at least N non-skipped scenarios at the "
                          "given proof level (see scripts/differential/README.md). "
                          "Levels: infrastructure, ratchet, byte-diff, "
                          "process-equiv, behavioral.  May be repeated. "
                          "N must be a non-negative integer. "
                          "Example: --require-proofs byte-diff=1 --require-proofs behavioral=1"))
    args = ap.parse_args()

    if args.discover_emulators:
        print(describe_discovery())
        return 0

    # Load built-in smoke-test scenarios
    register_smoke_scenarios()

    if args.list:
        for s in registered_scenarios():
            print(f"{s.name}\t{s.method.value}\t{s.proof_level.value}\t{s.description}")
        return 0

    scenarios = registered_scenarios()
    if not scenarios:
        print("FAIL: No scenarios registered; no evidence collected. "
              "See scripts/differential/scenarios_smoke.py")
        return 1

    # An explicit invalid emulator must not hide behind an absent image: the
    # scenario's fixture check otherwise skips before emulator discovery runs.
    if os.environ.get("ROSETTA_EMULATOR_GSSQUARED"):
        try:
            GssquaredDriver.detect()
        except EmulatorConfigError as error:
            print(f"FAIL: emulator misconfigured: {error}")
            return 1

    # Parse --require-proofs requirements
    requirements: dict[str, int] = {}
    valid_levels = {lvl.value for lvl in ProofLevel}
    for spec in args.require_proofs:
        if "=" not in spec:
            print(f"ERROR: --require-proofs expects LEVEL=N, got: {spec!r}", file=sys.stderr)
            return 2
        level, _, count_str = spec.partition("=")
        level = level.strip().lower()
        if level not in valid_levels:
            print(f"ERROR: unknown proof level {level!r}; valid: {sorted(valid_levels)}",
                  file=sys.stderr)
            return 2
        try:
            required_count = int(count_str)
        except ValueError:
            print(f"ERROR: --require-proofs {level}=? expects integer, got {count_str!r}",
                  file=sys.stderr)
            return 2
        if required_count < 0:
            print(
                f"ERROR: --require-proofs {level}=? requires a non-negative integer, "
                f"got {required_count}",
                file=sys.stderr,
            )
            return 2
        requirements[level] = required_count

    # Ledger INT-10/INT-20: one switch, set on the machine that has the oracle,
    # makes the behavioural gate mandatory.  Without this the emulator scenario
    # must not be bypassable by an explicit behavioral=0 requirement. Optional
    # missing evidence returns a genuine skip below, never an infrastructure pass.
    if require_gssquared():
        requirements[ProofLevel.BEHAVIORAL.value] = max(
            1, requirements.get(ProofLevel.BEHAVIORAL.value, 0))
        print("ROSETTA_REQUIRE_GSSQUARED is set: requiring "
              f"{requirements[ProofLevel.BEHAVIORAL.value]} non-skipped behavioral scenario(s)")

    print(f"Running {len(scenarios)} differential scenario(s)...")
    summary = run_all_with_proof_summary(verbose=args.verbose)
    passed = summary["passed"]
    failed = summary["failed"]
    skipped = summary["skipped"]
    by_level = summary["by_proof_level"]
    print()
    print(f"Result: {passed} passed, {failed} failed, {skipped} skipped")
    print("By proof level:")
    for level, counts in by_level.items():
        print(f"  {level:15}  pass={counts['pass']}  fail={counts['fail']}  skip={counts['skip']}")

    # Enforce proof-level requirements (ISSUE-004)
    shortfalls: list[str] = []
    for level, required in requirements.items():
        actual_pass = by_level[level]["pass"]
        if actual_pass < required:
            shortfalls.append(
                f"proof-level '{level}' requires {required} passing, got {actual_pass}"
            )

    if failed != 0:
        return 1
    if shortfalls:
        print()
        print("acceptance-grade proof requirements NOT met:")
        for s in shortfalls:
            print(f"  {s}")
        print("(A green 'passed' count doesn't imply real reference-GS/OS validation.  "
              "See scripts/differential/README.md.)")
        return 3

    if by_level[ProofLevel.BEHAVIORAL.value]["pass"] == 0:
        print("SKIP: no behavioral scenario passed; infrastructure checks do not "
              "establish guest behavior. Supply ROSETTA_BOOT_IMAGE and a runnable "
              "GSSquared-fork; set ROSETTA_REQUIRE_GSSQUARED=1 to require this proof.")
        return 77
    return 0


if __name__ == "__main__":
    sys.exit(main())
