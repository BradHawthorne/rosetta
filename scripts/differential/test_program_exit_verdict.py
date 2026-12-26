#!/usr/bin/env python3
"""run_to_prompt separates errors after a crt0 exit from errors during the run.

Ledger LOOPA-12, audit A38.  The child is mocked; its stdout and its
A2GSPU_CALLSTREAM records follow the shapes captured from GSSquared
0.11.1881+813914fe running fixtures/crt0_exit/prog.c as SYSTEM/START: the
boot path's own QuitGS (bank $00), the program's SANEShutDown at $04:3565 and
QuitGS at $04:356A, then three failing stack-entry returns with their
`<-- SYSTEM/LOADER ERROR` banners.

The guards matter as much as the positive case: an error BEFORE the exit, a
QuitGS that is not crt0's exit shape, a BRK, an unexplained error line, or a
missing call stream must all stay crashed.
"""
from __future__ import annotations

import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parent))
from emulator import GssquaredDriver  # noqa: E402


def call(seq, frame, kind, caller, word=0, gsos=None):
    rec = {"event": "callstream.call", "frame": frame, "cycles": frame * 40000,
           "ev": "c", "seq": seq, "word": word, "kind": kind, "caller": caller}
    if gsos is not None:
        rec["gsos"] = gsos
    return rec


def ret(frame, kind, word=0, gsos=None, carry=0, err=0):
    rec = {"event": "callstream.ret", "frame": frame, "cycles": frame * 40000 + 99,
           "ev": "r", "word": word, "kind": kind, "carry": carry, "err": err}
    if gsos is not None:
        rec["gsos"] = gsos
    return rec


BOOT_QUIT = [call(1209, 379, 1, 0x006CC4, gsos=0x2029)]
# SANEShutDown makes its own nested tool call ($0D01 from bank $FE) before it
# returns, exactly as captured; the exit is the next call at the same level.
CRT0_EXIT = [call(1508, 488, 0, 0x043565, word=0x030A),
             call(1509, 488, 0, 0xFED41C, word=0x0D01), ret(488, 0, word=0x0D01),
             ret(488, 0, word=0x030A),
             call(1510, 488, 1, 0x04356A, gsos=0x2029)]
POST_ERRORS = [call(2000, 656, 2, 0x04CD7E, gsos=0x202C), ret(656, 2, gsos=0x202C, carry=1, err=0x11),
               call(2100, 675, 2, 0x066155, gsos=0x001C), ret(675, 2, gsos=0x001C, carry=1, err=0x61),
               call(2200, 688, 2, 0x0612BA, gsos=0x200A), ret(688, 2, gsos=0x200A, carry=1, err=0x4F)]
BANNERS = ("IIGS GSOS: ret (class-0) carry=1 err=$0011  <-- SYSTEM/LOADER ERROR\n"
           "IIGS GSOS: ret (class-0) carry=1 err=$0061  <-- SYSTEM/LOADER ERROR\n"
           "IIGS GSOS: ret (class-0) carry=1 err=$004F  <-- SYSTEM/LOADER ERROR\n")


