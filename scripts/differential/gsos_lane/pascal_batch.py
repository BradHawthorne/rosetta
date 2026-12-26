#!/usr/bin/env python3
"""GS/OS value batch for the Pascal real cases routed out of the raw lane.

Same WDM channel as the C float batch. Pascal pushes the id before the
longint, so the guest calls preport rather than report1. A scratch
runtime whose ~FADD opword is FOSUB must make pc_real_add come back as
trunc((2.5-4.25)*100). Production runtime bytes do not change.

Exit 77 without GSSquared or the Finder disk.
"""
from __future__ import annotations

import argparse
import json
import os
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent))
import batch  # noqa: E402
from emulator import EmulatorConfigError, GssquaredDriver, require_gssquared  # noqa: E402
from lane import (  # noqa: E402
    assert_summary,
    copy_emulator,
    install_start,
    run_tool,
    self_check_oversize,
    sha256_file,
)

EXPECT = {
    "pc_real_add": "000002A3",
    "pc_real_mul": "0000000A",
    "pc_real_div": "00000014",
    "pc_real_compare": "00000001",
    "pc01_real_overrun": "000004D2",
    "sane_through_sim_stub": "000004D3",
}
SUB = "FFFFFF51"


def fail(msg: str) -> int:
    print("FAIL: " + msg)
    return 1


def lines_of(text: str) -> dict[str, str]:
    found = {}
    for raw in text.splitlines():
        parts = raw.strip().split()
        if len(parts) >= 2 and parts[0] in EXPECT:
            found[parts[0]] = " ".join(parts[1:]).upper()
    return found


def classify(found: dict[str, str]) -> dict[str, str]:
    out = {}
    for name, want in EXPECT.items():
        got = found.get(name)
        out[name] = "agree" if got == want else "runtime defect"
    return out


def build_s16(pciigs, asmiigs, linkiigs, runtime, work, rt_obj) -> Path:
    asm = work / "pascal.s"
    obj = work / "pascal.o"
    wdm = work / "wdm.o"
    crt = work / "crt0.o"
    s16 = work / "pascal.s16"
    run_tool([pciigs, HERE / "fixtures" / "pascal_batch.pas", "-o", asm])
    run_tool([asmiigs, asm, "-o", obj])
    run_tool([asmiigs, HERE / "fixtures" / "wdm_emit.s", "-o", wdm])
    if not crt.exists():
        run_tool([asmiigs, runtime / "crt0.s", "-o", crt])
    run_tool([linkiigs, "--format", "s16", crt, obj, wdm, rt_obj, "-o", s16])
    return s16


