"""LOOP-02 instrumentation failure-mode contract.

Enumerate SPIKE/CTRL failure paths and require:
  detector/capability, budget, command, last guest state, diagnostics,
  retained artifacts; missing evidence must not score success.

INT-24 (CTRL idle-exit) and INT-25 (SPIKE timeout) remain the two proven
foundations; this module extends coverage to crash, invalid/missing image,
toolbox/loader fault, budget-exhausted/stuck guest, malformed command, and
missing trace/state.
"""
from __future__ import annotations

import json
import re
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from emulator import CtrlError, CtrlSession, EmulatorConfigError, GssquaredDriver

# LOOPA-12 / A48: the vocabulary below is the fork's, not invented. The
# transcripts under fixtures/gsdiag_real/ are verbatim subsets of real
# GSSquared runs (PROVENANCE.txt), and FORK_STATUSES is what
# a2gspu_spike.cpp prints (checked against the fork source when present).
REAL = Path(__file__).resolve().parent / "fixtures" / "gsdiag_real"
FORK_STATUSES = {"OK", "GATE_FAIL", "CRASH_BRK", "HANG", "GSOS_ERROR", "STALLED"}
FORK_GATES = {"none", "PASS", "FAIL", "BLESSED"}


def real_transcript(name: str) -> str:
    lines = (REAL / (name + ".txt")).read_text(encoding="utf-8").splitlines()
    return "\n".join(ln for ln in lines if not ln.startswith("#")) + "\n"


def real_exit_code(text: str) -> int:
    return int(re.search(r"GSDIAG: .*?\brc=(-?\d+)", text).group(1))


REQUIRED_CONTRACT_KEYS = (
    "schema", "capability", "detector", "budget", "command", "last_guest_state",
)


