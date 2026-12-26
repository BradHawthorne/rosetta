"""The documentation gate must handle optional suites without hiding lost tests."""
import contextlib
import importlib.util
import io
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch


SPEC = importlib.util.spec_from_file_location(
    "agent_docs_gate", Path(__file__).resolve().parents[1] / "check_agent_docs_pair.py")
GATE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(GATE)


class AgentDocsTests(unittest.TestCase):
    def check_suite(self, names, expected, returncode=0):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            # Outside Windows the gate also discounts the two Windows-only
            # platform tests, which the stated total includes; state them here
            # so the fixture keeps its three portable registrations.
            stated = 3 if sys.platform == "win32" else 3 + len(GATE.WINDOWS_ONLY_TESTS)
            docs = ("**3.0.2** **13 command-line tools** **4 shared libraries**\n"
                    f"**{stated} CTest registrations**\n{stated} registered | 3 distinct commands\n"
                    "AUDIT_2026-08-28_LEDGER.md\n")
            for name in ("AGENTS.md", "CLAUDE.md"):
                (root / name).write_text(docs, encoding="utf-8")
            header = root / "platform/include/rosetta_version.h"
            header.parent.mkdir(parents=True)
            header.write_text('#define ROSETTA_VERSION_STRING "3.0.2"\n')
            listing = json.dumps({"tests": [{"name": name} for name in names]})
            completed = subprocess.CompletedProcess([], returncode, listing, "")
            output = io.StringIO()
            with patch.object(sys, "argv", ["gate", "--root", td, "--ctest-dir", td]), \
                    patch.object(GATE.subprocess, "run", return_value=completed), \
                    contextlib.redirect_stdout(output):
                actual = GATE.main()
            self.assertEqual(actual, expected, output.getvalue())

    def test_full_configuration(self):
        self.check_suite(["core", "romiigs_core", "romiigs_gui"], 0)

    def test_without_optional_python_dependencies(self):
        self.check_suite(["core"], 0)

    def test_missing_required_registration(self):
        self.check_suite(["romiigs_core", "romiigs_gui"], 1)

    def test_failed_ctest_is_not_a_skip(self):
        self.check_suite(["core", "romiigs_core", "romiigs_gui"], 1, returncode=1)


if __name__ == "__main__":
    unittest.main()
