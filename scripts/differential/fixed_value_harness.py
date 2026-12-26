#!/usr/bin/env python3
"""Runtime VALUE-harness for the -ffixed fixed-point runtime (audit #86, item 3).

Closes the fixed-point *value* test on OUR gssquared oracle.  The source-level
guard in ``stdlib/runtime/check_rt_fixed_transcendentals.cmake`` proves the
16x16->32 multiply has the non-truncating STRUCTURE (`ROL _mah` / `ADC _mah`);
this harness proves the multiply computes the correct VALUE on real 65816
silicon, and would catch a regression to the truncating form that the structural
guard could miss (e.g. a differently-shaped but still-wrong multiply).

What it does
------------
1. Assemble the fixture (``fixtures/fmul_value.s``) and the shipped runtime
   (``stdlib/runtime/rt_fixed.s``) with asmiigs, link them to a flat binary at
   $7E0000 with linkiigs.  The fixture calls the REAL ``~FMUL`` from rt_fixed.s.
2. Inject + run that binary in gssquared headless
   (``A2GSPU_RUN_BIN=<bin>@7E0000  A2GSPU_RUN_BOOT=0``) and assert the computed
   product byte-for-byte via ``A2GSPU_ASSERT="peek:<addr> == <value>"``.
3. POSITIVE run: 256.0 x 1/256 = 1.0 must land as $00010000 at $E11E00.
   NEGATIVE control: asserting the pre-fix BROKEN value ($00000000) must make
   gssquared exit non-zero - proving the harness actually distinguishes a wrong
   product from a right one, not just that the program ran.

What counts as a pass (ledger LOOPA-09 / LOOPX-01)
--------------------------------------------------
Text on stdout is not evidence: a transcript-only fake printed every line this
harness used to read and passed it (audit A21).  A run counts only when all of
these hold, and each is checked independently:

  * the emulator's ``A2GSPU PINS:`` line names, as exe=, the house-FNV of the
    executable this harness launched (recomputed here over the file);
  * it reports injecting exactly the binary's size, and did not refuse it;
  * it wrote ``spike_e1.bin`` + ``.meta.json`` into this run's private
    A2GSPU_OUT_DIR, and both hashes recompute over the documented ranges;
  * the product read OUT OF THAT ARTIFACT at E1:1E00 is $00010000 -- a value
    check that does not depend on the emulator's own assert evaluator;
  * GSDIAG says status=OK rc=0 gate=PASS brk=0, the asserts say ALL PASS, the
    process exited 0, and the final PC sits on a ``BRA *`` (80 FE) inside the
    injected image -- so a program that stores the right bytes and then BRKs
    or jumps wild FAILS (audit A42).

Every run gets a fresh private working directory that is also its
A2GSPU_OUT_DIR, with A2GSPU_BRAM=default (no BRAM file read or written), so
nothing is written beside the emulator and concurrent runs cannot share state
(audit A43-A46).  A failing run keeps that directory and names it.

Outcomes
--------
  0   PASS (the value, the negative control and the evidence above)
  77  GSSquared is not present on this machine -- a declared CTest skip
      (SKIP_RETURN_CODE 77).  ``ROSETTA_REQUIRE_GSSQUARED`` makes it a failure.
  1   anything else: a wrong value, an emulator that is present but did not
      run the binary, crashed, refused it, or left no evidence; a nonexistent
      ROSETTA_EMULATOR_GSSQUARED (misconfiguration, ledger INT-16); a missing
      toolchain input.

Usage (see CMakeLists.txt ``rt_fixed_fmul_value`` add_test)::

    python fixed_value_harness.py \
        --asmiigs  <asmiigs.exe> \
        --linkiigs <linkiigs.exe> \
        --rt-fixed <stdlib/runtime/rt_fixed.s> \
        --fixture  <scripts/differential/fixtures/fmul_value.s> \
        --workdir  <build/rt_fixed_fmul> \
        [--gssquared <GSSquared.exe>]
"""

from __future__ import annotations

import argparse
import re
import shutil
import subprocess
import sys
import tempfile
from dataclasses import dataclass
from pathlib import Path

