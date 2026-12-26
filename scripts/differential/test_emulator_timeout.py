"""SPIKE timeout evidence must survive the driver's cleanup, without an emulator."""
from pathlib import Path
import json
import subprocess
import tempfile
import unittest
from unittest.mock import patch

from emulator import GssquaredDriver


class TimeoutDiagnosticsTests(unittest.TestCase):
    def setUp(self):
        self.workspace = tempfile.TemporaryDirectory(prefix="spike-timeout-test-")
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

    def run_driver(self, stdout, stderr, *, timeout=True, partial_dump=True,
                   raised_timeout=None):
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
            return subprocess.CompletedProcess(cmd, 0, stdout, stderr)

        with patch.object(GssquaredDriver, "detect", return_value=str(self.exe)), \
                patch("tempfile.mkdtemp", return_value=str(self.run_dir)), \
                patch("subprocess.run", side_effect=child):
            return GssquaredDriver().run_to_prompt(
                self.image, timeout_seconds=1, require_progress=False,
                capture_memory=[(0xE10010, 4)])

    def test_timeout_retains_bytes_identity_and_partial_state(self):
        stdout = (b"headless mode enabled\n"
                  b"IIGS TOOLBOX: ret ReadGS ($2012) carry=1 err=$0043\n"
                  + b"verbose trace " * 2000 + b"\npartial trace \xff\n")
        stderr = b"BRK at 00:8000\ninvalid diagnostic byte \xfe\n"
        state = self.run_driver(stdout, stderr, raised_timeout=0.25)
        self.assertEqual(state.exit_reason, "timeout")
        self.assertFalse(state.success)
        self.assertEqual(state.screen_text, "FAULT")
        self.assertEqual(state.memory_regions["E10010:4"], bytes(range(16, 20)))
        self.assertEqual(state.telemetry["executable"], str(self.exe.resolve()))
        self.assertTrue(state.telemetry["oracle"]["sha256"])
        self.assertTrue(state.telemetry["preconditions"]["image_sha256"])
        self.assertEqual(state.telemetry["tbtrace"]["failures"], 1)
        self.assertIsNone(state.telemetry["exit_code"])
        self.assertNotIn("gsdiag", state.telemetry)
        diagnostics = state.telemetry["diagnostics"]
        self.assertEqual(Path(diagnostics["directory"]), self.run_dir)
        self.assertEqual(Path(diagnostics["stdout"]).read_bytes(), stdout)
        self.assertEqual(Path(diagnostics["stderr"]).read_bytes(), stderr)
        self.assertTrue((self.run_dir / "spike_e1.bin").is_file())
        self.assertIn(str(self.run_dir), state.error)
        self.assertIn("BRK at 00:8000", state.error)
        self.assertIn("\ufffd", state.error)
        self.assertLess(len(state.error), 4600)
        manifest = json.loads(Path(diagnostics["manifest"]).read_text(encoding="utf-8"))
        self.assertEqual(manifest["exit_reason"], "timeout")
        self.assertEqual(manifest["telemetry"]["timeout_seconds"], 0.25)
        self.assertEqual(manifest["telemetry"]["planned_timeout_seconds"], 16)
        self.assertIn("within 0.25s", state.error)

    def test_empty_timeout_reports_absence_and_keeps_bounded_diagnostics(self):
        state = self.run_driver(None, None, partial_dump=False)
        self.assertEqual(state.exit_reason, "timeout")
        self.assertEqual(state.screen_text, "")
        self.assertEqual(state.memory_regions, {})
        self.assertEqual(state.telemetry["screen_capture"], "absent")
        self.assertNotIn("gsdiag", state.telemetry)
        self.assertTrue(self.run_dir.is_dir())
        self.assertEqual(Path(state.telemetry["diagnostics"]["stdout"]).read_bytes(), b"")
        self.assertEqual(Path(state.telemetry["diagnostics"]["stderr"]).read_bytes(), b"")
        self.assertIn("No stdout or stderr", state.error)

    def test_success_still_cleans_up_its_private_directory(self):
        state = self.run_driver(
            "headless mode enabled\n"
            "GSDIAG: status=OK rc=0 gate=spike gsos_err=$0000 brk=0\n", "", timeout=False)
        self.assertTrue(state.success)
        self.assertEqual(state.screen_text, "FAULT")
        self.assertNotIn("diagnostics", state.telemetry)
        self.assertFalse(self.run_dir.exists())


if __name__ == "__main__":
    unittest.main()
