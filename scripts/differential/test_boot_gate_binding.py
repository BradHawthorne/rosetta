#!/usr/bin/env python3
"""run_to_prompt binds a golden verdict to artifacts and identity.  Ledger LOOPA-09.

Unit-level companion to test_boot_gate_controls.py (which launches a real
fake process).  The child is mocked; what it leaves behind is built the way the
real emulator builds it -- spike_e1.bin plus an a2artifact-v1 meta with house
FNV-1a-64 hashes, and a PINS line whose exe= is the hash of the executable --
so each binding layer can be broken on its own:

  * everything consistent              -> prompt-reached
  * PINS exe= not the launched file    -> inconclusive / unbound-transcript
  * no spike_e1.bin in OUT_DIR         -> inconclusive / missing-artifact
  * meta hash tampered                 -> inconclusive / missing-artifact
  * artifact hash != golden            -> golden-mismatch
  * identity not the stored one        -> identity-mismatch (re-bless needed)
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
from emulator import GssquaredDriver, house_fnv64, house_fnv64_file  # noqa: E402


class BootGateBindingTests(unittest.TestCase):
    def setUp(self):
        self.ws = tempfile.TemporaryDirectory(prefix="bootgate-binding-")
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
        self.e1 = bytearray(0x10000)
        for i in range(0x2000, 0xA000):
            self.e1[i] = (i * 7) & 0xFF
        self.golden = f"{house_fnv64(bytes(self.e1[0x2000:0xA000])):016X}"
        self.pins_exe = f"{house_fnv64_file(self.exe):016X}"
        self.identity = {"pins_exe": self.pins_exe, "rom": "131072/4E6B6EE5B32F63CF",
                         "build": "0.11.1881+813914fe"}

    def _run(self, *, pins_exe=None, write_e1=True, tamper_meta=False,
             identities=None, golden=None):
        pins_exe = pins_exe or self.pins_exe
        content = f"{house_fnv64(bytes(self.e1[0x2000:0xA000])):016X}"

        def child(cmd, *, cwd, env, **options):
            out_dir = Path(env["A2GSPU_OUT_DIR"])
            if write_e1:
                (out_dir / "spike_e1.bin").write_bytes(bytes(self.e1))
                meta = {"schema": "a2artifact-v1", "format": "megaii-e1-64k-v1",
                        "bytes": 65536, "content_hash": content,
                        "content_hash_covers": "house-FNV-1a-64 over file bytes "
                                               "$2000-$9FFF (the SHR window; the SPIKE E1 hash)",
                        "file_hash": "0000000000000000" if tamper_meta
                        else f"{house_fnv64(bytes(self.e1)):016X}"}
                (out_dir / "spike_e1.bin.meta.json").write_text(json.dumps(meta))
            stdout = (
                "A2GSPU SPIKE: headless mode enabled, 600 frames\n"
                "A2GSPU PINS: seed=1 faketime=1000000000 ramdisk=0 bram=cwd-absent/0 "
                "pace=fast platform=5 frames=600 rom=131072/4E6B6EE5B32F63CF "
                f"build=0.11.1881+813914fe(configure-time) exe={pins_exe}\n"
                "IIGS TOOLBOX: ret NewHandle ($0902) carry=0 err=$0000\n"
                "SPIKE TRACE: wrote spike_trace.bin (39710 SHR writes)\n"
                f"SPIKE E1: SHR-window $2000-$9FFF nonzero=20000/32768 distinct=32 hash={content}\n"
                f"GSDIAG: status=OK rc=0 gate=none gsos_err=$0000 brk=0 scb=640 hash={content} "
                "warnings=0 cycles=1\n")
            return subprocess.CompletedProcess(cmd, 0, stdout, "")

        kwargs = dict(timeout_seconds=1, deterministic=True,
                      expected_shr_hash=golden or self.golden)
        if identities is not None:
            kwargs["expected_identities"] = identities
        with patch.object(GssquaredDriver, "detect", return_value=str(self.exe)), \
                patch("tempfile.mkdtemp", return_value=str(self.run_dir)), \
                patch("subprocess.run", side_effect=child):
            return GssquaredDriver().run_to_prompt(self.image, **kwargs)

    def test_consistent_run_passes(self):
        state = self._run(identities=[self.identity])
        self.assertEqual(state.exit_reason, "prompt-reached", state.error)
        self.assertEqual(state.telemetry["spike_e1"]["recomputed_content_hash"], self.golden)
        self.assertEqual(state.telemetry["pins"]["exe"], self.pins_exe)

    def test_transcript_naming_another_executable_fails(self):
        state = self._run(pins_exe="11D522E1D6484289")
        self.assertEqual(state.exit_reason, "inconclusive")
        self.assertEqual(state.telemetry["failure_contract"]["detector"], "unbound-transcript")

    def test_missing_artifact_fails(self):
        state = self._run(write_e1=False)
        self.assertEqual(state.exit_reason, "inconclusive")
        self.assertEqual(state.telemetry["failure_contract"]["detector"], "missing-artifact")

    def test_tampered_meta_fails(self):
        state = self._run(tamper_meta=True)
        self.assertEqual(state.exit_reason, "inconclusive")
        self.assertIn("does not hash to its meta", state.error)

    def test_artifact_not_matching_golden_fails(self):
        state = self._run(golden="2E304BF0147B220A")
        self.assertEqual(state.exit_reason, "golden-mismatch")

    def test_unknown_identity_is_rebless_not_pass(self):
        other = dict(self.identity, pins_exe="0123456789ABCDEF")
        state = self._run(identities=[other])
        self.assertEqual(state.exit_reason, "identity-mismatch")
        self.assertFalse(state.success)
        self.assertIn("re-bless needed", state.error)


if __name__ == "__main__":
    unittest.main()
