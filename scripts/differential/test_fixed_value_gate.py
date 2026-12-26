#!/usr/bin/env python3
"""Negative controls for rt_fixed_fmul_value.  Ledger LOOPA-09 / LOOPX-01.

The value gate used to report CTest "Passed" whenever it could not reach the
oracle: an absent emulator, a present one that crashed, refused the binary or
printed nothing, and a transcript-only fake were all an "environment skip" that
returned 0 to a registration with no SKIP_RETURN_CODE (audit A18-A21).  A
program that stored the right bytes and then hit BRK passed too, because only
the assert text was read (A42).  And the run wrote its artifacts into the
emulator's install directory (A43-A46).

Two modes, registered as two tests:

  --mode fake   needs no emulator.  Drives fixed_value_harness.py against a
                missing path and against the fake GSSquared (silent,
                transcript, brk, crash) built from fakes/fake_gssquared.c.
                Absent must be a declared skip (77, or 1 under
                ROSETTA_REQUIRE_GSSQUARED); every fake must be a FAILURE.
  --mode real   needs a runnable GSSquared (exit 77 otherwise).  The genuine
                fixture must pass and must leave no spike_* / gs2-bram.bin
                beside the emulator; variants that BRK after storing, jump
                wild after storing, or are refused at injection must FAIL.
"""
from __future__ import annotations

import argparse
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from emulator import EmulatorConfigError, GssquaredDriver, require_gssquared  # noqa: E402

HARNESS = HERE / "fixed_value_harness.py"


def run_harness(args, fixture: Path, workdir: Path, *, gssquared=None,
                env_overrides=None) -> tuple[int, str]:
    cmd = [sys.executable, "-I", str(HARNESS),
           "--asmiigs", str(args.asmiigs), "--linkiigs", str(args.linkiigs),
           "--rt-fixed", str(args.rt_fixed), "--fixture", str(fixture),
           "--workdir", str(workdir)]
    if gssquared is not None:
        cmd += ["--gssquared", str(gssquared)]
    env = dict(os.environ)
    for key in ("ROSETTA_REQUIRE_GSSQUARED", "ROSETTA_FAKE_GSQ_MODE"):
        env.pop(key, None)
    for key, value in (env_overrides or {}).items():
        if value is None:
            env.pop(key, None)
        else:
            env[key] = value
    proc = subprocess.run(cmd, capture_output=True, text=True, env=env, timeout=600)
    return proc.returncode, (proc.stdout or "") + (proc.stderr or "")


def variant(fixture: Path, workdir: Path, name: str, before_spin: str = "",
            after_spin: str = "") -> Path:
    """The genuine fixture with code spliced around its `_spin` line."""
    text = fixture.read_text(encoding="utf-8")
    spin = "_spin   BRA _spin\n"
    if spin not in text:
        raise SystemExit(f"FAIL: fixture no longer has the line {spin!r}")
    text = text.replace(spin, before_spin + spin + after_spin)
    workdir.mkdir(parents=True, exist_ok=True)
    out = workdir / f"fmul_{name}.s"
    out.write_text(text, encoding="utf-8", newline="\n")
    return out


