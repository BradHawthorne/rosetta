#!/usr/bin/env python3
"""SIM-10: Apple ROM SANE, observed through a GS/OS-launched S16.

The 35 peek clauses are packed into specs of at most 511 bytes. A spec
past that limit is refused before launch. One clause of the NanDiv
payload is then expected wrong ($05 instead of $04) and that boot must
FAIL with actual=$04. Exit 77 without the emulator or Finder disk.

The old acceptance counted 27 checks and said ALL PASS. Those 27 were
the prefix that fit in 511 bytes. This script does not call that a pass.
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
    install_start,
    pack_specs,
    refuse_oversize,
    run_tool,
    self_check_oversize,
    sha256_file,
)

# Decimal golden from the 2026-09-06 ROM run, written as bytes.
VECTORS = [
    (0xE11E00, 0x53), (0xE11E01, 0x31),
    (0xE11E04, 0x00), (0xE11E05, 0x00),
    (0xE11E06, 0xFF), (0xE11E08, 0xFE), (0xE11E0A, 0xFD), (0xE11E0C, 0xFC),
    (0xE11E0E, 0xFD), (0xE11E10, 0x00), (0xE11E11, 0x01),
    (0xE11E12, 0x00), (0xE11E13, 0x01),
    (0xE11E14, 0xFE), (0xE11E16, 0x00), (0xE11E17, 0x08),
    (0xE11E18, 0x00), (0xE11E19, 0x40), (0xE11E1A, 0x00), (0xE11E1B, 0x40),
    (0xE11E1C, 0xFF), (0xE11E1D, 0x3F), (0xE11E1E, 0xFF), (0xE11E1F, 0x3F),
    (0xE11E20, 0x00), (0xE11E21, 0x00), (0xE11E22, 0x00), (0xE11E23, 0x00),
    (0xE11E24, 0x00), (0xE11E25, 0x00), (0xE11E26, 0x04), (0xE11E27, 0x40),
    (0xE11E28, 0xFF), (0xE11E29, 0x7F),
    (0xE11E30, 0x00),
]
FRAMES = "1200"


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
            cmd, cwd=str(out), env=env, capture_output=True, text=True, timeout=420,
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


def main() -> int:
    self_check_oversize()
    if len(VECTORS) != 35:
        return fail("SIM-10 vector count is %d, want 35" % len(VECTORS))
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
    clauses = [clause(a, v) for a, v in VECTORS]
    specs = pack_specs(clauses)
    if any(len(spec) > 511 for spec in specs):
        return fail("packed spec exceeds 511")
    joined = ";".join(clauses)
    if len(joined) <= 511:
        return fail("the 35-clause spec fits in 511 bytes; the split is untested")

    try:
        emu_exe = copy_emulator(exe, work / "emu")
        omf = work / "sane.omf"
        s16 = work / "sane.s16"
        run_tool([args.asmiigs, HERE / "fixtures" / "main_sane_oracle.s", "-o", omf])
        run_tool([args.linkiigs, "--format", "s16", omf, "-o", s16])
        install_start(args.diskiigs, finder, s16, work / "sane.po")
    except (RuntimeError, OSError) as error:
        return fail("build: %s" % error)

    evaluated = 0
    for index, spec in enumerate(specs):
        text, err = boot(emu_exe, work / "sane.po", spec, work / ("part%d" % index))
        if err or text is None:
            return fail("part %d: %s" % (index, err))
        summary = assert_summary(text)
        want = spec.count("peek:")
        if not summary or summary != (want, "ALL"):
            return fail("part %d checks %s, want %d ALL" % (index, summary, want))
        if "warnings=0" not in text:
            return fail("part %d did not report warnings=0" % index)
        evaluated += summary[0]
    if evaluated != 35:
        return fail("evaluated %d checks, want 35" % evaluated)

    wrong = [clause(0xE11E26, 0x05), clause(0xE11E27, 0x40)]
    text, err = boot(emu_exe, work / "sane.po", ";".join(wrong), work / "nandiv")
    if err or text is None:
        return fail("NanDiv negative: %s" % err)
    summary = assert_summary(text)
    if not summary or summary[0] != 2 or summary[1] == "ALL":
        return fail("NanDiv negative did not fail both clauses: %s" % (summary,))
    # The evaluator prints a byte without a leading zero: $4, not $04.
    if not re.search(r"peek:E11E26 == \$5 \(5\).*actual=\$4 \(4\).*FAIL", text):
        return fail("NanDiv negative did not report actual=$04")

    evidence = {
        "queue_id": "SIM-10",
        "lane": "apple-sane-gsos-gssquared-oracle",
        "verdict": "PASS",
        "accepted": False,
        "checks": evaluated,
        "spec_chunks": len(specs),
        "pins": {
            "frames": FRAMES, "seed": "1", "faketime": "1000000000",
            "bram": "default", "strict": "1", "ramdisk": "1",
        },
        "finder_sha256": sha256_file(finder),
        "exe_sha256": sha256_file(exe),
        "asmiigs_sha256": sha256_file(args.asmiigs),
        "linkiigs_sha256": sha256_file(args.linkiigs),
        "diskiigs_sha256": sha256_file(args.diskiigs),
        "binary_sha256": sha256_file(s16),
        "image_sha256": sha256_file(work / "sane.po"),
        "note": "35 of 35 evaluated. The 2026-09-06 log stopped at 27 because the spec was cut at byte 511.",
    }
    (work / "evidence.json").write_text(json.dumps(evidence, indent=2) + "\n", encoding="utf-8")
    print("PASS: SIM-10 evaluated 35 of 35; NanDiv negative reported actual=$04")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