class Loop02FailureContractTests(unittest.TestCase):
    def setUp(self):
        self.workspace = tempfile.TemporaryDirectory(prefix="loop02-contract-")
        self.addCleanup(self.workspace.cleanup)
        self.root = Path(self.workspace.name)
        self.exe = self.root / "oracle.exe"
        self.exe.write_bytes(b"controlled subprocess fixture")
        self.image = self.root / "volume.po"
        disk = bytearray(143360)
        disk[0x404] = 0xF0
        self.image.write_bytes(disk)
        self.run_dir = self.root / "private-run"
        self.run_dir.mkdir()

    def _run(self, stdout, stderr, *, timeout=False, exit_code=0, partial_dump=True,
             raised_timeout=None, require_progress=True, max_tool_errors=None,
             frames=None):
        def child(cmd, *, cwd, env, **options):
            self.assertEqual(Path(cwd), self.run_dir)
            if partial_dump:
                text = bytearray([0xA0] * 2048)
                text[:5] = bytes(c | 0x80 for c in b"FAULT")
                Path(env["A2GSPU_TEXTDUMP"]).write_bytes(text)
                (self.run_dir / "spike_e1.bin").write_bytes(bytes(range(256)) * 256)
            if timeout:
                raise subprocess.TimeoutExpired(
                    cmd, options["timeout"] if raised_timeout is None else raised_timeout,
                    output=stdout, stderr=stderr)
            return subprocess.CompletedProcess(cmd, exit_code, stdout, stderr)

        kwargs = dict(timeout_seconds=1, require_progress=require_progress,
                      capture_memory=[(0xE10010, 4)])
        if max_tool_errors is not None:
            kwargs["max_tool_errors"] = max_tool_errors
        if frames is not None:
            kwargs["frames"] = frames
        with patch.object(GssquaredDriver, "detect", return_value=str(self.exe)), \
                patch("tempfile.mkdtemp", return_value=str(self.run_dir)), \
                patch("subprocess.run", side_effect=child):
            return GssquaredDriver().run_to_prompt(self.image, **kwargs)

    def _assert_contract(self, state, *, detector_substr=None):
        self.assertFalse(state.success)
        self.assertIn("diagnostics", state.telemetry)
        self.assertIn("failure_contract", state.telemetry)
        fc = state.telemetry["failure_contract"]
        for key in REQUIRED_CONTRACT_KEYS:
            self.assertIn(key, fc)
        self.assertEqual(fc["schema"], "rosetta-loop02-failure-v1")
        self.assertEqual(fc["capability"], "spike")
        if detector_substr:
            self.assertIn(detector_substr, fc["detector"])
        self.assertIn("frames", fc["budget"])
        self.assertTrue(fc["command"])
        diagnostics = state.telemetry["diagnostics"]
        ddir = Path(diagnostics["directory"])
        self.assertTrue(ddir.is_dir())
        self.assertTrue(Path(diagnostics["manifest"]).is_file())
        manifest = json.loads(Path(diagnostics["manifest"]).read_text(encoding="utf-8"))
        self.assertEqual(manifest["exit_reason"], state.exit_reason)
        self.assertIn("failure_contract", manifest)
        self.assertIn("evidence", manifest)
        self.assertIn(str(ddir), state.error)
        # Missing evidence must remain a failed run.
        if state.telemetry.get("screen_capture") == "absent":
            self.assertFalse(state.success)

    def test_timeout_retains_loop02_contract(self):
        state = self._run(b"partial\n", b"BRK at 00:8000\n", timeout=True,
                          raised_timeout=0.25)
        self.assertEqual(state.exit_reason, "timeout")
        self._assert_contract(state, detector_substr="timeout")
        self.assertEqual(state.telemetry["failure_contract"]["budget"]
                         ["effective_timeout_seconds"], 0.25)

    def test_crash_retains_diagnostics_and_contract(self):
        out = real_transcript("crash_brk")
        state = self._run(out, "", exit_code=real_exit_code(out), require_progress=False)
        self.assertEqual(state.exit_reason, "crashed")
        self.assertEqual(state.telemetry["gsdiag"]["status"], "CRASH_BRK")
        self._assert_contract(state, detector_substr="gsos-fault")
        self.assertTrue(self.run_dir.exists())
        self.assertTrue((self.run_dir / "_rosetta_stdout.log").is_file())

    def test_tool_errors_retain_contract(self):
        out = (
            "headless mode enabled\n"
            "IIGS TOOLBOX: ret ReadGS ($2012) carry=1 err=$0043\n"
            "IIGS TOOLBOX: ret WriteGS ($2013) carry=1 err=$0043\n"
            "SPIKE E1: nonzero=100/32768 distinct=32 hash=AABBCCDDEEFF0011\n"
            "SPIKE TRACE: (100 SHR writes)\n"
            "GSDIAG: status=OK rc=0 gate=none gsos_err=$0000 brk=0\n"
        )
        state = self._run(out, "", exit_code=0, max_tool_errors=0,
                          require_progress=False)
        self.assertEqual(state.exit_reason, "tool-errors")
        self._assert_contract(state, detector_substr="toolbox")

    def test_budget_exhausted_stuck_guest_retains_contract(self):
        out = (
            "headless mode enabled\n"
            "SPIKE E1: nonzero=16384/32768 distinct=2 hash=DEADBEEFCAFEBABE\n"
            "SPIKE TRACE: (0 SHR writes)\n"
            "GSDIAG: status=OK rc=0 gate=none gsos_err=$0000 brk=0\n"
        )
        state = self._run(out, "", exit_code=0, require_progress=True, frames=120)
        self.assertEqual(state.exit_reason, "budget-exhausted")
        self._assert_contract(state, detector_substr="no-guest-progress")

    def test_missing_trace_state_does_not_score_success(self):
        state = self._run(None, None, timeout=True, partial_dump=False)
        self.assertEqual(state.exit_reason, "timeout")
        self.assertEqual(state.telemetry.get("screen_capture"), "absent")
        self._assert_contract(state, detector_substr="timeout")
        self.assertIn("No stdout or stderr", state.error)

    def test_success_still_cleans_private_directory(self):
        out = (
            "headless mode enabled\n"
            "SPIKE E1: nonzero=100/32768 distinct=32 hash=AABBCCDDEEFF0011\n"
            "SPIKE TRACE: (100 SHR writes)\n"
            "GSDIAG: status=OK rc=0 gate=none gsos_err=$0000 brk=0 "
            "scb=1 hash=AABBCCDDEEFF0011\n"
        )
        state = self._run(out, "", timeout=False, exit_code=0,
                          require_progress=False)
        self.assertTrue(state.success)
        self.assertNotIn("diagnostics", state.telemetry)
        self.assertFalse(self.run_dir.exists())

    def test_real_gsos_error_transcript_is_a_crash(self):
        out = real_transcript("gsos_error")
        state = self._run(out, "", exit_code=real_exit_code(out))
        self.assertEqual(state.telemetry["gsdiag"]["status"], "GSOS_ERROR")
        self.assertEqual(state.exit_reason, "crashed")
        self._assert_contract(state, detector_substr="gsos-fault")

    def test_real_five_frame_transcript_is_budget_exhausted(self):
        out = real_transcript("five_frame_budget")
        state = self._run(out, "", exit_code=real_exit_code(out), frames=5)
        self.assertEqual(state.exit_reason, "budget-exhausted")
        self._assert_contract(state, detector_substr="no-guest-progress")

    def test_real_ok_transcript_is_a_success(self):
        out = real_transcript("ok_gate_none")
        state = self._run(out, "", exit_code=real_exit_code(out))
        self.assertTrue(state.success, state.error)
        self.assertEqual(state.telemetry["gsdiag"]["gate"], "none")

    def test_real_transcripts_use_only_the_fork_vocabulary(self):
        for path in sorted(REAL.glob("*.txt")):
            if path.name == "PROVENANCE.txt":
                continue
            line = next(ln for ln in path.read_text(encoding="utf-8").splitlines()
                        if ln.startswith("GSDIAG:"))
            status = re.search(r"status=(\S+)", line).group(1)
            gate = re.search(r"gate=(\S+)", line).group(1)
            self.assertIn(status, FORK_STATUSES, path.name)
            self.assertIn(gate, FORK_GATES, path.name)

    def test_vocabulary_matches_the_fork_source(self):
        try:
            exe = GssquaredDriver.detect()
        except EmulatorConfigError:
            exe = None
        src = Path(exe).resolve().parent.parent / "src" / "a2gspu_spike.cpp" if exe else None
        if not src or not src.is_file():
            self.skipTest("fork source not beside the GSSquared executable")
        text = src.read_text(encoding="utf-8", errors="replace")
        chain = re.search(r"const char \*st = (.*?);", text, re.S)
        self.assertIsNotNone(chain, "verdict chain not found in a2gspu_spike.cpp")
        emitted = set(re.findall(r'"([A-Z_]+)"', chain.group(1)))
        self.assertEqual(emitted, FORK_STATUSES,
                         "the fork's GSDIAG status vocabulary changed; update FORK_STATUSES "
                         "and record a transcript for each new status")

    def test_missing_image_is_error_not_success(self):
        missing = self.root / "no-such.po"
        with patch.object(GssquaredDriver, "detect", return_value=str(self.exe)):
            state = GssquaredDriver().run_to_prompt(missing, timeout_seconds=1)
        self.assertFalse(state.success)
        self.assertEqual(state.exit_reason, "error")
        self.assertIn("not found", state.error.lower())

    def test_invalid_image_is_error_not_success(self):
        bad = self.root / "garbage.po"
        bad.write_bytes(b"\0" * 143360)  # size ok, no ProDOS VDH
        with patch.object(GssquaredDriver, "detect", return_value=str(self.exe)):
            state = GssquaredDriver().run_to_prompt(bad, timeout_seconds=1)
        self.assertFalse(state.success)
        self.assertEqual(state.exit_reason, "error")
        self.assertIn("refusing to boot", state.error.lower())

    def test_malformed_ctrl_command_rejected(self):
        # No emulator required: newline commands must hard-fail before I/O.
        session = CtrlSession.__new__(CtrlSession)
        session._dir = self.run_dir
        session._proc = None
        session._seq = 0
        session.replies = []
        session.timeout = 1
        session.idle_timeout = 1
        session.diagnostics_dir = None
        with self.assertRaises(CtrlError) as ctx:
            CtrlSession.send(session, "cpu\nquit")
        self.assertIn("single line", str(ctx.exception).lower())
        self.assertIsNone(getattr(ctx.exception, "diagnostics_dir", None))


if __name__ == "__main__":
    unittest.main()