# Reuse the vetted gssquared discovery + ucrt64-PATH child env (the launch gotcha
# that makes GSSquared.exe die 0xC0000135 without the msys2 runtime DLLs).
sys.path.insert(0, str(Path(__file__).resolve().parent))
from emulator import (EmulatorConfigError, GssquaredDriver,  # noqa: E402
                      REQUIRE_ENV, parse_pins, pins_identity_problem,
                      read_e1_artifact, require_gssquared)

LOAD_ADDR = 0x7E0000                 # gssquared A2GSPU_RUN_BIN default load/exec
RESULT_ADDR = 0xE11E00               # where the fixture stores the 16.16 product
SPIKE_FRAMES = 6                     # a few frames is ample; the fixture then spins
EXPECTED_PRODUCT = bytes([0x00, 0x00, 0x01, 0x00])   # $00010000 little-endian

# 256.0 x 1/256 = 1.0 = raw $00010000, stored little-endian at RESULT_ADDR:
#   E11E00=$00 E11E01=$00 E11E02=$01 E11E03=$00
POSITIVE_ASSERT = (
    "peek:E11E00 == 0; peek:E11E01 == 0; peek:E11E02 == 1; peek:E11E03 == 0"
)
# The pre-fix BROKEN multiply stored $00000000 -> E11E02 would be 0, not 1.
NEGATIVE_ASSERT = "peek:E11E02 == 0"

GSDIAG = re.compile(r"^GSDIAG:\s*status=(\S+)\s+rc=(-?\d+)\s+gate=(\S+)"
                    r".*?\bbrk=(\d+)", re.M)


def _skip(msg: str) -> int:
    """GSSquared is absent: a declared skip (77), or a failure under REQUIRE."""
    if require_gssquared():
        print(f"FAIL: rt_fixed_fmul_value - {msg} "
              f"[{REQUIRE_ENV} is set, so a missing oracle is a failure]")
        return 1
    print(f"SKIP: rt_fixed_fmul_value - {msg} "
          f"[set {REQUIRE_ENV}=1 to make this a failure]")
    return 77


def _fail(msg: str) -> int:
    print(f"FAIL: rt_fixed_fmul_value - {msg}")
    return 1


def _run_tool(cmd: list[str], what: str) -> tuple[int, str]:
    proc = subprocess.run(cmd, capture_output=True, text=True)
    out = (proc.stdout or "") + (proc.stderr or "")
    if proc.returncode != 0:
        print(f"[{what}] rc={proc.returncode}\n{out}")
    return proc.returncode, out


def build_binary(asmiigs: Path, linkiigs: Path, rt_fixed: Path,
                 fixture: Path, workdir: Path) -> Path | None:
    """Assemble fixture + rt_fixed.s, link a flat binary at $7E0000. None on error."""
    workdir.mkdir(parents=True, exist_ok=True)
    fixture_omf = workdir / "fmul_value.omf"
    rt_omf = workdir / "rt_fixed.omf"
    out_bin = workdir / "fmul_value.bin"

    rc, _ = _run_tool([str(asmiigs), str(fixture), "-o", str(fixture_omf)],
                      "asm fixture")
    if rc != 0 or not fixture_omf.exists():
        return None
    # rt_fixed.s emits benign "BRA out of range, using BRL" warnings (rc still 0).
    rc, _ = _run_tool([str(asmiigs), str(rt_fixed), "-o", str(rt_omf)],
                      "asm rt_fixed")
    if rc != 0 or not rt_omf.exists():
        return None
    # Fixture OMF FIRST so its _start segment is placed at the base ($7E0000).
    rc, _ = _run_tool(
        [str(linkiigs), "--format", "binary", "--base", hex(LOAD_ADDR),
         "-o", str(out_bin), str(fixture_omf), str(rt_omf)],
        "link")
    if rc != 0 or not out_bin.exists():
        return None
    return out_bin


@dataclass
class Run:
    rc: int | None
    out: str
    out_dir: Path


