#!/usr/bin/env python3
"""A crt0 C program that returns from main is not "crashed".  Ledger LOOPA-12.

Audit A38: crt0.s ends main with SANEShutDown and an inline QuitGS.  On an
image whose SYSTEM/START is the program, GS/OS then runs code whose
stack-entry calls fail ($0011, $0061, $004F); GSDIAG keeps the last error for
the whole run, the run ends status=GSOS_ERROR, and run_to_prompt reported
exit_reason=crashed for a program whose ten result bytes were all correct.

This builds fixtures/crt0_exit/prog.c three ways with the tree's own
toolchain, installs each as SYSTEM/START on a private copy of the boot image,
and runs it through GssquaredDriver.run_to_prompt:

  returns from main  -> exited, the ten bytes match the model below, and the
                        post-exit GS/OS errors are recorded, not discarded
  BRK after storing  -> crashed (negative control: a crash stays a crash)
  spins after storing-> prompt-reached, NOT exited (no exit happened)

Returns 77 when the emulator or boot image is absent;
ROSETTA_REQUIRE_GSSQUARED=1 makes that a failure.
"""
from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from emulator import (EmulatorConfigError, GssquaredDriver,  # noqa: E402
                      REQUIRE_ENV, require_gssquared)

PROG = HERE / "fixtures" / "crt0_exit" / "prog.c"


def expected_bytes() -> bytes:
    """An independent model of prog.c's arithmetic (C long = 32-bit signed)."""
    total, count, x, prod = 0, 0, 0, 1
    for i in range(20):
        total += i * 100003
        count += 1
        x ^= (i * 7 + 3) & 0xFF
        prod = (prod * 31 + i) % 1000003
    total += sum(i * i for i in range(1, 31))
    t = total & 0xFFFFFFFF
    return bytes([t & 0xFF, (t >> 8) & 0xFF, (t >> 16) & 0xFF, (t >> 24) & 0xFF,
                  count & 0xFF, x & 0xFF, prod & 0xFF, (prod >> 8) & 0xFF,
                  (prod >> 16) & 0xFF, 0x5A])


def _skip(msg: str) -> int:
    if require_gssquared():
        print(f"FAIL: crt0_exit_verdict - {msg} [{REQUIRE_ENV} is set]")
        return 1
    print(f"SKIP: crt0_exit_verdict - {msg} [set {REQUIRE_ENV}=1 to make this a failure]")
    return 77


def _run(cmd: list[str]) -> None:
    proc = subprocess.run(cmd, capture_output=True, text=True)
    if proc.returncode != 0:
        raise RuntimeError(f"{' '.join(cmd)} -> rc={proc.returncode}\n"
                           f"{proc.stdout}{proc.stderr}")


def main() -> int:
    ap = argparse.ArgumentParser()
    for tool in ("cciigs", "asmiigs", "linkiigs", "diskiigs"):
        ap.add_argument(f"--{tool}", required=True)
    ap.add_argument("--stdlib", required=True, help="directory holding crt0.omf and rt.omf")
    ap.add_argument("--image", default=os.environ.get("ROSETTA_BOOT_IMAGE"))
    args = ap.parse_args()

    try:
        exe = GssquaredDriver.detect()
    except EmulatorConfigError as e:
        print(f"FAIL: crt0_exit_verdict - {e}")
        return 1
    if not exe:
        return _skip("GSSquared.exe not found")
    base = Path(args.image) if args.image else Path(
        os.environ.get("ROSETTA_BOOT_IMAGE", ""))
    if not base.is_file():
        return _skip(f"boot image not present ({base}); set ROSETTA_BOOT_IMAGE")

    stdlib = Path(args.stdlib)
    want = expected_bytes()
    failures: list[str] = []

    def check(label: str, ok: bool, detail: str = "") -> None:
        print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
        if not ok:
            failures.append(label)

    with tempfile.TemporaryDirectory(prefix="rosetta-crt0-exit-") as tmp:
        work = Path(tmp)
        results = {}
        for variant, define in (("return", None), ("brk", "END_BRK"), ("spin", "END_SPIN")):
            s, o, s16 = (work / f"{variant}{ext}" for ext in (".s", ".o", ".s16"))
            image = work / f"{variant}.po"
            try:
                _run([args.cciigs] + ([f"-D{define}"] if define else [])
                     + [str(PROG), "-o", str(s)])
                _run([args.asmiigs, str(s), "-o", str(o)])
                _run([args.linkiigs, "--format", "s16", "-o", str(s16),
                      str(stdlib / "crt0.omf"), str(o), str(stdlib / "rt.omf")])
                shutil.copyfile(base, image)
                _run([args.diskiigs, "delete", str(image), "SYSTEM/START"])
                _run([args.diskiigs, "add", str(image), str(s16), "SYSTEM/START", "B3", "0000"])
            except RuntimeError as e:
                print(f"FAIL: crt0_exit_verdict - building the {variant} fixture: {e}")
                return 1
            state = GssquaredDriver().run_to_prompt(
                image, timeout_seconds=120, deterministic=True, frames=900,
                capture_memory=[(0xE11E00, 10)])
            results[variant] = state
            gsdiag = state.telemetry.get("gsdiag") or {}
            print(f"  [{variant}] exit_reason={state.exit_reason} status={gsdiag.get('status')} "
                  f"gsos_err=${gsdiag.get('gsos_error', 0):04X} brk={gsdiag.get('brk')} "
                  f"bytes={state.memory_regions.get('E11E00:10', b'').hex()}")
            diag = (state.telemetry.get("diagnostics") or {}).get("directory")
            if diag and Path(diag).is_dir() and str(Path(diag)).startswith(tempfile.gettempdir()):
                # Expected failures (brk) retain a private directory; consumed here.
                shutil.rmtree(diag, ignore_errors=True)

        ret, brk, spin = results["return"], results["brk"], results["spin"]
        exit_info = ret.telemetry.get("program_exit") or {}
        check("a program that returns from main is exited, not crashed (A38)",
              ret.exit_reason == "exited" and ret.success,
              f"{ret.exit_reason}: {ret.error[:120]}")
        check("its ten result bytes match the model",
              ret.memory_regions.get("E11E00:10") == want,
              f"want {want.hex()}")
        check("the post-exit GS/OS errors are recorded, not discarded",
              bool(exit_info.get("explained")) and len(exit_info.get("post_exit_gsos_errors") or []) >= 1,
              str(exit_info)[:160])
        check("negative control: BRK after storing is still crashed",
              brk.exit_reason == "crashed" and not brk.success,
              f"{brk.exit_reason}")
        check("negative control: BRK variant stored the same bytes",
              brk.memory_regions.get("E11E00:10") == want)
        check("control: a program that never exits is not reported as exited",
              spin.exit_reason == "prompt-reached" and "program_exit" not in spin.telemetry,
              f"{spin.exit_reason}")

    print()
    if failures:
        print(f"FAIL: crt0_exit_verdict - {len(failures)}: {failures}")
        return 1
    print("PASS: crt0_exit_verdict - a correctly exiting crt0 program is exited; "
          "a crash is still a crash")
    return 0


if __name__ == "__main__":
    sys.exit(main())
