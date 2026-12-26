#!/usr/bin/env python3
"""LOOP-01: a Rosetta S16 installed as SYSTEM/START and booted by GS/OS.

Success, a Banner[0] R->X mutation, and a repair reinstall. The mutation
must fail because $E11E00 is $F0 and $E11E02 is $70, not because the
process merely exited non-zero. Exit 77 when the emulator or the Finder
disk is absent. ROSETTA_REQUIRE_GSSQUARED makes that a failure.

This is not an Accepted gate result. LOOPX-06 stays open until the
whole lane, including SIM-10 and the value batch, meets its acceptance.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent))
from emulator import EmulatorConfigError, GssquaredDriver, require_gssquared  # noqa: E402
from lane import (  # noqa: E402
    assert_summary,
    clause,
    copy_emulator,
    PIN_EPOCH,
    gsdiag_fields,
    install_start,
    pack_specs,
    refuse_oversize,
    run_tool,
    self_check_oversize,
    sha256_file,
)

GOOD = [
    (0xE11E00, 0xEA), (0xE11E01, 0x03), (0xE11E02, 0x7A), (0xE11E03, 0x0E),
    (0xE11E10, 0x4C), (0xE11E11, 0x30), (0xE11E12, 0x31), (0xE11E13, 0x00),
]
FRAMES = "900"


def fail(msg: str) -> int:
    print("FAIL: " + msg)
    return 1


def boot(emu_exe: Path, image: Path, spec: str, out: Path) -> tuple[str | None, str | None]:
    refuse_oversize(spec)
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)
    env = GssquaredDriver._spawn_env()
    env.update(
        A2GSPU_OUT_DIR=str(out),
        A2GSPU_SPIKE_FRAMES=FRAMES,
        A2GSPU_SEED="1",
        A2GSPU_FAKETIME="1000000000",
        A2GSPU_BRAM="default",
        A2GSPU_STRICT="1",
        A2GSPU_RAMDISK="1",
        A2GSPU_STOP_ON_FAULT="1",
        A2GSPU_ASSERT=spec,
    )
    cmd = [str(emu_exe), "-p", "5", "-d", "s7d1=%s" % image, "-n"]
    try:
        proc = subprocess.run(
            cmd, cwd=str(out), env=env, capture_output=True, text=True, timeout=300,
        )
    except subprocess.TimeoutExpired:
        return None, "TIMEOUT"
    text = (proc.stdout or "") + (proc.stderr or "")
    (out / "log.txt").write_text(text, encoding="utf-8", errors="replace")
    gsdiag = next((ln for ln in text.splitlines() if "GSDIAG:" in ln), "")
    (out / "gsdiag.txt").write_text(gsdiag + "\n", encoding="utf-8")
    (out / "wdm.txt").write_text(
        "peek asserts only; the WDM transcript is LOOPX-06 step 2\n",
        encoding="utf-8",
    )
    return text, None


def build(asmiigs: Path, linkiigs: Path, src: Path, work: Path, tag: str) -> Path:
    omf = work / ("%s.omf" % tag)
    s16 = work / ("%s.s16" % tag)
    run_tool([asmiigs, src, "-o", omf])
    run_tool([linkiigs, "--format", "s16", omf, "-o", s16])
    return s16


def main() -> int:
    self_check_oversize()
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
    spec = pack_specs([clause(a, v) for a, v in GOOD])
    if len(spec) != 1:
        return fail("LOOP-01 positive spec should be one chunk, got %d" % len(spec))
    positive = spec[0]

    try:
        emu_exe = copy_emulator(exe, work / "emu")
        good = build(args.asmiigs, args.linkiigs, HERE / "fixtures" / "main_good.s", work, "good")
        bad = build(args.asmiigs, args.linkiigs, HERE / "fixtures" / "main_bad.s", work, "bad")
        repair = build(args.asmiigs, args.linkiigs, HERE / "fixtures" / "main_good.s", work, "repair")
        install_start(args.diskiigs, finder, good, work / "good.po")
        install_start(args.diskiigs, finder, bad, work / "bad.po")
        install_start(args.diskiigs, finder, repair, work / "repair.po")
        # Negative control (g), LOOPA-08: the image stamp follows the pinned
        # epoch and nothing else. The same S16 under another epoch must give
        # different bytes, so the good/repair equality below is the pin at
        # work and not two installs that happened to share a wall-clock minute.
        install_start(args.diskiigs, finder, good, work / "epoch-control.po",
                      epoch=str(int(PIN_EPOCH) + 120))
        if sha256_file(work / "epoch-control.po") == sha256_file(work / "good.po"):
            return fail("image bytes ignored SOURCE_DATE_EPOCH; the pin proves nothing")
    except (RuntimeError, OSError) as error:
        return fail("build: %s" % error)

    text, err = boot(emu_exe, work / "good.po", positive, work / "success")
    if err or text is None:
        return fail("success run: %s" % err)
    summary = assert_summary(text)
    if not summary or summary != (len(GOOD), "ALL"):
        return fail("success checks %s, want %d ALL" % (summary, len(GOOD)))
    if "warnings=0" not in text:
        return fail("success run did not report warnings=0")

    success_text = text
    text, err = boot(emu_exe, work / "bad.po", positive, work / "mutation")
    if err or text is None:
        return fail("mutation run: %s" % err)
    summary = assert_summary(text)
    if not summary or summary[0] != len(GOOD) or summary[1] == "ALL":
        return fail("mutation did not fail after evaluating every clause: %s" % (summary,))
    if not re.search(r"peek:E11E00 == \$EA .*actual=\$F0.*FAIL", text):
        return fail("mutation did not report actual=$F0 at $E11E00")
    if not re.search(r"peek:E11E02 == \$7A .*actual=\$70.*FAIL", text):
        return fail("mutation did not report actual=$70 at $E11E02")

    text, err = boot(emu_exe, work / "repair.po", positive, work / "repair-boot")
    if err or text is None:
        return fail("repair run: %s" % err)
    summary = assert_summary(text)
    if not summary or summary != (len(GOOD), "ALL"):
        return fail("repair checks %s, want %d ALL" % (summary, len(GOOD)))
    if sha256_file(repair) != sha256_file(good):
        return fail("repair binary does not match the success binary")
    if sha256_file(work / "repair.po") != sha256_file(work / "good.po"):
        return fail("repair image does not match the success image")
    # Repeat witness: the same image, pins and emulator must give the same
    # guest-visible result on a second boot, whatever the wall clock reads.
    first, second = gsdiag_fields(success_text), gsdiag_fields(text)
    if not first or first != second:
        return fail("success and repair boots differ: %s vs %s" % (first, second))

    evidence = {
        "queue_id": "LOOP-01",
        "lane": "gsos-disk-resident-s16",
        "verdict": "PASS",
        "accepted": False,
        "checks": len(GOOD),
        "pins": {
            "frames": FRAMES, "seed": "1", "faketime": "1000000000",
            "bram": "default", "strict": "1", "ramdisk": "1",
        },
        "finder_sha256": sha256_file(finder),
        "exe_sha256": sha256_file(exe),
        "asmiigs_sha256": sha256_file(args.asmiigs),
        "linkiigs_sha256": sha256_file(args.linkiigs),
        "diskiigs_sha256": sha256_file(args.diskiigs),
        "binary_sha256": sha256_file(good),
        "image_sha256": sha256_file(work / "good.po"),
        "mutation": "Banner[0] R->X; actual $F0 at $E11E00 and $70 at $E11E02",
    }
    (work / "evidence.json").write_text(json.dumps(evidence, indent=2) + "\n", encoding="utf-8")
    print("PASS: LOOP-01 success, mutation ($F0/$70), and repair")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
