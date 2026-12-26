#!/usr/bin/env python3
"""GS/OS value batch for the C float cases routed out of the raw lane.

One S16, one boot. The IntMath toolbox cases (Multiply, FixMul) are compiled\nthrough the sigdb toolglue and judged the same way. Each case prints a line on the WDM console. A peek
is only the sentinel at $E11E00. A scratch runtime whose ~FADD opword
is FOSUB must make float_add come back as the subtraction, and that
phase is red if it still matches the add. A wrong EXPECT_RUN key is
MISMATCH and does not launch.

Exit 77 without GSSquared or the Finder disk.
"""
from __future__ import annotations

import argparse
import json
import os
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
    copy_emulator,
    install_start,
    refuse_oversize,
    run_tool,
    self_check_oversize,
    sha256_file,
)

EXPECT = {
    "float_const_store": "3F800000",
    "cc03_float_mul": "41200000",
    "float_add": "40D00000",
    "float_sub": "BFC00000",
    "float_div": "40200000",
    "cc03_float_locals_distinct": "40200000 40800000",
    "float_int_roundtrip": "00000015",
    "float_compare": "00000001",
    "loopx03_slot_clear_of_runtime": "00001000 00000005",
    "sane_elems_sin": "000012BA",
    "sane_elems_cos": "00002247",
    "sane_elems_atan": "0000121C",
    "sane_long_roundtrip": "000493E0",
    "sane_double_store": "00000000 40040000",
    "tb_multiply": "000249F0",
    "tb_fixmul": "0003C000",
}
TB_SRC = "volatile unsigned int a = 300, b = 500;"
TB_MUTANT_SRC = "volatile unsigned int a = 300, b = 501;"
TB_MUTANT_WANT = "00024B1C"   # 300 * 501 = 150300
SENTINEL = "peek:E11E00==$57;peek:E11E01==$7E"
FRAMES = "1200"
FOADD = "PEA $0000               ; FOADD Extended"


def fail(msg: str) -> int:
    print("FAIL: " + msg)
    return 1


def expect_run(key: dict, blessed: dict) -> str:
    fields = ("exe_sha256", "s16_sha256", "image_sha256", "pins")
    for field in fields:
        if key.get(field) != blessed.get(field):
            return "MISMATCH"
    return "MATCH"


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
        if got == want:
            out[name] = "agree"
        elif got is None:
            out[name] = "runtime defect"
        else:
            out[name] = "runtime defect"
    return out


def boot(emu_exe: Path, image: Path, out: Path) -> tuple[str | None, Path | None, str | None]:
    refuse_oversize(SENTINEL)
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)
    wdm = out / "wdm.txt"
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
        A2GSPU_ASSERT=SENTINEL,
        A2GSPU_WDM_CONSOLE="file:%s" % wdm,
    )
    cmd = [str(emu_exe), "-p", "5", "-d", "s7d1=%s" % image, "-n"]
    try:
        proc = subprocess.run(
            cmd, cwd=str(out), env=env, capture_output=True, text=True, timeout=420,
        )
    except subprocess.TimeoutExpired:
        return None, None, "TIMEOUT"
    text = (proc.stdout or "") + (proc.stderr or "")
    (out / "log.txt").write_text(text, encoding="utf-8", errors="replace")
    gsdiag = next((ln for ln in text.splitlines() if "GSDIAG:" in ln), "")
    (out / "gsdiag.txt").write_text(gsdiag + "\n", encoding="utf-8")
    return text, wdm, None


def assemble_rt(asmiigs: Path, runtime: Path, work: Path, sane_text: str, tag: str) -> Path:
    src = work / tag
    src.mkdir(parents=True, exist_ok=True)
    for name in ("rt.s", "rt_core1.s", "rt_core2.s", "crt0.s"):
        shutil.copyfile(runtime / name, src / name)
    (src / "rt_sane.s").write_text(sane_text, encoding="utf-8", newline="\n")
    out = work / ("%s.o" % tag)
    run_tool([asmiigs, "-I", src, src / "rt.s", "-o", out])
    return out


