#!/usr/bin/env python3
"""Live check of GssquaredDriver.run_to_prompt against the real fork.

LOOPA-12 A40 (value obligation through the SPIKE driver) and A48 (the fork's
real GSDIAG vocabulary): five disk-resident S16s are booted through the
driver itself, each judged by what the fork printed.

  good + asserts  -> success, 8 of 8 checks evaluated and passing
  bad  + asserts  -> assert-failed with actual=$F0 and $70 (the Banner[0] mutation)
  main_brk        -> crashed, GSDIAG status=CRASH_BRK
  main_gsoserr    -> crashed, GSDIAG status=GSOS_ERROR
  main_brk @ 5 frames -> budget-exhausted
  good, no asserts    -> success, gate=none (completion only, as before)

Runs a scratch copy of the emulator in a private output directory with the
driver's pinned BRAM. Exit 77 without GSSquared or the Finder disk.
"""
from __future__ import annotations

import argparse
import json
import os
import shutil
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent))
from emulator import EmulatorConfigError, GssquaredDriver, require_gssquared  # noqa: E402
from lane import clause, copy_emulator, install_start, sha256_file  # noqa: E402
from loop01 import GOOD, build  # noqa: E402


def fail(msg: str) -> int:
    print("FAIL: " + msg)
    return 1


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--asmiigs", type=Path, required=True)
    parser.add_argument("--linkiigs", type=Path, required=True)
    parser.add_argument("--diskiigs", type=Path, required=True)
    parser.add_argument("--emulator", type=Path)
    parser.add_argument("--finder-image", type=Path)
    parser.add_argument("--work", type=Path, required=True)
    args = parser.parse_args()

    required = require_gssquared()
    if args.emulator:
        os.environ["ROSETTA_EMULATOR_GSSQUARED"] = str(args.emulator.resolve())
    try:
        exe = GssquaredDriver.detect()
    except EmulatorConfigError as error:
        return fail("emulator configuration: %s" % error)
    if not exe:
        print("SKIP: no GSSquared executable (set ROSETTA_EMULATOR_GSSQUARED)")
        return 1 if required else 77
    exe = Path(exe).resolve()
    finder = args.finder_image or (
        Path(os.environ["ROSETTA_GSOS_FINDER_IMAGE"])
        if os.environ.get("ROSETTA_GSOS_FINDER_IMAGE")
        else exe.parent.parent / "corpus" / "_finder.po"
    )
    if not finder.is_file():
        print("SKIP: no GS/OS Finder disk at %s" % finder)
        return 1 if required else 77

    work = args.work.resolve()
    work.mkdir(parents=True, exist_ok=True)
    fixtures = HERE / "fixtures"
    names = {"good": "main_good.s", "bad": "main_bad.s",
             "brk": "main_brk.s", "gsoserr": "main_gsoserr.s"}
    images: dict[str, Path] = {}
    try:
        emu_exe = copy_emulator(exe, work / "emu")
        for tag, src in names.items():
            s16 = build(args.asmiigs, args.linkiigs, fixtures / src, work, tag)
            images[tag] = work / ("%s.po" % tag)
            install_start(args.diskiigs, finder, s16, images[tag])
    except (RuntimeError, OSError) as error:
        return fail("build: %s" % error)
    os.environ["ROSETTA_EMULATOR_GSSQUARED"] = str(emu_exe)

    clauses = [clause(a, v) for a, v in GOOD]
    results: dict[str, dict] = {}

    def run(label: str, tag: str, **kwargs):
        state = GssquaredDriver().run_to_prompt(
            images[tag], deterministic=True, timeout_seconds=120, **kwargs)
        diag = state.telemetry.get("diagnostics", {}).get("directory")
        results[label] = {
            "exit_reason": state.exit_reason,
            "gsdiag": {k: v for k, v in (state.telemetry.get("gsdiag") or {}).items()
                       if k in ("status", "gate", "rc", "gsos_error", "brk", "hash", "run")},
            "assert": state.telemetry.get("assert"),
            "error": (state.error or "").splitlines()[0] if state.error else "",
        }
        if diag:                      # retained private run dir: evidence is in `results`
            shutil.rmtree(diag, ignore_errors=True)
        return state

    state = run("good_asserted", "good", frames=900, asserts=clauses)
    if not state.success or state.telemetry.get("assert") != {
            "declared": 8, "evaluated": 8, "verdict": "ALL PASS", "failed": []}:
        return fail("good + asserts: %s" % results["good_asserted"])

    state = run("bad_asserted", "bad", frames=900, asserts=clauses)
    text = state.error or ""
    if (state.exit_reason != "assert-failed" or "actual=$F0" not in text
            or "actual=$70" not in text):
        return fail("bad + asserts did not fail on its values: %s" % results["bad_asserted"])

    state = run("brk", "brk", frames=900)
    if state.exit_reason != "crashed" or state.telemetry["gsdiag"]["status"] != "CRASH_BRK":
        return fail("BRK program: %s" % results["brk"])

    state = run("gsoserr", "gsoserr", frames=900)
    if state.exit_reason != "crashed" or state.telemetry["gsdiag"]["status"] != "GSOS_ERROR":
        return fail("GS/OS error program: %s" % results["gsoserr"])

    state = run("five_frames", "brk", frames=5)
    if state.exit_reason != "budget-exhausted":
        return fail("5-frame boot: %s" % results["five_frames"])

    state = run("good_plain", "good", frames=900)
    if not state.success or state.telemetry["gsdiag"]["gate"] != "none":
        return fail("good, no asserts: %s" % results["good_plain"])

    evidence = {
        "queue_id": "LOOPA-12",
        "items": ["A40", "A48"],
        "lane": "driver-live-vocabulary",
        "verdict": "PASS",
        "accepted": False,
        "exe_sha256": sha256_file(exe),
        "finder_sha256": sha256_file(finder),
        "images": {k: sha256_file(v) for k, v in images.items()},
        "runs": results,
        "not_covered": "GSDIAG status HANG and STALLED have no live scenario yet.",
    }
    (work / "evidence.json").write_text(json.dumps(evidence, indent=2) + "\n", encoding="utf-8")
    print("PASS: driver value obligation (pass and fail), CRASH_BRK, GSOS_ERROR, 5-frame budget")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