def run_assert(exe: Path, binary: Path, assert_spec: str) -> Run:
    """Inject+run the binary in a private working dir == A2GSPU_OUT_DIR."""
    out_dir = Path(tempfile.mkdtemp(prefix="rosetta_fvh_"))
    env = GssquaredDriver._spawn_env()          # ucrt64 DLLs on PATH, A2GSPU_* stripped
    env["A2GSPU_OUT_DIR"] = str(out_dir)        # artifacts here, never beside the exe
    env["A2GSPU_BRAM"] = "default"              # no ./gs2-bram.bin read or written
    env["A2GSPU_SPIKE_FRAMES"] = str(SPIKE_FRAMES)
    env["A2GSPU_RUN_BIN"] = f"{binary.resolve()}@{LOAD_ADDR:X}"
    env["A2GSPU_RUN_BOOT"] = "0"                # inject immediately; no disk/GS-OS needed
    env["A2GSPU_ASSERT"] = assert_spec
    cmd = [str(exe), "-p", "5", "-n"]           # IIgs platform, headless
    try:
        proc = subprocess.run(cmd, cwd=str(out_dir), env=env,
                              capture_output=True, text=True, timeout=120)
        return Run(proc.returncode, (proc.stdout or "") + (proc.stderr or ""), out_dir)
    except subprocess.TimeoutExpired as e:
        def text(v):
            return v.decode("utf-8", "replace") if isinstance(v, bytes) else (v or "")
        return Run(None, text(e.stdout) + text(e.stderr) + "\n[timed out after 120s]",
                   out_dir)


