#!/usr/bin/env python3
"""Shape-fuzz programs, launched by GS/OS under GSSquared, compute the oracle's values.
Ledger CG-shape-gsos.

cciigs_shape_fuzz (CG-shape-fuzz) runs generated C programs in the simulator under every code
shape.  The simulator is not GS/OS: there a program is entered by crt0 as GS/OS launches it, with
the direct page and stack GS/OS gives it, the data bank it sets, the loader's relocation of the
S16, and the tool and interrupt environment around it.  This gate runs the same programs there.

For each seed (default 1, 2, 3 and the fuzz's regression seeds 447, 718) and each of the default
(idealized) shape and --shape=mpw:
  cciigs -> asmiigs -> linkiigs --format s16 with the shipped crt0 and rt.s -> SYSTEM/START on a
  copy of the GS/OS 6.0.1 Finder disk -> boot under GSSquared, headless, from a private copy of
  the emulator with a private A2GSPU_OUT_DIR, pinned BRAM, seed and clock.
The program stores every result as an unsigned long word at $E1:1E60.. and then a sentinel
($7E57nnnn, nnnn the seed), and spins.  The words are read from the bank $E1 dump the emulator
writes (spike_e1.bin, verified by read_e1_artifact: its hashes recompute), so there is no
assert-length limit, and every word must be the oracle's.  The emulator's own assert evaluator
checks the sentinel too, and must report ALL.

Negative control: one program is booted a second time with its sentinel assert deliberately
wrong; that run must fail and report the true value.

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
sys.path.insert(0, str(HERE.parents[1] / "apps" / "cciigs" / "tests"))
from emulator import (EmulatorConfigError, GssquaredDriver,  # noqa: E402
                      read_e1_artifact, require_gssquared)
import test_shape_fuzz as fuzz  # noqa: E402

OUT = 0xE11E60
SHAPES = (("default", []), ("mpw", ["--shape=mpw"]))


def spec(pairs):
    return ";".join(f"peek:{a:06X}==${v:02X}" for a, v in pairs)


def fail(msg):
    print("FAIL: " + msg)
    return 1


def main():
    ap = argparse.ArgumentParser()
    for tool in ("cciigs", "asmiigs", "linkiigs", "diskiigs"):
        ap.add_argument("--" + tool, type=Path, required=True)
    ap.add_argument("--runtime-dir", type=Path, required=True, help="stdlib/runtime (rt.s, crt0.s)")
    ap.add_argument("--include", type=Path, required=True, help="apps/cciigs/include")
    ap.add_argument("--emulator", type=Path)
    ap.add_argument("--finder-image", type=Path)
    ap.add_argument("--work", type=Path)
    ap.add_argument("--seeds", default="1,2,3," + ",".join(str(s) for s in fuzz.REGRESS))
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
        print(f"SKIP: no GS/OS Finder disk at {finder} (set ROSETTA_GSOS_FINDER_IMAGE)")
        return 1 if required else 77

    work = (args.work or Path(tempfile.mkdtemp(prefix="gsos-shape-"))).resolve()
    work.mkdir(parents=True, exist_ok=True)
    emu = work / "emu"                       # a private emulator copy, never the shared build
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
            raise RuntimeError(f"{Path(str(argv[0])).name} rc={r.returncode}: {r.stderr.strip()}")
        return r

    rt_dir = args.runtime_dir.resolve()
    try:
        run(args.asmiigs, rt_dir / "rt.s", "-o", work / "rt.o")
        run(args.asmiigs, rt_dir / "crt0.s", "-o", work / "crt0.o")
    except (RuntimeError, subprocess.TimeoutExpired) as e:
        return fail(f"runtime build: {e}")

    def build(tag, src, flags):
        c, s, o, s16 = (work / f"{tag}{x}" for x in (".c", ".s", ".o", ".s16"))
        c.write_text(src, newline="\n")
        run(args.cciigs, *flags, "-I", args.include, c, "-o", s)
        run(args.asmiigs, s, "-o", o)
        run(args.linkiigs, "--format", "s16", work / "crt0.o", o, work / "rt.o", "-o", s16)
        image = work / f"{tag}.po"
        shutil.copyfile(finder, image)
        denv = dict(os.environ, SOURCE_DATE_EPOCH="1700000000")
        run(args.diskiigs, "delete", image, "SYSTEM/START", env=denv)
        run(args.diskiigs, "add", image, s16, "SYSTEM/START", "B3", "0000", env=denv)
        return image

    def boot(label, image, clauses):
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
        except subprocess.TimeoutExpired:
            return None, out, "TIMEOUT"
        text = (p.stdout or "") + (p.stderr or "")
        (out / "log.txt").write_text(text, encoding="utf-8", errors="replace")
        return text, out, None

    def le(words):
        return [(OUT + 4 * i + k, (w >> (8 * k)) & 0xFF) for i, w in enumerate(words) for k in range(4)]

    failures = 0
    neg = None
    for seed in (int(s) for s in args.seeds.split(",") if s):
        sentinel = 0x7E570000 | (seed & 0xFFFF)
        src, expect = fuzz.Gen(seed).program(out=OUT, sentinel=sentinel)
        for shape, flags in SHAPES:
            tag = f"s{seed}_{shape}"
            try:
                image = build(tag, src, flags)
            except (RuntimeError, subprocess.TimeoutExpired) as e:
                failures += 1
                print(f"  FAIL  seed {seed}, {shape}: build: {e}")
                continue
            text, out, err = boot(tag, image, le(expect)[-4:])     # the sentinel's 4 bytes
            if err:
                failures += 1
                print(f"  FAIL  seed {seed}, {shape}: {err}")
                continue
            m = re.search(r"IIGS ASSERT: (\d+) checks -> (\S+)", text)
            blob, _meta, problem = read_e1_artifact(out, text)
            got = None
            if blob is not None and not problem:
                base = OUT & 0xFFFF
                got = [int.from_bytes(blob[base + 4 * i: base + 4 * i + 4], "little")
                       for i in range(len(expect))]
            bad = []
            if problem:
                bad.append("bank $E1 dump: " + problem)
            if not m or int(m.group(1)) != 4 or m.group(2) != "ALL":
                bad.append("sentinel assert: " + (m.group(0) if m else "none reported"))
            if got is not None:
                bad += [f"o[{i}] = ${g:08X}, oracle ${e:08X}"
                        for i, (g, e) in enumerate(zip(got, expect)) if g != e]
            print(f"  {'PASS' if not bad else 'FAIL'}  seed {seed}, {shape}: {len(expect)} words"
                  + ("" if not bad else "; " + "; ".join(bad[:6])))
            failures += bool(bad)
            if not bad and neg is None:
                neg = (tag, image, expect)
    if neg is None:
        return fail("no run passed, so there is no negative control to make")
    tag, image, expect = neg
    wrong = le(expect)[-4:]
    wrong[0] = (wrong[0][0], wrong[0][1] ^ 0xFF)
    text, _out, err = boot(tag + "_negative", image, wrong)
    m = re.search(r"IIGS ASSERT: (\d+) checks -> (\S+)", text or "")
    if err or not m or int(m.group(1)) != 4 or m.group(2) == "ALL":
        failures += 1
        print("  FAIL  negative control did not fail: the gate is not observing values")
    elif not re.search(r"peek:%06X == \$%X .*actual=\$%X .*FAIL" %
                       (wrong[0][0], wrong[0][1], wrong[0][1] ^ 0xFF), text):
        failures += 1
        print("  FAIL  negative control failed without reporting the true value")
    else:
        print(f"  PASS  negative control ({tag}): a wrong sentinel byte fails with the true value")
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
