"""LOOPA-12 / A40: the GSSquared SPIKE driver can carry a value obligation.

run_to_prompt(asserts=[...]) sets A2GSPU_ASSERT and refuses to score success
unless the fork reports `IIGS ASSERT: N checks -> ALL PASS` with N equal to
the number of clauses declared. A wrong value, a truncated evaluation and a
missing verdict are each a failed run, and none of them is a crash.

The transcripts are verbatim fork output (fixtures/gsdiag_real/PROVENANCE.txt).
"""
from __future__ import annotations

import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from emulator import GssquaredDriver
from test_loop02_failure_contract import real_exit_code, real_transcript

# The eight clauses the recorded loop01 transcripts evaluated.
CLAUSES = [
    "peek:E11E00==$EA", "peek:E11E01==$03", "peek:E11E02==$7A", "peek:E11E03==$0E",
    "peek:E11E10==$4C", "peek:E11E11==$30", "peek:E11E12==$31", "peek:E11E13==$00",
]


class DriverAssertTests(unittest.TestCase):
    def setUp(self):
        self.workspace = tempfile.TemporaryDirectory(prefix="a40-assert-")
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
        self.seen_env: dict = {}

    def _run(self, transcript, **kwargs):
        def child(cmd, *, cwd, env, **options):
            self.seen_env = dict(env)
            return subprocess.CompletedProcess(
                cmd, real_exit_code(transcript), transcript, "")

        with patch.object(GssquaredDriver, "detect", return_value=str(self.exe)), \
                patch("tempfile.mkdtemp", return_value=str(self.run_dir)), \
                patch("subprocess.run", side_effect=child):
            return GssquaredDriver().run_to_prompt(self.image, timeout_seconds=1, **kwargs)

    def test_clauses_reach_the_fork_as_one_spec(self):
        state = self._run(real_transcript("assert_all_pass"), asserts=CLAUSES)
        self.assertEqual(self.seen_env["A2GSPU_ASSERT"], ";".join(CLAUSES))
        self.assertTrue(state.success, state.error)

    def test_all_clauses_evaluated_and_passing_is_success(self):
        state = self._run(real_transcript("assert_all_pass"), asserts=CLAUSES)
        self.assertTrue(state.success, state.error)
        self.assertEqual(state.telemetry["assert"], {
            "declared": 8, "evaluated": 8, "verdict": "ALL PASS", "failed": []})

    def test_wrong_value_is_assert_failed_not_a_crash(self):
        state = self._run(real_transcript("assert_failed"), asserts=CLAUSES)
        self.assertFalse(state.success)
        self.assertEqual(state.exit_reason, "assert-failed")
        self.assertIn("peek:E11E00", state.error)
        self.assertIn("actual=$F0", state.error)
        self.assertEqual(len(state.telemetry["assert"]["failed"]), 2)
        self.assertEqual(state.telemetry["failure_contract"]["detector"], "assert-failed")

    def test_right_and_wrong_program_no_longer_look_alike(self):
        # A40's measurement: both runs share one SHR hash and one gate-less exit.
        good = self._run(real_transcript("assert_all_pass"), asserts=CLAUSES)
        bad = self._run(real_transcript("assert_failed"), asserts=CLAUSES)
        self.assertEqual(good.telemetry["shr_hash"], bad.telemetry["shr_hash"])
        self.assertNotEqual(good.exit_reason, bad.exit_reason)

    def test_fewer_evaluated_than_declared_is_inconclusive(self):
        # LOOPA-07's symptom seen from the driver: 8 evaluated of 10 declared.
        state = self._run(real_transcript("assert_all_pass"),
                          asserts=CLAUSES + ["peek:E11E20==$00", "peek:E11E21==$00"])
        self.assertFalse(state.success)
        self.assertEqual(state.exit_reason, "inconclusive")
        self.assertEqual(state.telemetry["failure_contract"]["detector"], "assert-unevaluated")
        self.assertIn("8", state.error)
        self.assertIn("10", state.error)

    def test_no_assert_summary_is_inconclusive(self):
        state = self._run(real_transcript("ok_gate_none"), asserts=CLAUSES)
        self.assertFalse(state.success)
        self.assertEqual(state.exit_reason, "inconclusive")
        self.assertEqual(state.telemetry["failure_contract"]["detector"], "assert-not-evaluated")

    def test_a_crash_is_not_masked_by_asserts(self):
        state = self._run(real_transcript("crash_brk"), asserts=CLAUSES)
        self.assertEqual(state.exit_reason, "crashed")

    def test_without_asserts_nothing_is_added(self):
        state = self._run(real_transcript("ok_gate_none"))
        self.assertTrue(state.success, state.error)
        self.assertNotIn("A2GSPU_ASSERT", self.seen_env)
        self.assertNotIn("assert", state.telemetry)

    def test_malformed_obligations_are_refused_before_launch(self):
        for bad in ([], [""], ["peek:E11E00==$EA;peek:E11E01==$03"], ["a\nb"], [7]):
            with self.subTest(bad=bad):
                with patch.object(GssquaredDriver, "detect", return_value=str(self.exe)), \
                        patch("subprocess.run") as launched:
                    with self.assertRaises(ValueError):
                        GssquaredDriver().run_to_prompt(self.image, timeout_seconds=1, asserts=bad)
                    launched.assert_not_called()


if __name__ == "__main__":
    unittest.main()
