#!/usr/bin/env python3
"""Execute corpus discovery in isolated checkouts without machine-local inputs."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
parser = argparse.ArgumentParser()
parser.add_argument("--asmiigs", required=True)
ASSEMBLER = Path(parser.parse_args().asmiigs).resolve()


class CorpusDiscovery(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix="corpus-discovery-")
        self.addCleanup(self.temporary.cleanup)
        self.repo = Path(self.temporary.name)
        for name in ("apps/asmiigs/tests/gsos_corpus.py", "scripts/corpus_location.py"):
            target = self.repo / name
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(ROOT / name, target)
        self.corpus = self.repo / "external/GSOS_6.0.1_source"
        self.make_corpus(self.corpus)
        self.orca = self.repo / "external/ORCA/Libraries"
        self.make_interface(self.orca / "AInclude")
        self.make_interface(self.repo / "stdlib/orca-compat")

    def make_interface(self, directory):
        directory.mkdir(parents=True, exist_ok=True)
        (directory / "probe.inc").write_text("probeValue EQU 3\n", encoding="ascii")

    def make_corpus(self, directory):
        for component, name in (("GSToolbox", "probe.asm"), ("GS.OS", "Probe")):
            target = directory / component / name
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_text(" INCLUDE probe.inc\nprobe START\n DC I1'probeValue'\n END\n",
                              encoding="ascii")

    def run_gate(self, **overrides):
        env = os.environ.copy()
        for name in ("GSOS_SRC", "ORCA_AINCLUDE", "ROSETTA_ORCA_MODE", "GSOS_CORPUS_SCOPE"):
            env.pop(name, None)
        env.update(ASMIIGS=str(ASSEMBLER), **overrides)
        report = self.repo / "report.json"
        result = subprocess.run(
            [sys.executable, str(self.repo / "apps/asmiigs/tests/gsos_corpus.py"),
             "--json-out", str(report)], env=env, capture_output=True, text=True, timeout=30)
        return result, json.loads(report.read_text()) if report.exists() else None

    def assert_executed(self, result, report):
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual(report["counts"]["selected"], 1)
        self.assertEqual(report["counts"]["passed"], 1)
        self.assertTrue(report["files"][0]["output_sha256"])

    def test_no_environment_uses_both_default_locations(self):
        result, report = self.run_gate()
        self.assert_executed(result, report)
        self.assertEqual(Path(report["gsos_root"]), self.corpus)
        self.assertEqual(Path(report["orca_ainclude_root"]), self.orca)
        self.assertNotIn("stdlib/orca-compat/", result.stdout)

    def test_compatibility_mode_uses_default_corpus_in_both_scopes(self):
        for scope in ("toolbox", "gsos"):
            with self.subTest(scope=scope):
                result, report = self.run_gate(ROSETTA_ORCA_MODE="compat", GSOS_CORPUS_SCOPE=scope)
                self.assert_executed(result, report)
                self.assertIn("forced by ROSETTA_ORCA_MODE=compat", result.stdout)
                self.assertEqual(report["scope"], scope)

    def test_explicit_paths_override_existing_defaults(self):
        source = self.repo / "custom-source"
        interface = self.repo / "custom-orca"
        self.make_corpus(source)
        self.make_interface(interface / "AInclude")
        result, report = self.run_gate(GSOS_SRC=str(source), ORCA_AINCLUDE=str(interface))
        self.assert_executed(result, report)
        self.assertEqual(Path(report["gsos_root"]), source)
        self.assertEqual(Path(report["orca_ainclude_root"]), interface)

    def test_invalid_explicit_corpus_does_not_hide_behind_default(self):
        result, report = self.run_gate(GSOS_SRC=str(self.repo / "missing-source"))
        self.assertEqual(result.returncode, 77, result.stdout + result.stderr)
        self.assertIsNone(report)

    def test_missing_default_corpus_still_skips(self):
        self.corpus.rename(self.repo / "unavailable-source")
        result, report = self.run_gate()
        self.assertEqual(result.returncode, 77, result.stdout + result.stderr)
        self.assertIsNone(report)

    def test_invalid_explicit_orca_uses_compatibility_layer(self):
        result, report = self.run_gate(ORCA_AINCLUDE=str(self.repo / "missing-orca"))
        self.assert_executed(result, report)
        self.assertIn("ORCA not installed", result.stdout)

    def test_original_utility_policy_does_not_change_caller_macros(self):
        utilities = self.orca / "AppleUtil"
        utilities.mkdir()
        (utilities / "M16.Util").write_text(
            " MACRO\n&label EmitString &text\n DC I1'L:&text',C'&text'\n MEND\n",
            encoding="ascii")
        (self.corpus / "GSToolbox/probe.asm").write_text(
            " INCLUDE 'm16.util'\n MACRO\n&label RawCount &text\n"
            " DC I1'L:&text'\n MEND\nprobe START\n EmitString ''\n"
            " RawCount ''\n END\n", encoding="ascii")
        # Direct literal data supplies an independent expansion/wiring oracle.
        expected_source = self.repo / "literal.s"
        expected_source.write_text("probe START\n DC.B $00,$02\n END\n", encoding="ascii")
        expected_object = self.repo / "literal.omf"
        direct = subprocess.run([str(ASSEMBLER), str(expected_source), "-o", str(expected_object)],
                                capture_output=True, text=True, timeout=30)
        self.assertEqual(direct.returncode, 0, direct.stdout + direct.stderr)
        result, report = self.run_gate()
        self.assert_executed(result, report)
        self.assertEqual(report["files"][0]["output_sha256"],
                         hashlib.sha256(expected_object.read_bytes()).hexdigest())


if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]])