class ProgramExitVerdictTests(unittest.TestCase):
    def setUp(self):
        self.ws = tempfile.TemporaryDirectory(prefix="program-exit-verdict-")
        self.addCleanup(self.ws.cleanup)
        self.root = Path(self.ws.name)
        self.exe = self.root / "oracle.exe"
        self.exe.write_bytes(b"controlled subprocess fixture")
        self.image = self.root / "volume.po"
        disk = bytearray(143360)
        disk[0x404] = 0xF0
        self.image.write_bytes(disk)
        self.run_dir = self.root / "private-run"
        self.run_dir.mkdir()
        self.env = None

    def _run(self, records, *, banners=BANNERS, status="GSOS_ERROR", gsos_err=0x4F,
             brk=0, extra_out="", write_stream=True):
        def child(cmd, *, cwd, env, **options):
            self.env = dict(env)
            stream = env.get("A2GSPU_CALLSTREAM")
            if write_stream and stream:
                Path(stream).write_text("".join(json.dumps(r) + "\n" for r in records))
            stdout = (
                "A2GSPU SPIKE: headless mode enabled, 900 frames\n"
                "IIGS TOOLBOX: ret TextStartUp ($020C) carry=0 err=$0000\n"
                + banners + extra_out +
                "SPIKE TRACE: wrote spike_trace.bin (127372 SHR writes)\n"
                "SPIKE E1: SHR-window $2000-$9FFF nonzero=20000/32768 distinct=32 "
                "hash=5FB1234547E63FC7\n"
                f"GSDIAG: status={status} rc=0 gate=none gsos_err=${gsos_err:04X} brk={brk} "
                "scb=640 hash=5FB1234547E63FC7 warnings=0 cycles=1\n")
            return subprocess.CompletedProcess(cmd, 0, stdout, "")

        with patch.object(GssquaredDriver, "detect", return_value=str(self.exe)), \
                patch("tempfile.mkdtemp", return_value=str(self.run_dir)), \
                patch("subprocess.run", side_effect=child):
            return GssquaredDriver().run_to_prompt(self.image, timeout_seconds=1,
                                                   deterministic=True, frames=900)

    def test_callstream_is_armed_in_the_private_directory(self):
        self._run(BOOT_QUIT + CRT0_EXIT + POST_ERRORS)
        stream = Path(self.env.get("A2GSPU_CALLSTREAM", ""))
        self.assertEqual(stream.parent, self.run_dir)

    def test_errors_after_crt0_exit_are_exited_not_crashed(self):
        state = self._run(BOOT_QUIT + CRT0_EXIT + POST_ERRORS)
        self.assertEqual(state.exit_reason, "exited", state.error)
        self.assertTrue(state.success)
        info = state.telemetry["program_exit"]
        self.assertTrue(info["explained"])
        self.assertEqual(info["quit_caller"], "$04356A")
        self.assertEqual([e["err"] for e in info["post_exit_gsos_errors"]],
                         ["$0011", "$0061", "$004F"])

    def test_error_before_exit_is_still_crashed(self):
        early = [call(1400, 450, 2, 0x043400, gsos=0x2010),
                 ret(450, 2, gsos=0x2010, carry=1, err=0x46)]
        banners = "IIGS GSOS: ret (class-0) carry=1 err=$0046  <-- SYSTEM/LOADER ERROR\n" + BANNERS
        state = self._run(BOOT_QUIT + early + CRT0_EXIT + POST_ERRORS, banners=banners)
        self.assertEqual(state.exit_reason, "crashed")
        self.assertFalse(state.telemetry["program_exit"]["explained"])

    def test_boot_quit_alone_does_not_explain_errors(self):
        # The boot path's QuitGS precedes every program; a program that fails
        # and never exits must not borrow it.
        state = self._run(BOOT_QUIT + POST_ERRORS)
        self.assertEqual(state.exit_reason, "crashed")

    def test_quit_not_preceded_by_crt0_shutdown_does_not_explain(self):
        bare = [call(1509, 488, 1, 0x04356A, gsos=0x2029)]
        state = self._run(BOOT_QUIT + bare + POST_ERRORS)
        self.assertEqual(state.exit_reason, "crashed")

    def test_failed_shutdown_does_not_explain(self):
        failed = [dict(r) for r in CRT0_EXIT]
        failed[3] = ret(488, 0, word=0x030A, carry=1, err=0x0A01)
        state = self._run(BOOT_QUIT + failed + POST_ERRORS)
        self.assertEqual(state.exit_reason, "crashed")

    def test_brk_is_still_crashed(self):
        state = self._run(BOOT_QUIT + CRT0_EXIT + POST_ERRORS, status="CRASH_BRK", brk=1)
        self.assertEqual(state.exit_reason, "crashed")

    def test_unexplained_error_line_is_still_crashed(self):
        state = self._run(BOOT_QUIT + CRT0_EXIT + POST_ERRORS,
                          extra_out="SYSTEM ERROR $0911\n")
        self.assertEqual(state.exit_reason, "crashed")

    def test_banner_without_a_record_is_still_crashed(self):
        state = self._run(BOOT_QUIT + CRT0_EXIT + POST_ERRORS,
                          banners=BANNERS + BANNERS.splitlines(True)[0])
        self.assertEqual(state.exit_reason, "crashed")

    def test_missing_callstream_is_still_crashed(self):
        state = self._run(BOOT_QUIT + CRT0_EXIT + POST_ERRORS, write_stream=False)
        self.assertEqual(state.exit_reason, "crashed")


if __name__ == "__main__":
    unittest.main()
