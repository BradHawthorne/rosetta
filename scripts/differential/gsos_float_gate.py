#!/usr/bin/env python3
"""A compiled C float program, launched by GS/OS, computes the right values.

Ledger LOOPA-01 (closed-loop audit A06).  Every C/Pascal float result was 0 in
a program GS/OS launched, while the simulator lane reported correct values.
This gate is the real loop for that claim: cciigs -> asmiigs -> linkiigs
--format s16 with the shipped crt0 and rt.s -> SYSTEM/START on a copy of the
GS/OS 6.0.1 Finder disk -> boot under GSSquared -> peek the results.

Parallel safety (docs/internal: gssquared parallel safety): the emulator is
COPIED, with its DLLs and resources, into this run's private work directory
and run from there headless, with a private A2GSPU_OUT_DIR, pinned BRAM, seed
and clock, and a timeout; the child is terminated only through its own handle.

Negative control: the same image is booted a second time asserting one value
that is deliberately wrong, and that run must FAIL and report the true value.
Both runs must evaluate every clause (the fork's assert buffer silently drops
clauses past its length limit -- audit A09/A10), so the check count is compared
with the clause count.

Exit 77 (declared skip) when no GSSquared executable or Finder disk is found;
ROSETTA_REQUIRE_GSSQUARED=1 turns that into a failure.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from emulator import EmulatorConfigError, GssquaredDriver, require_gssquared  # noqa: E402

# Results go to bank $E1 ($E1:1E60..), which no GS/OS component uses at this
# point of a launched program; the sentinel proves the program ran to the end.
PROGRAM = r"""#include <math.h>
void main(void) {
    volatile int  *p = (int *)0xE11E60L;
    volatile long *q = (long *)0xE11E64L;
    double a = 1.5, b = 2.25;
    float f = 2.5f;
    int i = 7;
    p[0] = (int)(a * b * 100.0);          /* 337   = $0151     */
    q[0] = (long)(sqrt(2.0) * 10000.0);   /* 14142 = $0000373E */
    p[4] = (int)((f + (float)i) * 10.0f); /* 95    = $005F     */
    p[5] = (a < b) ? 0x7E57 : 0x0BAD;     /* sentinel + compare */
    for (;;) ;
}
"""
EXPECT = [(0xE11E60, 0x51), (0xE11E61, 0x01),
          (0xE11E64, 0x3E), (0xE11E65, 0x37), (0xE11E66, 0x00), (0xE11E67, 0x00),
          (0xE11E68, 0x5F), (0xE11E69, 0x00),
          (0xE11E6A, 0x57), (0xE11E6B, 0x7E)]


def spec(pairs):
    return ";".join(f"peek:{a:06X}==${v:02X}" for a, v in pairs)


def fail(msg):
    print("FAIL: " + msg)
    return 1


def main():
    ap = argparse.ArgumentParser()
    for tool in ("cciigs", "asmiigs", "linkiigs", "diskiigs"):
        ap.add_argument("--" + tool, type=Path, required=True)
    ap.add_argument("--runtime-dir", type=Path, required=True,
                    help="stdlib/runtime (rt.s, crt0.s)")
    ap.add_argument("--include", type=Path, required=True,
                    help="apps/cciigs/include")
    ap.add_argument("--emulator", type=Path)
    ap.add_argument("--finder-image", type=Path)
    ap.add_argument("--work", type=Path)
    args = ap.parse_args()

    required = require_gssquared()
    if args.emulator:
        os.environ["ROSETTA_EMULATOR_GSSQUARED"] = str(args.emulator.resolve())
    try:
        exe = GssquaredDriver.detect()
    except EmulatorConfigError as error:
        return fail(f"emulator configuration: {error}")
    if not exe:
        print("SKIP: no GSSquared executable (set ROSETTA_EMULATOR_GSSQUARED)")
        return 1 if required else 77
    exe = Path(exe).resolve()
    finder = args.finder_image or (
        Path(os.environ["ROSETTA_GSOS_FINDER_IMAGE"])
        if os.environ.get("ROSETTA_GSOS_FINDER_IMAGE")
        else exe.parent.parent / "corpus" / "_finder.po")
    if not finder.is_file():
        print(f"SKIP: no GS/OS Finder disk at {finder} "
              f"(set ROSETTA_GSOS_FINDER_IMAGE)")
        return 1 if required else 77

    work = (args.work or Path(tempfile.mkdtemp(prefix="gsos-float-"))).resolve()
    work.mkdir(parents=True, exist_ok=True)

    # Private emulator copy (never run the shared build in place).
    emu = work / "emu"
    if emu.exists():
        shutil.rmtree(emu)
    emu.mkdir()
    shutil.copy2(exe, emu)
    for dll in exe.parent.glob("*.dll"):
        shutil.copy2(dll, emu)
    if (exe.parent / "resources").is_dir():
        shutil.copytree(exe.parent / "resources", emu / "resources")
    emu_exe = emu / exe.name

    def run(*argv, env=None):
        r = subprocess.run([str(a) for a in argv], cwd=work, capture_output=True,
                           text=True, timeout=120, env=env)
        if r.returncode:
            raise RuntimeError(f"{argv[0]} rc={r.returncode}: {r.stderr.strip()}")
        return r

    rt_dir = args.runtime_dir.resolve()
    (work / "flt.c").write_text(PROGRAM, newline="\n")
    try:
        run(args.cciigs, "-I", args.include, work / "flt.c", "-o", work / "flt.s")
        run(args.asmiigs, work / "flt.s", "-o", work / "flt.o")
        run(args.asmiigs, rt_dir / "rt.s", "-o", work / "rt.o")
        run(args.asmiigs, rt_dir / "crt0.s", "-o", work / "crt0.o")
        run(args.linkiigs, "--format", "s16", work / "crt0.o", work / "flt.o",
            work / "rt.o", "-o", work / "flt.s16")
        image = work / "flt.po"
        shutil.copyfile(finder, image)
        denv = dict(os.environ, SOURCE_DATE_EPOCH="1700000000")
        run(args.diskiigs, "delete", image, "SYSTEM/START", env=denv)
        run(args.diskiigs, "add", image, work / "flt.s16", "SYSTEM/START",
            "B3", "0000", env=denv)
    except (RuntimeError, subprocess.TimeoutExpired) as e:
        return fail(f"build: {e}")

    def boot(label, clauses):
        out = work / label
        if out.exists():
            shutil.rmtree(out)
        out.mkdir()
        # A2GSPU_* stripped, ucrt64 DLLs on PATH, no window (ledger TST-25).
        env = GssquaredDriver._spawn_env()
        env.update(A2GSPU_OUT_DIR=str(out), A2GSPU_SPIKE_FRAMES="900",
                   A2GSPU_SEED="1", A2GSPU_FAKETIME="1000000000",
                   A2GSPU_BRAM="default", A2GSPU_STOP_ON_FAULT="1",
                   A2GSPU_ASSERT=spec(clauses))
        cmd = [str(emu_exe), "-p", "5", "-d", f"s7d1={image}", "-n"]
        try:
            p = subprocess.run(cmd, cwd=str(out), env=env, capture_output=True,
                               text=True, timeout=300)
            text = (p.stdout or "") + (p.stderr or "")
        except subprocess.TimeoutExpired:
            return None, "TIMEOUT"
        (out / "log.txt").write_text(text, encoding="utf-8", errors="replace")
        return text, None

    text, err = boot("positive", EXPECT)
    if err:
        return fail(f"positive run: {err}")
    lines = [l for l in text.splitlines() if l.startswith("IIGS ASSERT:")]
    for l in lines:
        print(l)
    m = re.search(r"IIGS ASSERT: (\d+) checks -> (\S+)", text)
    if not m or int(m.group(1)) != len(EXPECT):
        return fail(f"expected {len(EXPECT)} assert checks, got "
                    f"{m.group(1) if m else 'none'} (truncated spec?)")
    if m.group(2) != "ALL":
        return fail("GS/OS-launched float program computed wrong values "
                    f"(see {work / 'positive' / 'log.txt'})")

    wrong = [(0xE11E60, 0x52)] + EXPECT[1:]
    text, err = boot("negative", wrong)
    if err:
        return fail(f"negative control run: {err}")
    m = re.search(r"IIGS ASSERT: (\d+) checks -> (\S+)", text)
    if not m or int(m.group(1)) != len(wrong) or m.group(2) == "ALL":
        return fail("negative control did not fail: the gate is not observing values")
    if not re.search(r"peek:E11E60 == \$52 .*actual=\$51.*FAIL", text):
        return fail("negative control failed without reporting the true value $51")
    print(f"PASS: GS/OS-launched float program computed every value "
          f"({len(EXPECT)} checks); negative control failed as required")
    return 0


if __name__ == "__main__":
    sys.exit(main())