def evidence_problem(exe: Path, binary: Path, run: Run) -> tuple[str | None, bytes | None]:
    """Did THIS emulator run THIS binary?  (problem, spike_e1 blob)."""
    if run.rc is None:
        return "the emulator did not finish within 120s", None
    refused = re.search(r"A2GSPU RUN: FAIL.*", run.out)
    if refused:
        return (f"the emulator refused the binary Rosetta built (rc={run.rc}): "
                f"{refused.group(0).strip()}"), None
    if run.rc not in (0, 1):
        return (f"the emulator exited {run.rc} (0x{run.rc & 0xFFFFFFFF:08X}) -- it "
                f"is present but did not complete a run (crash, missing DLLs, or "
                f"not GSSquared)"), None
    problem = pins_identity_problem(parse_pins(run.out), exe)
    if problem:
        return problem, None
    size = binary.stat().st_size
    m = re.search(r"A2GSPU RUN: injected (\d+) bytes at \$7E/0000", run.out)
    if not m:
        return "the emulator never reported injecting the binary at $7E/0000", None
    if int(m.group(1)) != size:
        return (f"the emulator injected {m.group(1)} bytes, but the binary is "
                f"{size} bytes"), None
    blob, _meta, problem = read_e1_artifact(run.out_dir, run.out)
    if problem:
        return problem, None
    return None, blob


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--asmiigs", required=True, type=Path)
    ap.add_argument("--linkiigs", required=True, type=Path)
    ap.add_argument("--rt-fixed", required=True, type=Path)
    ap.add_argument("--fixture", required=True, type=Path)
    ap.add_argument("--workdir", required=True, type=Path)
    ap.add_argument("--gssquared", type=Path, default=None,
                    help="GSSquared.exe (else auto-detect via GssquaredDriver)")
    args = ap.parse_args()

    # The toolchain inputs are named explicitly by the caller; a missing one is
    # a broken invocation, not an absent optional dependency.
    for label, p in (("asmiigs", args.asmiigs), ("linkiigs", args.linkiigs),
                     ("rt_fixed.s", args.rt_fixed), ("fixture", args.fixture)):
        if not p.exists():
            return _fail(f"{label} not present ({p})")

    if args.gssquared:
        exe = args.gssquared
    else:
        try:
            found = GssquaredDriver.detect()      # called once; it can raise
        except EmulatorConfigError as e:
            # Misconfiguration is never a skip, even in the default mode: the
            # operator named an emulator and it is not there (ledger INT-16).
            return _fail(str(e))
        exe = Path(found) if found else None
    if not exe or not exe.exists():
        return _skip("GSSquared.exe not found (set ROSETTA_EMULATOR_GSSQUARED "
                     "or build gssquared)")
    exe = exe.resolve()

    # --- build the flat binary that calls the real ~FMUL ----------------------
    binary = build_binary(args.asmiigs, args.linkiigs, args.rt_fixed,
                          args.fixture, args.workdir)
    if binary is None:
        return _fail("could not assemble/link the fixed-point value fixture")
    image = binary.read_bytes()

    runs: list[Run] = []

    def keep(msg: str) -> int:
        """Fail and retain every run directory, named, for diagnosis."""
        for r in runs:
            (r.out_dir / "_rosetta_stdout.log").write_text(r.out, encoding="utf-8")
        dirs = ", ".join(str(r.out_dir) for r in runs)
        tail = "\n".join(runs[-1].out.splitlines()[-25:]) if runs else ""
        return _fail(f"{msg}\n--- evidence retained at: {dirs}\n"
                     f"--- gssquared tail ---\n{tail}")

    # --- POSITIVE: the fixed multiply must produce 1.0 = $00010000 ------------
    pos = run_assert(exe, binary, POSITIVE_ASSERT)
    runs.append(pos)
    problem, blob = evidence_problem(exe, binary, pos)
    if problem:
        return keep(f"positive run: {problem}")
    pins = parse_pins(pos.out)
    stored = blob[RESULT_ADDR & 0xFFFF:(RESULT_ADDR & 0xFFFF) + 4]
    if stored != EXPECTED_PRODUCT:
        return keep(f"~FMUL(256.0, 1/256) stored ${stored[::-1].hex().upper()} at "
                    f"$E11E00 (read from spike_e1.bin), not $00010000. The 16.16 "
                    f"multiply is WRONG (regressed to the truncating _umul16?)")
    diag = GSDIAG.search(pos.out)
    if not diag:
        return keep("positive run printed no GSDIAG completion verdict")
    status, drc, gate, brk = diag.group(1), int(diag.group(2)), diag.group(3), int(diag.group(4))
    if (status, drc, gate, brk) != ("OK", 0, "PASS", 0):
        return keep(f"the program stored the right product but the run did not end "
                    f"cleanly: GSDIAG status={status} rc={drc} gate={gate} brk={brk} "
                    f"(a guest that crashes after storing its result is a failure)")
    if pos.rc != 0 or "IIGS ASSERT: 4 checks -> ALL PASS" not in pos.out:
        return keep(f"the value asserts did not all pass (rc={pos.rc})")
    m = re.search(r"A2GSPU RUN: final CPU full_pc=\$([0-9A-Fa-f]{6})", pos.out)
    if not m:
        return keep("the emulator reported no final PC")
    pc = int(m.group(1), 16)
    off = pc - LOAD_ADDR
    if not (0 <= off < len(image) - 1 and image[off:off + 2] == b"\x80\xFE"):
        return keep(f"the final PC ${pc:06X} is not the fixture's `BRA *` spin inside "
                    f"the injected image: the program did not finish where it parks")

    # --- NEGATIVE control: asserting the BROKEN value must FAIL ----------------
    # Proves the harness distinguishes a wrong product from a right one, on a
    # run that is itself proven to be a real run of the same binary.
    neg = run_assert(exe, binary, NEGATIVE_ASSERT)
    runs.append(neg)
    problem, nblob = evidence_problem(exe, binary, neg)
    if problem:
        return keep(f"negative-control run: {problem}")
    ndiag = GSDIAG.search(neg.out)
    if (neg.rc == 0 or "-> FAIL" not in neg.out or not ndiag
            or ndiag.group(1) != "GATE_FAIL" or ndiag.group(3) != "FAIL"):
        return keep("negative control did NOT fail - the assert gate is not "
                    "actually checking the value (harness would miss a wrong "
                    f"product). rc={neg.rc}")
    if nblob[RESULT_ADDR & 0xFFFF:(RESULT_ADDR & 0xFFFF) + 4] != EXPECTED_PRODUCT:
        return keep("the negative-control run computed a different product from "
                    "the positive run of the same binary")

    for r in runs:
        shutil.rmtree(r.out_dir, ignore_errors=True)
    print(f"oracle: {exe} build={pins.get('build')} exe={pins.get('exe')} "
          f"rom={pins.get('rom')}")
    print("PASS: rt_fixed_fmul_value - ~FMUL(256.0, 1/256) == 1.0 ($00010000) on "
          "gssquared, read from the run's own spike_e1.bin and asserted by the "
          "emulator; GSDIAG status=OK brk=0, final PC on the fixture's spin. "
          "Negative control (broken value $00000000) correctly FAILED the gate.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
