#!/usr/bin/env python3
"""SPIKE runs: explicit pins, per-call STRICT, the full GSDIAG line.  Ledger LOOPX-02 items 3-4.

Defects this guards:

  * run_to_prompt stripped every inherited A2GSPU_* knob and set no pin, so a
    run's battery RAM came from whatever its cwd held (cold only because the
    cwd is a fresh mkdtemp), its disk image could be written back, and STRICT
    -- the fork's "any WARNING is a failure" switch -- was never on.  A caller
    could not pin SYMBOLS either: there was no extra_env.
  * The GSDIAG regex stopped at hash=, so warnings=, cycles=, insns=, stores=
    and run= were discarded.
  * A STRICT exit (rc 3, and GSDIAG still says status=OK on that path) was
    reported as "GSSquared exited 3", i.e. crashed.

A controlled subprocess stands in for the emulator; no GSSquared is needed.
"""
from __future__ import annotations

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parent))
from emulator import GssquaredDriver, parse_gsdiag  # noqa: E402

# Verbatim shape of iigs_diag.hpp:334 at fork cac3acdb (progress taps armed).
GSDIAG_LINE = ("GSDIAG: status=OK rc=0 gate=spike gsos_err=$0000 brk=0 scb=0 "
               "hash=2E304BF0147B220A warnings=0 cycles=611520000 insns=203840000 "
               "stores=1234567 run=994DCC2DF8B6A75A")


def transcript(gsdiag=GSDIAG_LINE):
    return ("A2GSPU SPIKE: headless mode enabled, 600 frames\n"
            "SPIKE E1: nonzero=100/32768 distinct=32 hash=2E304BF0147B220A\n"
            "SPIKE TRACE: wrote spike_trace.bin (39710 SHR writes)\n"
            "IIGS TOOLBOX: ret TLStartUp ($0201) carry=0 err=$0000\n"
            + gsdiag + "\n")


class ParseGsdiagTests(unittest.TestCase):
    def test_every_field(self):
        g = parse_gsdiag(transcript())
        self.assertEqual(g["status"], "OK")
        self.assertEqual(g["warnings"], 0)
        self.assertEqual(g["cycles"], 611520000)
        self.assertEqual(g["insns"], 203840000)
        self.assertEqual(g["stores"], 1234567)
        self.assertEqual(g["run"], "994DCC2DF8B6A75A")
        self.assertEqual(g["hash"], "2E304BF0147B220A")
        self.assertEqual(g["gsos_err"], 0)
        self.assertEqual(g["line"], GSDIAG_LINE)

    def test_absent(self):
        self.assertIsNone(parse_gsdiag("no verdict here"))


