#!/usr/bin/env python3
"""Prove the emulator's CTRL rail is drivable from Rosetta.  Ledger INT-21.

Before this, Rosetta drove only the env/spike surface: launch, boot, regex the
stdout for a `GSDIAG:` line, exit.  One shot per process, no way to ask a
follow-up question.  The emulator exposes 62 CTRL verbs -- `read`, `assert`,
`cpu`, `poke`, `verify`, `run-until` -- and Rosetta used none of them; the only
client was PowerShell, under `tools/a2rail/`.  That, rather than any single bug,
was the largest gap in the closed loop.

This test is deliberately small.  It proves the surface is reachable and
trustworthy from Python -- session opens, commands are answered in order, a
value read back from guest memory is the value that was written, and a wrong
assertion actually FAILS.  That last part is the point: an assert that has never
been seen to fail is not evidence.  Every assertion here uses `==`, and each is
paired with a negative control.  Two former emulator defects are now asserted as
fixed rather than worked around (audit A37): the JSON envelope's `ok` agrees
with the verdict (GSQ-01: it used to read ok:false for a PASS), and an
unevaluable clause FAILs as `assert-unevaluated` instead of passing `!=`
(GSQ-07).  If either regresses, this test fails.

Returns 77 when the emulator or boot image is absent, so CTest records a skip;
`ROSETTA_REQUIRE_GSSQUARED=1` makes missing prerequisites a failure instead.
"""
from __future__ import annotations

import argparse
import json
import os
import shutil
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from emulator import (REQUIRE_ENV, CtrlError, CtrlSession, CtrlStop, EmulatorConfigError,  # noqa: E402
                      GssquaredDriver, require_gssquared)