def snapshot(directory: Path) -> dict[str, tuple[int, int]]:
    """Names, sizes and mtimes of what a run could leave beside the emulator."""
    found = {}
    for path in directory.iterdir():
        if path.name.startswith("spike_") or path.name == "gs2-bram.bin":
            st = path.stat()
            found[path.name] = (st.st_size, st.st_mtime_ns)
    return found


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--mode", choices=("fake", "real"), required=True)
    ap.add_argument("--asmiigs", required=True, type=Path)
    ap.add_argument("--linkiigs", required=True, type=Path)
    ap.add_argument("--rt-fixed", required=True, type=Path)
    ap.add_argument("--fixture", required=True, type=Path)
    ap.add_argument("--workdir", required=True, type=Path)
    ap.add_argument("--fake", type=Path, help="fake_gssquared executable (--mode fake)")
    args = ap.parse_args()
    args.workdir.mkdir(parents=True, exist_ok=True)

    failures: list[str] = []

    def expect(label: str, got: tuple[int, str], want_rc: int, must_say: str = "") -> None:
        rc, out = got
        ok = rc == want_rc and (not must_say or must_say in out)
        print(f"  {'PASS' if ok else 'FAIL'}  {label}: rc={rc} (want {want_rc})")
        if not ok:
            failures.append(label)
            print("        " + "\n        ".join(out.strip().splitlines()[-12:]))
            return
        # An expected failure retains its private run dirs for diagnosis; this
        # fixture has consumed that evidence, so remove exactly those dirs.
        m = re.search(r"evidence retained at: (.*)", out)
        if m:
            for d in m.group(1).split(", "):
                p = Path(d.strip())
                if p.name.startswith("rosetta_fvh_") and p.is_dir():
                    shutil.rmtree(p, ignore_errors=True)

    if args.mode == "fake":
        if not args.fake or not args.fake.is_file():
            print(f"FAIL: --fake {args.fake} is not a file")
            return 1
        missing = args.workdir / "no-such-dir" / "GSSquared.exe"
        expect("absent emulator is a declared skip",
               run_harness(args, args.fixture, args.workdir / "absent",
                           gssquared=missing), 77, "SKIP:")
        expect("absent emulator under ROSETTA_REQUIRE_GSSQUARED=1 is a failure",
               run_harness(args, args.fixture, args.workdir / "absent_req",
                           gssquared=missing,
                           env_overrides={"ROSETTA_REQUIRE_GSSQUARED": "1"}), 1)
        expect("absent emulator under ROSETTA_REQUIRE_GSSQUARED=true is a failure",
               run_harness(args, args.fixture, args.workdir / "absent_true",
                           gssquared=missing,
                           env_overrides={"ROSETTA_REQUIRE_GSSQUARED": "true"}), 1)
        expect("a nonexistent ROSETTA_EMULATOR_GSSQUARED is a failure (INT-16)",
               run_harness(args, args.fixture, args.workdir / "bad_env",
                           env_overrides={"ROSETTA_EMULATOR_GSSQUARED": str(missing)}), 1)
        # Each fake must fail, and for the reason that layer exists to catch.
        for mode, reason in (("silent", "no `A2GSPU PINS:` identity line"),
                             ("transcript", "does not describe the executable"),
                             ("brk", "does not describe the executable"),
                             ("selfpins", "wrote no spike_e1.bin"),
                             ("crash", "did not complete a run")):
            expect(f"fake emulator ({mode}) is a failure, not a pass or a skip",
                   run_harness(args, args.fixture, args.workdir / f"fake_{mode}",
                               gssquared=args.fake,
                               env_overrides={"ROSETTA_FAKE_GSQ_MODE": mode}), 1, reason)
    else:
        try:
            exe = GssquaredDriver.detect()
        except EmulatorConfigError as e:
            print(f"FAIL: rt_fixed_fmul_value_real_controls - {e}")
            return 1
        if not exe:
            if require_gssquared():
                print("FAIL: rt_fixed_fmul_value_real_controls - GSSquared.exe not "
                      "found [ROSETTA_REQUIRE_GSSQUARED is set]")
                return 1
            print("SKIP: rt_fixed_fmul_value_real_controls - GSSquared.exe not found")
            return 77
        exe_dir = Path(exe).resolve().parent
        print(f"emulator under test: {Path(exe).resolve()}")
        before = snapshot(exe_dir)
        expect("the genuine fixture passes on the real emulator",
               run_harness(args, args.fixture, args.workdir / "genuine"), 0, "PASS:")
        after = snapshot(exe_dir)
        clean = before == after
        print(f"  {'PASS' if clean else 'FAIL'}  the run left nothing beside the "
              f"emulator ({exe_dir})")
        if not clean:
            changed = sorted(set(before.items()) ^ set(after.items()))
            print(f"        changed: {sorted({name for name, _ in changed})}")
            failures.append("artifacts written beside the emulator")
        cases = (
            ("brk", "        BRK $00\n", "", "stores the right product, then BRK",
             "status=CRASH_BRK"),
            ("wild", "        JML $FFFFF0\n", "", "stores the right product, then jumps wild",
             "did not end cleanly"),
            ("big", "", "        DS 60000\n", "is refused at injection (would wrap the bank)",
             "refused the binary"),
        )
        for name, before_spin, after_spin, what, reason in cases:
            fixture = variant(args.fixture, args.workdir / name, name, before_spin, after_spin)
            expect(f"a program that {what} FAILS",
                   run_harness(args, fixture, args.workdir / name), 1, reason)

    print()
    if failures:
        print(f"FAIL: rt_fixed_fmul_value {args.mode} controls - {len(failures)}: {failures}")
        return 1
    print(f"PASS: rt_fixed_fmul_value {args.mode} controls")
    return 0


if __name__ == "__main__":
    sys.exit(main())