class SpikePinTests(unittest.TestCase):
    def setUp(self):
        ws = tempfile.TemporaryDirectory(prefix="spike-pins-")
        self.addCleanup(ws.cleanup)
        self.root = Path(ws.name)
        self.exe = self.root / "oracle.exe"
        self.exe.write_bytes(b"controlled subprocess fixture")
        self.image = self.root / "volume.po"
        disk = bytearray(143360)
        disk[0x404] = 0xF0
        self.image.write_bytes(disk)
        self.run_dir = self.root / "run"
        self.run_dir.mkdir()
        self.env = None

    def run_spike(self, stdout=None, exit_code=0, inherited=None, **kwargs):
        def child(cmd, *, cwd, env, **options):
            self.env = env
            return subprocess.CompletedProcess(cmd, exit_code, stdout or transcript(), "")

        environ = dict(inherited or {})
        with patch.object(GssquaredDriver, "detect", return_value=str(self.exe)), \
                patch("tempfile.mkdtemp", return_value=str(self.run_dir)), \
                patch("subprocess.run", side_effect=child), \
                patch.dict("os.environ", environ):
            return GssquaredDriver().run_to_prompt(self.image, timeout_seconds=1, **kwargs)

    def test_pins_are_explicit(self):
        state = self.run_spike(inherited={"A2GSPU_BRAM": "C:/someone/else.bram",
                                          "A2GSPU_STRICT": ""})
        for key, value in (("A2GSPU_BRAM", "default"), ("A2GSPU_RAMDISK", "1"),
                           ("A2GSPU_NO_WRITEBACK", "1"), ("A2GSPU_PACE", "fast"),
                           ("A2GSPU_STRICT", "1")):
            self.assertEqual(self.env.get(key), value, key)
        self.assertEqual(state.telemetry["preconditions"]["bram"], "default")
        self.assertEqual(state.telemetry["env"]["A2GSPU_STRICT"], "1")

    def test_full_gsdiag_in_telemetry(self):
        state = self.run_spike()
        self.assertEqual(state.exit_reason, "prompt-reached", state.error)
        self.assertEqual(state.telemetry["gsdiag"]["run"], "994DCC2DF8B6A75A")
        self.assertEqual(state.telemetry["gsdiag"]["warnings"], 0)

    def test_strict_exit_is_typed_not_crashed(self):
        out = transcript(GSDIAG_LINE.replace("warnings=0", "warnings=1"))
        state = self.run_spike(stdout="WARNING: A2GSPU_SYMBOLS yielded 0 symbols\n" + out,
                               exit_code=3, extra_env={"A2GSPU_SYMBOLS": ""})
        self.assertEqual(state.exit_reason, "strict-warning", state.error)
        self.assertEqual(state.telemetry["gsdiag"]["warnings"], 1)
        self.assertIn("warnings=1", state.error)

    def test_allowed_warnings_unsets_strict_and_counts(self):
        out = transcript(GSDIAG_LINE.replace("warnings=0", "warnings=2"))
        state = self.run_spike(stdout=out, allowed_warnings=2)
        self.assertNotIn("A2GSPU_STRICT", self.env)
        self.assertEqual(state.exit_reason, "prompt-reached", state.error)
        state = self.run_spike(stdout=out, allowed_warnings=1)
        self.assertEqual(state.exit_reason, "strict-warning", state.error)

    def test_strict_false_unsets_strict(self):
        self.run_spike(strict=False)
        self.assertNotIn("A2GSPU_STRICT", self.env)

    def test_extra_env_allow_list(self):
        self.run_spike(extra_env={"A2GSPU_SYMBOLS": "x.dbg", "A2GSPU_SYM_BASE": "020000"})
        self.assertEqual(self.env["A2GSPU_SYMBOLS"], "x.dbg")
        self.assertEqual(self.env["A2GSPU_SYM_BASE"], "020000")
        with self.assertRaises(ValueError):
            self.run_spike(extra_env={"A2GSPU_BRAM": "warm.bin"})   # a pin, not a knob

    def test_expect_run_mismatch_is_typed(self):
        # LOOPX-02 item 6: the fork prints MISMATCH and exits 1 (a2gspu_runhash.hpp).
        # Verbatim shape from 0.11.1881+813914fe: the gate failure also turns
        # GSDIAG into status=GATE_FAIL gate=FAIL, which is not a guest fault.
        line = ("A2GSPU EXPECT_RUN: MISMATCH (cur=545FB7457F2197D3 want=994DCC2DF8B6A75A "
                "insns=5542063 stores=2324202)")
        gate = GSDIAG_LINE.replace("status=OK rc=0 gate=spike", "status=GATE_FAIL rc=1 gate=FAIL")
        state = self.run_spike(stdout=transcript(gate) + line + "\n", exit_code=1,
                               extra_env={"A2GSPU_EXPECT_RUN": "994DCC2DF8B6A75A"})
        self.assertEqual(state.exit_reason, "expect-run-mismatch", state.error)
        self.assertEqual(state.telemetry["expect_run"]["verdict"], "MISMATCH")
        self.assertEqual(state.telemetry["expect_run"]["want"], "994DCC2DF8B6A75A")

    def test_expect_run_match_recorded(self):
        line = ("A2GSPU EXPECT_RUN: MATCH (cur=994DCC2DF8B6A75A want=994DCC2DF8B6A75A "
                "insns=5533273 stores=2319681)")
        state = self.run_spike(stdout=transcript() + line + "\n",
                               extra_env={"A2GSPU_EXPECT_RUN": "994DCC2DF8B6A75A"})
        self.assertEqual(state.exit_reason, "prompt-reached", state.error)
        self.assertEqual(state.telemetry["expect_run"]["verdict"], "MATCH")

    def test_host_fst_dir_recorded_unpinned(self):
        out = transcript() + "Host FST: host directory = C:\\Users\\someone\\Documents\\\n"
        state = self.run_spike(stdout=out)
        self.assertEqual(state.telemetry["host_fst"],
                         {"dir": "C:\\Users\\someone\\Documents\\", "pinned": False})

    def test_empty_symbols_value_reaches_the_child(self):
        # An empty SYMBOLS is the negative control the fork warns on; it must
        # be passed through, not silently dropped.
        self.run_spike(stdout=transcript(), extra_env={"A2GSPU_SYMBOLS": ""})
        self.assertIn("A2GSPU_SYMBOLS", self.env)
        self.assertEqual(self.env["A2GSPU_SYMBOLS"], "")


if __name__ == "__main__":
    unittest.main()
