#!/usr/bin/env python3
"""TESTRUN runs each TEST block in the CPU mode the assembler assumed, and classifies
the stop by the simulator's stop reason.

CI run 49703091195 (Unit Tests job) printed, for apps/asmiigs/tests/unit/37 and 38,
'basic_pass (BRK trap #$DB)' and 'assert_pass (BRK trap #$C9)'.  Two causes:

1. The simulator started every test in emulation mode with 8-bit registers (reset
   state), but the default assembly is native with 16-bit A/X/Y.  'LDA #$00' was
   assembled A9 00 00, the simulator read A9 00 and then took the third byte as BRK,
   whose signature byte was the STP ($DB).
2. TESTRUN guessed the stop kind from the bytes before the stop PC: any stop with $00
   two bytes back was a BRK.  It now uses the simulator's stop_reason.

Also checked: the RTS exit sentinel (RTS resumes one past the pushed address, so the
sentinel pushes $FEFF to land on the STP at $FF00), 8-bit mode via LONGA/LONGI OFF,
a real BRK and its signature, a COP assert failure, and a timeout.
"""
from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
import tempfile

T = "\t"
failures: list[str] = []
HERE = os.path.dirname(os.path.abspath(__file__))


def check(label: str, ok: bool, detail: str = "") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail and not ok else ""))
    if not ok:
        failures.append(label)


def run(asm: str, src_path: str, cwd: str) -> str:
    r = subprocess.run([asm, "-o", os.path.join(cwd, "t.omf"), src_path], cwd=cwd,
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    check(f"{os.path.basename(src_path)} assembles", r.returncode == 0, r.stdout[-400:])
    return r.stdout


def results(path: str) -> list[str]:
    with open(path, encoding="utf-8") as f:
        return [l.strip() for l in f if l.startswith("[")]


def lines(body: list[str]) -> str:
    return "\n".join(T + T + l for l in body) + "\n"


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    a.asmiigs = os.path.abspath(a.asmiigs)
    unit = os.path.join(HERE, "unit")
    with tempfile.TemporaryDirectory() as d:
        # The two unit files from the CI job, run where they write their results.
        for name in ("37_rosetta_runtime_directives.asm", "38_rosetta_runtime_assert_fail.asm"):
            shutil.copy(os.path.join(unit, name), d)
        run(a.asmiigs, os.path.join(d, "37_rosetta_runtime_directives.asm"), d)
        r37 = results(os.path.join(d, "testiigs_results.txt"))
        check("37 basic_pass passes (STP after LDA #$00)", any(l.startswith("[PASS] basic_pass") for l in r37), str(r37))
        check("37 assert_pass passes", any(l.startswith("[PASS] assert_pass") for l in r37), str(r37))
        run(a.asmiigs, os.path.join(d, "38_rosetta_runtime_assert_fail.asm"), d)
        r38 = results(os.path.join(d, "testiigs_results_fail.txt"))
        check("38 assert_fail is the COP assert trap", r38 == ["[FAIL] assert_fail (ASSERT trap COP #$AA)"], str(r38))

        src = os.path.join(d, "modes.asm")
        with open(src, "w") as f:
            f.write(lines([
                "ORG $0300",
                'TEST "rts_exit"', "LDA #$1234", "RTS", "ENDTEST",
                'TEST "zero_then_stp"', "LDX #$0000", "LDY #$00", "STP", "ENDTEST",
                'TEST "assert16"', "LDA #$1234", "ASSERT A == #$1234", "STP", "ENDTEST",
                'TEST "brk_sig"', "LDA #$0001", "BRK $5A", "ENDTEST",
                'TEST "spin"', "BRA *", "ENDTEST",
                "LONGA OFF", "LONGI OFF",
                'TEST "short_regs"', "LDA #$00", "LDX #$00", "ASSERT A == #$00", "STP", "ENDTEST",
                'TESTRUN "modes.txt"',
                "END",
            ]))
        out = run(a.asmiigs, src, d)
        rm = results(os.path.join(d, "modes.txt"))

        def has(prefix: str) -> bool:
            return any(l.startswith(prefix) for l in rm)
        check("RTS reaches the STP sentinel", has("[PASS] rts_exit"), str(rm))
        check("STP after zero immediates passes", has("[PASS] zero_then_stp"), str(rm))
        check("16-bit ASSERT passes", has("[PASS] assert16"), str(rm))
        check("real BRK names its signature", "[FAIL] brk_sig (BRK trap #$5A)" in rm, str(rm))
        check("endless loop times out", "[FAIL] spin (Timeout)" in rm, str(rm))
        check("LONGA/LONGI OFF runs 8-bit", has("[PASS] short_regs"), str(rm))
        check("summary line", "Test execution complete: 4 passed, 2 failed" in out, out[-300:])
    if failures:
        print(f"FAILED: {len(failures)}")
        return 1
    print("OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
