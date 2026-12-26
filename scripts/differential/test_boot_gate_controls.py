#!/usr/bin/env python3
"""The behavioural boot gate must FAIL against a fake emulator.  Ledger LOOPA-09.

Audit A41: `differential_harness` (scenario gssquared_boot_behavioral) passed
against a six-line printf program -- "prompt-reached, shr_hash matches
golden" in 0.27 s, with and without ROSETTA_REQUIRE_GSSQUARED=1 -- because
every input to its verdict was text on stdout and the golden hash is a
constant in scenarios_smoke.py.  Nothing read the spike_e1.bin the real
emulator writes, and nothing compared the emulator's identity with anything
(INT-16's acceptance criterion).

This runs run_all.py with ROSETTA_EMULATOR_GSSQUARED pointed at the fake
(fakes/fake_gssquared.c) in each of its modes and requires a FAILURE every
time, with and without ROSETTA_REQUIRE_GSSQUARED.  It needs no real
emulator: the fake reads no image, so a minimal valid ProDOS-shaped volume
built here is enough to get past the driver's image validation.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
RUN_ALL = HERE / "run_all.py"
REPO = HERE.parents[1]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--fake", required=True, type=Path)
    args = ap.parse_args()
    if not args.fake.is_file():
        print(f"FAIL: --fake {args.fake} is not a file")
        return 1

    failures: list[str] = []
    with tempfile.TemporaryDirectory(prefix="rosetta-bootgate-") as tmp:
        image = Path(tmp) / "volume.po"
        disk = bytearray(143360)
        disk[0x404] = 0xF0            # storage_type $F: a volume directory key block
        image.write_bytes(disk)
        # The driver keeps a failing run's private directory as evidence; keep
        # those inside this fixture's own temp root so they go with it.
        scratch = Path(tmp) / "tmp"
        scratch.mkdir()

        reasons = {
            "transcript": "does not describe the executable",   # identity binding
            "selfpins": "wrote no spike_e1.bin",                # artifact binding
            "silent": "never entered headless mode",
            "crash": "",
        }
        for mode, reason in reasons.items():
            for require in ("", "1"):
                env = dict(os.environ)
                env.update({"ROSETTA_EMULATOR_GSSQUARED": str(args.fake),
                            "ROSETTA_FAKE_GSQ_MODE": mode,
                            "ROSETTA_BOOT_IMAGE": str(image),
                            "TMP": str(scratch), "TEMP": str(scratch)})
                env.pop("ROSETTA_REQUIRE_GSSQUARED", None)
                if require:
                    env["ROSETTA_REQUIRE_GSSQUARED"] = require
                proc = subprocess.run([sys.executable, "-I", str(RUN_ALL), "-v"],
                                      cwd=str(REPO), env=env, capture_output=True,
                                      text=True, timeout=300)
                out = (proc.stdout or "") + (proc.stderr or "")
                label = (f"fake emulator ({mode}) fails the boot gate"
                         + (" under ROSETTA_REQUIRE_GSSQUARED=1" if require else ""))
                ok = proc.returncode == 1 and "[FAIL]" in out and reason in out
                print(f"  {'PASS' if ok else 'FAIL'}  {label}: rc={proc.returncode} (want 1)")
                for line in out.splitlines():
                    if "gssquared_boot_behavioral" in line:
                        print(f"        {line.strip()[:200]}")
                if not ok:
                    failures.append(label)
                    print("        " + "\n        ".join(out.strip().splitlines()[-12:]))

    print()
    if failures:
        print(f"FAIL: differential_harness fake controls - {len(failures)}: {failures}")
        return 1
    print("PASS: differential_harness fake controls - every fake emulator fails the "
          "behavioural boot gate")
    return 0


if __name__ == "__main__":
    sys.exit(main())
