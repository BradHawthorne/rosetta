#!/usr/bin/env python3
"""reexec.py refuses before launch when the recorded identity changed.  Ledger LOOPX-02 item 5.

A changed executable or image is "re-bless needed" (exit 2), never a pass and
never a failure; and nothing is launched.  No emulator is needed: the
executable is a stand-in file and launching it would fail the test.
"""
from __future__ import annotations

import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "differential"))
import reexec  # noqa: E402
from emulator import GssquaredDriver  # noqa: E402


class IdentityTests(unittest.TestCase):
    def setUp(self):
        ws = tempfile.TemporaryDirectory(prefix="reexec-id-")
        self.addCleanup(ws.cleanup)
        root = Path(ws.name)
        self.exe = root / "GSSquared.exe"
        self.exe.write_bytes(b"stand-in")
        self.image = root / "boot.po"
        self.image.write_bytes(b"\0" * 1024)
        self.m = {"schema": reexec.SCHEMA,
                  "tool": {"path": str(self.exe), "sha256": reexec.sha256(self.exe)},
                  "inputs": {"image": str(self.image),
                             "image_sha256": reexec.sha256(self.image)},
                  "conditions": {"frames": 600, "seed": 1, "faketime": 1},
                  "pins": {}, "run": "994DCC2DF8B6A75A"}

    def go(self, m):
        def no_launch(*a, **k):
            raise AssertionError("re-execution launched despite an identity change")
        with patch.object(GssquaredDriver, "detect", return_value=str(self.exe)), \
                patch.object(GssquaredDriver, "run_to_prompt", side_effect=no_launch):
            return reexec.reexec(m)

    def test_changed_exe_is_rebless(self):
        m = json.loads(json.dumps(self.m))
        m["tool"]["sha256"] = "0" * 64
        rc, msg, _ = self.go(m)
        self.assertEqual(rc, reexec.REBLESS)
        self.assertIn("re-bless needed", msg)
        self.assertIn("executable", msg)

    def test_changed_image_is_rebless(self):
        self.image.write_bytes(b"\1" * 1024)
        rc, msg, _ = self.go(self.m)
        self.assertEqual(rc, reexec.REBLESS)
        self.assertIn("image", msg)

    def test_wrong_schema_is_refused(self):
        m = dict(self.m, schema="something-else")
        rc, _, _ = self.go(m)
        self.assertEqual(rc, reexec.REBLESS)

    def test_unchanged_identity_launches(self):
        # The control: an intact identity reaches the launch.
        with self.assertRaises(AssertionError):
            self.go(self.m)


if __name__ == "__main__":
    unittest.main()