def build_s16(cciigs, asmiigs, linkiigs, include, runtime, work, rt_obj, tag,
              source: Path | None = None) -> Path:
    asm = work / ("%s.s" % tag)
    obj = work / ("%s.o" % tag)
    wdm = work / "wdm.o"
    crt = work / "crt0.o"
    s16 = work / ("%s.s16" % tag)
    run_tool([cciigs, "-I", include, source or (HERE / "fixtures" / "batch.c"), "-o", asm])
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
    if expect_run(wrong, planted) != "MISMATCH" or expect_run(planted, planted) != "MATCH":
        return fail("EXPECT_RUN comparator")

    parser = argparse.ArgumentParser()
    parser.add_argument("--cciigs", type=Path, required=True)
    parser.add_argument("--asmiigs", type=Path, required=True)
    parser.add_argument("--linkiigs", type=Path, required=True)
    parser.add_argument("--diskiigs", type=Path, required=True)
    parser.add_argument("--include", type=Path, required=True)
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
    if sane.count(FOADD) != 1:
        return fail("~FADD opword anchor is not unique")
    patched = sane.replace(FOADD, "PEA $0002               ; FOADD patched to FOSUB", 1)

    work = args.work.resolve()
    work.mkdir(parents=True, exist_ok=True)
    try:
        emu_exe = copy_emulator(exe, work / "emu")
        good_rt = assemble_rt(args.asmiigs, args.runtime_dir, work, sane, "rt-good")
        bad_rt = assemble_rt(args.asmiigs, args.runtime_dir, work, patched, "rt-bad")
        good = build_s16(args.cciigs, args.asmiigs, args.linkiigs, args.include,
                         args.runtime_dir, work, good_rt, "batch")
        batch_c = (HERE / "fixtures" / "batch.c").read_text(encoding="utf-8")
        if batch_c.count(TB_SRC) != 1:
            return fail("tb_multiply operand anchor is not unique")
        mutant_c = work / "batch-bad-src.c"
        mutant_c.write_text(batch_c.replace(TB_SRC, TB_MUTANT_SRC, 1), encoding="utf-8", newline="\n")
        bad = build_s16(args.cciigs, args.asmiigs, args.linkiigs, args.include,
                        args.runtime_dir, work, bad_rt, "batch-bad", mutant_c)
        install_start(args.diskiigs, finder, good, work / "batch.po")
        install_start(args.diskiigs, finder, bad, work / "batch-bad.po")
    except (RuntimeError, OSError) as error:
        return fail("build: %s" % error)

    text, wdm, err = boot(emu_exe, work / "batch.po", work / "positive")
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

    text, wdm, err = boot(emu_exe, work / "batch-bad.po", work / "patched")
    if err or text is None or wdm is None:
        return fail("patched run: %s" % err)
    patched_lines = lines_of(wdm.read_text(encoding="utf-8", errors="replace") if wdm.is_file() else "")
    if patched_lines.get("float_add") == EXPECT["float_add"]:
        return fail("patched ~FADD still added")
    if patched_lines.get("float_add") != EXPECT["float_sub"]:
        return fail("patched ~FADD returned %s, want the subtract bits" % patched_lines.get("float_add"))

    if patched_lines.get("tb_multiply") == EXPECT["tb_multiply"]:
        return fail("mutated Multiply operand still returned the blessed product")
    if patched_lines.get("tb_multiply") != TB_MUTANT_WANT:
        return fail("mutated Multiply returned %s, want %s (the ROM product of the mutated operands)"
                    % (patched_lines.get("tb_multiply"), TB_MUTANT_WANT))
    if patched_lines.get("tb_fixmul") != EXPECT["tb_fixmul"]:
        return fail("unmutated FixMul changed in the patched run: %s" % patched_lines.get("tb_fixmul"))

    pins = "frames=%s seed=1 faketime=1000000000 bram=default strict=1 ramdisk=1" % FRAMES
    blessed = {
        "exe_sha256": sha256_file(exe),
        "s16_sha256": sha256_file(good),
        "image_sha256": sha256_file(work / "batch.po"),
        "pins": pins,
    }
    if expect_run(dict(blessed, exe_sha256="0" * 64), blessed) != "MISMATCH":
        return fail("wrong EXPECT_RUN key was not MISMATCH")

    evidence = {
        "queue_id": "LOOPX-06",
        "lane": "gsos-value-batch",
        "verdict": "PASS",
        "accepted": False,
        "cases": classes,
        "pins": pins,
        "expect_run": "MATCH",
        "finder_sha256": sha256_file(finder),
        "exe_sha256": blessed["exe_sha256"],
        "s16_sha256": blessed["s16_sha256"],
        "image_sha256": blessed["image_sha256"],
        "cciigs_sha256": sha256_file(args.cciigs),
        "asmiigs_sha256": sha256_file(args.asmiigs),
        "linkiigs_sha256": sha256_file(args.linkiigs),
        "diskiigs_sha256": sha256_file(args.diskiigs),
        "note": "C float cases plus IntMath Multiply and FixMul through the sigdb toolglue. Pascal is gsos_pascal_batch. QuickDraw, Memory Manager and other toolbox cases are still outside this S16.",
    }
    (work / "evidence.json").write_text(json.dumps(evidence, indent=2) + "\n", encoding="utf-8")
    (work / "summary.json").write_text(
        json.dumps({"cases": classes}, indent=2) + "\n", encoding="utf-8")
    print("PASS: %d cases agree (float + IntMath toolbox); patched ~FADD subtracted; "
          "mutated Multiply operand tracked the ROM product; wrong EXPECT_RUN is MISMATCH" % len(EXPECT))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