def _skip(msg: str) -> int:
    if require_gssquared():
        print(f"FAIL: ctrl_session - {msg} [{REQUIRE_ENV} is set]")
        return 1
    print(f"SKIP: ctrl_session - {msg} [set {REQUIRE_ENV}=1 to make this a failure]")
    return 77


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--image", default=os.environ.get("ROSETTA_BOOT_IMAGE"))
    args = ap.parse_args()

    try:
        exe = GssquaredDriver.detect()
    except EmulatorConfigError as e:
        print(f"FAIL: ctrl_session - {e}")     # misconfiguration is never a skip
        return 1
    if not exe:
        return _skip("GSSquared.exe not found")

    image = Path(args.image) if args.image else Path(
        os.environ.get("ROSETTA_BOOT_IMAGE", ""))   # the fork keeps boot inputs in corpus/
    if not image.exists():
        return _skip(f"boot image not present ({image}); set ROSETTA_BOOT_IMAGE")

    failures: list[str] = []

    def check(label: str, ok: bool, detail: str = "") -> None:
        print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
        if not ok:
            failures.append(label)

    try:
        with CtrlSession(GssquaredDriver(), image, timeout_seconds=60) as s:
            normal_dir = s._dir
            cpu = s.send("cpu")
            check("cpu answers with a program counter",
                  cpu.status == "OK" and "PC=" in cpu.text, cpu.text[:56])

            # Write a known value into main-bank RAM and read it back.  This is
            # a *computed* assertion: the value proves the write, the read and
            # the address decode all agree, not merely that a command returned.
            poke = s.send("poke 00:0300 DE AD BE EF")
            check("poke into main-bank RAM", poke.status == "OK", poke.text[:56])

            good = s.assert_("peek:000300==$DE")
            check("assert reads back the byte that was written",
                  good.status == "PASS", good.text[:56])

            # Negative control.  An assert that has never been observed to fail
            # is not evidence, so a green assert alone proves nothing.
            bad = s.assert_("peek:000300==$99")   # a wrong VALUE, not a refused literal
            check("a WRONG assertion actually fails",
                  bad.status == "FAIL", bad.text[:56])

            # GSQ-01, fixed fork-side: the a2ctrl-reply-v2 envelope must carry
            # ok:true for a PASS and ok:false for a FAIL, and agree with its
            # own text.  CtrlReply marks any disagreement INCONSISTENT.  This
            # used to be check(..., True), which could not fail (audit A37).
            jpass = s.send("json assert peek:000300==$DE")
            check("JSON envelope: a true assertion is status PASS with ok:true (GSQ-01)",
                  jpass.envelope is not None and jpass.status == "PASS"
                  and jpass.envelope.get("ok") is True and jpass.ok,
                  jpass.text[:96])
            jfail = s.send("json assert peek:000300==$99")
            check("JSON envelope: a false assertion is status FAIL with ok:false",
                  jfail.envelope is not None and jfail.status == "FAIL"
                  and jfail.envelope.get("ok") is False and not jfail.ok,
                  jfail.text[:96])

            # GSQ-07, fixed fork-side: an unknown field used to read as the
            # sentinel -999999, which PASSED `!=`.  It must now FAIL, in its
            # own word.  A regression would turn unevaluable checks green.
            unk = s.assert_("nosuchfield!=5")
            check("an unevaluable clause FAILS as assert-unevaluated (GSQ-07)",
                  unk.status == "FAIL" and unk.unevaluated and not unk.ok,
                  unk.text[:96])

            check("sequence stayed contiguous", s._seq >= 7, f"seq={s._seq}")
        check("a successful session removes its private working directory",
              not normal_dir.exists())

        # Audit A39: CtrlSession never armed A2GSPU_STOP_ON_FAULT (the SPIKE
        # path always has), so a program that stored its result and then hit
        # BRK was acked `status=OK ... PC $7E:0000->$E1:0010` -- ok=True, the
        # crash visible only as a PC inside the BRK handler.  A guest fault
        # must not be acked OK by default.  Native mode, store A to
        # $E11E26, then BRK; the control is the same program parked on BRA *.
        prog = bytes.fromhex("18FBC230A95AA58F261EE1")
        with tempfile.TemporaryDirectory(prefix="rosetta-ctrl-fault-") as tmp:
            for name, tail, want in (("brk", "000080FE", "HALT"), ("spin", "80FE", "OK")):
                path = Path(tmp) / f"{name}.bin"
                path.write_bytes(prog + bytes.fromhex(tail))
                with CtrlSession(GssquaredDriver(), image, timeout_seconds=60) as f:
                    for cmd in ("run 30", f"load 7E0000 {path}", "setreg pc 7E0000"):
                        r = f.send(cmd)
                        if r.status != "OK":
                            check(f"{name}: {cmd.split()[0]} accepted", False, r.text[:96])
                    # LOOPX-02 item 2: run_until classifies from the payload.
                    # spin reaches its BRA * at $7E000B.  brk has BRK at $7E000B
                    # and its BRA * at $7E000D, so that target lies past the fault.
                    try:
                        until = f.run_until(0x7E000B if name == "spin" else 0x7E000D, 1000)
                        reason, ucycles = "target_reached", until.cycles
                    except CtrlStop as stop:
                        reason, ucycles = stop.stop_reason, stop.reply.cycles
                    if name == "spin":
                        check("run_until reaches the BRA * and reports in-command cycles",
                              reason == "target_reached" and (ucycles or 0) > 0,
                              f"{reason} cycles={ucycles}")
                        try:
                            f.run_until(0x7E0000, 50)     # behind the spin: unreachable
                            reason = "target_reached"
                        except CtrlStop as stop:
                            reason = stop.stop_reason
                        check("negative control: an unreachable target is budget_exhausted",
                              reason == "budget_exhausted", reason)
                    else:
                        check("run_until across a guest BRK stops as halted, not reached",
                              reason == "halted", reason)
                    run = f.send("run 5")
                    stored = f.assert_("peek:E11E26==$5A")
                if name == "brk":
                    check("a guest BRK is NOT acked OK by default (A39: STOP_ON_FAULT armed)",
                          run.status == want and not run.ok, run.text[:96])
                else:
                    check("control: the same program parked on BRA * runs 5 frames OK",
                          run.status == want and run.ok, run.text[:96])
                check(f"{name}: the stored value is readable after the run",
                      stored.status == "PASS", stored.text[:56])

        # The emulator has an explicit idle-timeout diagnostic.  Losing that
        # log on context exit turns a diagnosable exit into an opaque rc=0.
        failure = None
        try:
            with CtrlSession(GssquaredDriver(), image, timeout_seconds=10,
                             idle_timeout=1) as idle:
                deadline = time.monotonic() + 5
                while idle._proc.poll() is None and time.monotonic() < deadline:
                    time.sleep(0.02)
                check("the emulator exits after its configured idle timeout",
                      idle._proc.poll() is not None)
                idle.send("cpu", timeout=0.1)
        except CtrlError as e:
            failure = e
        check("a command after emulator exit fails", failure is not None)
        diagnostic_dir = getattr(failure, "diagnostics_dir", None)
        check("the failure identifies preserved diagnostics",
              diagnostic_dir is not None and diagnostic_dir.is_dir(),
              str(diagnostic_dir) if diagnostic_dir is not None else str(failure))
        check("the failure explains the emulator's actual exit reason",
              failure is not None and "idle timeout" in str(failure).lower())
        if diagnostic_dir is not None and diagnostic_dir.is_dir():
            try:
                log = (diagnostic_dir / "_ctrl_session.log").read_text(
                    encoding="utf-8", errors="replace")
                check("the emulator log survives session cleanup",
                      "idle timeout" in log.lower())
                check("the unanswered command and previous reply survive",
                      (diagnostic_dir / "cmd.2").read_text() == "cpu"
                      and (diagnostic_dir / "ack.1").is_file())
                manifest = json.loads((diagnostic_dir / "failure.json").read_text())
                check("failure metadata identifies the command and effective timeout",
                      manifest["command"] == "cpu" and manifest["sequence"] == 2
                      and manifest["exit_code"] == 0
                      and manifest["timeout_seconds"] == 0.1)
                fc = manifest.get("failure_contract") or {}
                check("LOOP-02 failure_contract exposes detector/capability/budget/state",
                      fc.get("schema") == "rosetta-loop02-failure-v1"
                      and fc.get("capability") == "ctrl"
                      and fc.get("detector") == "ctrl-command-failure"
                      and "command_timeout_seconds" in (fc.get("budget") or {})
                      and (fc.get("last_guest_state") or {}).get("sequence") == 2
                      and fc.get("command") == "cpu")
            finally:
                # This expected-failure fixture has consumed its evidence.
                # The path comes from this session's private mkdtemp.
                shutil.rmtree(diagnostic_dir)
    except CtrlError as e:
        print(f"FAIL: ctrl_session - {e}")
        return 1

    print()
    if failures:
        print(f"FAIL: ctrl_session - {len(failures)} assertion(s): {failures}")
        return 1
    print("PASS: ctrl_session - the CTRL rail is drivable from Python; a value "
          "written to guest RAM reads back, a wrong assertion fails, and "
          "failed-session diagnostics survive cleanup")
    return 0


if __name__ == "__main__":
    sys.exit(main())