def main() -> int:
    self_check_oversize()
    planted = {"exe_sha256": "aa", "s16_sha256": "bb", "image_sha256": "cc", "pins": "p"}
    wrong = dict(planted)
    wrong["exe_sha256"] = "dd"
    if batch.expect_run(wrong, planted) != "MISMATCH" or batch.expect_run(planted, planted) != "MATCH":
        return fail("EXPECT_RUN comparator")

    parser = argparse.ArgumentParser()
    parser.add_argument("--pciigs", type=Path, required=True)
    parser.add_argument("--asmiigs", type=Path, required=True)
    parser.add_argument("--linkiigs", type=Path, required=True)
    parser.add_argument("--diskiigs", type=Path, required=True)
    parser.add_argument("--runtime-dir", type=Path, required=True)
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

    sane = (args.runtime_dir / "rt_sane.s").read_text(encoding="utf-8")
    if sane.count(batch.FOADD) != 1:
        return fail("~FADD opword anchor is not unique")
    patched = sane.replace(batch.FOADD, "PEA $0002               ; FOADD patched to FOSUB", 1)

    work = args.work.resolve()
    work.mkdir(parents=True, exist_ok=True)
    try:
        emu_exe = copy_emulator(exe, work / "emu")
        good_rt = batch.assemble_rt(args.asmiigs, args.runtime_dir, work, sane, "rt-good")
        bad_rt = batch.assemble_rt(args.asmiigs, args.runtime_dir, work, patched, "rt-bad")
        good = build_s16(args.pciigs, args.asmiigs, args.linkiigs, args.runtime_dir, work, good_rt)
        # The patched runtime is a different object. Rebuild the S16 against it.
        bad_obj_dir = work / "bad"
        bad_obj_dir.mkdir(exist_ok=True)
        bad = build_s16(args.pciigs, args.asmiigs, args.linkiigs, args.runtime_dir, bad_obj_dir, bad_rt)
        install_start(args.diskiigs, finder, good, work / "pascal.po")
        install_start(args.diskiigs, finder, bad, work / "pascal-bad.po")
    except (RuntimeError, OSError) as error:
        return fail("build: %s" % error)

    text, wdm, err = batch.boot(emu_exe, work / "pascal.po", work / "positive")
    if err or text is None or wdm is None:
        return fail("positive run: %s" % err)
    summary = assert_summary(text)
    if not summary or summary != (2, "ALL"):
        return fail("sentinel %s" % (summary,))
    if "warnings=0" not in text:
        return fail("positive run did not report warnings=0")
    transcript = wdm.read_text(encoding="utf-8", errors="replace") if wdm.is_file() else ""
    (work / "wdm.txt").write_text(transcript, encoding="utf-8")
    found = lines_of(transcript)
    classes = classify(found)
    if any(kind != "agree" for kind in classes.values()):
        (work / "summary.json").write_text(
            json.dumps({"cases": classes, "found": found}, indent=2) + "\n", encoding="utf-8")
        missing = [n for n, k in classes.items() if k != "agree"]
        return fail("cases not agree: %s" % ", ".join(missing))

    text, wdm, err = batch.boot(emu_exe, work / "pascal-bad.po", work / "patched")
    if err or text is None or wdm is None:
        return fail("patched run: %s" % err)
    patched_lines = lines_of(wdm.read_text(encoding="utf-8", errors="replace") if wdm.is_file() else "")
    if patched_lines.get("pc_real_add") == EXPECT["pc_real_add"]:
        return fail("patched ~FADD still added")
    if patched_lines.get("pc_real_add") != SUB:
        return fail("patched ~FADD returned %s, want %s" % (patched_lines.get("pc_real_add"), SUB))

    pins = "frames=%s seed=1 faketime=1000000000 bram=default strict=1 ramdisk=1" % batch.FRAMES
    blessed = {
        "exe_sha256": sha256_file(exe),
        "s16_sha256": sha256_file(good),
        "image_sha256": sha256_file(work / "pascal.po"),
        "pins": pins,
    }
    if batch.expect_run(dict(blessed, exe_sha256="0" * 64), blessed) != "MISMATCH":
        return fail("wrong EXPECT_RUN key was not MISMATCH")

    evidence = {
        "queue_id": "LOOPX-06",
        "lane": "gsos-pascal-batch",
        "verdict": "PASS",
        "accepted": False,
        "cases": classes,
        "pins": pins,
        "expect_run": "MATCH",
        "finder_sha256": sha256_file(finder),
        "exe_sha256": blessed["exe_sha256"],
        "s16_sha256": blessed["s16_sha256"],
        "image_sha256": blessed["image_sha256"],
        "pciigs_sha256": sha256_file(args.pciigs),
        "asmiigs_sha256": sha256_file(args.asmiigs),
        "linkiigs_sha256": sha256_file(args.linkiigs),
        "diskiigs_sha256": sha256_file(args.diskiigs),
        "note": "Pascal real cases only. Other toolbox cases are still outside this S16.",
    }
    (work / "evidence.json").write_text(json.dumps(evidence, indent=2) + "\n", encoding="utf-8")
    (work / "summary.json").write_text(json.dumps({"cases": classes}, indent=2) + "\n", encoding="utf-8")
    print("PASS: %d Pascal real cases agree; patched ~FADD subtracted; wrong EXPECT_RUN is MISMATCH" % len(EXPECT))
    return 0


if __name__ == "__main__":
    sys.exit(main())
