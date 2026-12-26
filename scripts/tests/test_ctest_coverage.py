"""Exercise the CI log gate, including nested CTest output and incomplete runs."""
import pathlib
import json
import os
import subprocess
import sys
import tempfile
import unittest


GATE = pathlib.Path(__file__).resolve().parents[1] / "check_ctest_coverage.py"
sys.path.insert(0, str(GATE.parent))
from differential.emulator import house_fnv64, house_fnv64_file  # noqa: E402

# Ledger LOOPA-09: a golden verdict is bound to a spike_e1.bin artifact in the
# run's private A2GSPU_OUT_DIR and to a PINS line naming the launched file, so
# the fixture emulator below leaves both, built as the real emulator builds
# them (cf. scripts/differential/test_boot_gate_binding.py).  The scenario's
# golden and identity are pointed at this fixture; the production values
# describe a real ROM 3 boot no unit test can reproduce.
FIXTURE_E1 = bytes((i * 7) & 0xFF if 0x2000 <= i < 0xA000 else 0
                   for i in range(0x10000))
FIXTURE_SHR = f"{house_fnv64(FIXTURE_E1[0x2000:0xA000]):016X}"
# EXT-05: hash the fixture "emulator" (this Python) once here and hand the
# value to each child, which records it with remember_house_fnv64_file()
# instead of re-hashing a multi-megabyte executable in pure Python.  The
# child's identity check still compares the PINS claim with this real hash.
FIXTURE_EXE_HASH = f"{house_fnv64_file(sys.executable):016X}"
FIXTURE_PINS = ("A2GSPU PINS: seed=1 faketime=1000000000 pace=fast frames=600 "
                "rom=131072/4E6B6EE5B32F63CF build=0.11.1881+813914fe "
                f"exe={FIXTURE_EXE_HASH}")


class CoverageGateTests(unittest.TestCase):
    def run_differential(self, *arguments, required='0', empty=False,
                         bad_image=False, bad_emulator=False):
        # Exercise the real CLI in a fresh process. Only the default image
        # search is redirected: no emulator or vendor image is needed here.
        code = '''import sys
from pathlib import Path
from unittest.mock import patch
sys.path.insert(0, sys.argv[1])
from differential import run_all as cli, scenarios_smoke as smoke
missing = Path(sys.argv[2])
if sys.argv[3] == "empty":
    cli.register_smoke_scenarios = lambda: None
sys.argv = ["run_all.py", *sys.argv[4:]]
with patch.object(smoke, "_default_boot_images", return_value=iter([missing])):
    raise SystemExit(cli.main())
'''
        with tempfile.TemporaryDirectory() as directory:
            missing = str(pathlib.Path(directory) / 'absent.po')
            env = dict(os.environ, ROSETTA_REQUIRE_GSSQUARED=required)
            env.pop('ROSETTA_BOOT_IMAGE', None)
            env.pop('ROSETTA_EMULATOR_GSSQUARED', None)
            if bad_image:
                env['ROSETTA_BOOT_IMAGE'] = missing
            if bad_emulator:
                executable = pathlib.Path(directory) / 'absent-exe'
                if bad_emulator == 'unusable':
                    executable = pathlib.Path(directory) / 'not-an-executable.exe'
                    executable.write_text('not an executable', encoding='utf-8')
                env['ROSETTA_EMULATOR_GSSQUARED'] = str(executable)
            return subprocess.run(
                [sys.executable, '-c', code, str(GATE.parent), missing,
                 'empty' if empty else 'normal', *arguments],
                env=env, capture_output=True, text=True, timeout=15)

    def run_boot_telemetry(self, telemetry, golden=FIXTURE_SHR):
        # Run the actual CLI and driver parser in a child process. Only the
        # emulator subprocess is replaced, so missing evidence must propagate
        # through the driver, golden comparison, proof accounting and exit.
        code = '''import json, subprocess, sys, tempfile
from pathlib import Path
from unittest.mock import patch
sys.path.insert(0, sys.argv[1])
from differential import run_all as cli, scenarios_smoke as smoke
from differential.emulator import house_fnv64, remember_house_fnv64_file
telemetry, golden = sys.argv[2], sys.argv[4]
remember_house_fnv64_file(Path(sys.executable), int(sys.argv[5], 16))
tempfile.tempdir = sys.argv[3]
sys.argv = ["run_all.py", "--verbose"]
e1 = bytes((i * 7) & 0xFF if 0x2000 <= i < 0xA000 else 0 for i in range(0x10000))
_register = smoke.register
def register(scenario):
    if scenario.name == "gssquared_boot_behavioral":
        scenario.emulator_options["expected_shr_hash"] = golden
        scenario.emulator_options["expected_identities"] = [{
            "pins_exe": "%016X" % __import__("differential.emulator", fromlist=["x"])
                .house_fnv64_file(Path(sys.executable)),
            "rom": "131072/4E6B6EE5B32F63CF", "build": "0.11.1881+813914fe"}]
    return _register(scenario)
smoke.register = register
def emulate(command, **kwargs):
    out_dir = (kwargs.get("env") or {}).get("A2GSPU_OUT_DIR")
    if out_dir:
        (Path(out_dir) / "spike_e1.bin").write_bytes(e1)
        (Path(out_dir) / "spike_e1.bin.meta.json").write_text(json.dumps({
            "schema": "a2artifact-v1", "format": "megaii-e1-64k-v1", "bytes": len(e1),
            "content_hash": "%016X" % house_fnv64(e1[0x2000:0xA000]),
            "content_hash_covers": "house-FNV-1a-64 over file bytes $2000-$9FFF",
            "file_hash": "%016X" % house_fnv64(e1)}))
    return subprocess.CompletedProcess(command, 0, telemetry, "")
with patch.object(subprocess, "run", side_effect=emulate):
    raise SystemExit(cli.main())
'''
        with tempfile.TemporaryDirectory() as directory:
            image = pathlib.Path(directory) / 'fixture.po'
            volume = bytearray(143360)
            volume[0x404] = 0xF1
            image.write_bytes(volume)
            env = dict(os.environ, ROSETTA_REQUIRE_GSSQUARED='1',
                       ROSETTA_EMULATOR_GSSQUARED=sys.executable,
                       ROSETTA_BOOT_IMAGE=str(image))
            result = subprocess.run(
                [sys.executable, '-c', code, str(GATE.parent), telemetry, directory,
                 golden, FIXTURE_EXE_HASH],
                env=env, capture_output=True, text=True, timeout=15)
            result.retained_evidence = [
                dict(manifest=json.loads(manifest.read_text(encoding='utf-8')),
                     stdout=(manifest.parent / '_rosetta_stdout.log').read_text(encoding='utf-8'),
                     stderr=(manifest.parent / '_rosetta_stderr.log').read_text(encoding='utf-8'))
                for manifest in pathlib.Path(directory).glob('rosetta_gss_*/_rosetta_failure.json')]
            return result

    @staticmethod
    def boot_output(*signals):
        return '\n'.join(('headless mode enabled', FIXTURE_PINS,
                          'GSDIAG: status=OK rc=0 gate=boot gsos_err=$0000 brk=0',
                          *signals))

    def check_log(self, content, expected, floor=1):
        with tempfile.TemporaryDirectory() as directory:
            log = pathlib.Path(directory) / "ctest.log"
            log.write_text(content, encoding="utf-8")
            result = subprocess.run(
                [sys.executable, str(GATE), "--log", str(log),
                 "--min-registered", str(floor)],
                capture_output=True, text=True, check=False,
            )
            self.assertEqual(result.returncode, expected, result.stdout + result.stderr)

    def test_remembered_hash_is_bound_to_the_file_as_stat_ed(self):
        # EXT-05: the shortcut the children use must never vouch for a file
        # that changed after the value was recorded.
        from differential import emulator
        with tempfile.TemporaryDirectory() as directory:
            target = pathlib.Path(directory) / 'exe'
            target.write_bytes(b'abc')
            real = emulator.house_fnv64(b'abc')
            emulator.remember_house_fnv64_file(target, real ^ 1)
            self.assertEqual(emulator.house_fnv64_file(target), real ^ 1)
            target.write_bytes(b'abcd')
            os.utime(target, ns=(1, 1))
            self.assertEqual(emulator.house_fnv64_file(target),
                             emulator.house_fnv64(b'abcd'))

    def test_success(self):
        self.check_log("100% tests passed, 0 tests failed out of 1\n", 0)

    def test_declared_skip(self):
        self.check_log(
            "1/1 Test #1: byte_diff_ad35driver ....***Skipped 0.01 sec\n"
            "100% tests passed, 0 tests failed out of 1\n", 0)

    def test_ctrl_skip_is_declared(self):
        self.check_log(
            "1/1 Test #1: ctrl_session ....***Skipped 0.01 sec\n"
            "100% tests passed, 0 tests failed out of 1\n", 0)

    def test_ctrl_missing_inputs_are_skip_or_required_failure(self):
        # Only discovery is replaced. Exercise the actual CLI argument handling,
        # prerequisite checks, diagnostics and process exit without an emulator.
        code = '''import sys
from unittest.mock import patch
sys.path.insert(0, sys.argv[1])
import ctrl_session_check as check
detected = None if sys.argv[3] == "emulator" else sys.executable
sys.argv = ["ctrl_session_check.py", "--image", sys.argv[2]]
with patch.object(check.GssquaredDriver, "detect", return_value=detected):
    raise SystemExit(check.main())
'''
        with tempfile.TemporaryDirectory() as directory:
            absent_image = str(pathlib.Path(directory) / 'absent.po')
            for missing in ('emulator', 'image'):
                for required in ('0', '1'):
                    with self.subTest(missing=missing, required=required):
                        env = dict(os.environ, ROSETTA_REQUIRE_GSSQUARED=required)
                        result = subprocess.run(
                            [sys.executable, '-c', code, str(GATE.parent / 'differential'),
                             absent_image, missing], env=env, capture_output=True, text=True,
                            timeout=15)
                        self.assertEqual(result.returncode, 1 if required == '1' else 77,
                                         result.stdout + result.stderr)
                        self.assertIn('FAIL:' if required == '1' else 'SKIP:', result.stdout)
                        self.assertIn('ROSETTA_REQUIRE_GSSQUARED', result.stdout)

    def test_ctrl_explicit_bad_configuration_never_skips(self):
        with tempfile.TemporaryDirectory() as directory:
            env = dict(os.environ, ROSETTA_REQUIRE_GSSQUARED='0',
                       ROSETTA_EMULATOR_GSSQUARED=str(pathlib.Path(directory) / 'absent-exe'))
            result = subprocess.run(
                [sys.executable, str(GATE.parent / 'differential/ctrl_session_check.py')],
                env=env, capture_output=True, text=True, timeout=15)
            self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
            self.assertIn('FAIL:', result.stdout)
            self.assertNotIn('SKIP:', result.stdout)

    def test_differential_absence_counts_behavior_and_skips(self):
        result = self.run_differential()
        self.assertEqual(result.returncode, 77, result.stdout + result.stderr)
        self.assertIn('[PASS][infrastructure] harness_self_test', result.stdout)
        self.assertIn('[SKIP][behavioral] gssquared_boot_behavioral', result.stdout)
        self.assertRegex(result.stdout, r'behavioral\s+pass=0\s+fail=0\s+skip=1')

    def test_differential_list_includes_unavailable_behavior(self):
        result = self.run_differential('--list')
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn('gssquared_boot_behavioral\tboot\tbehavioral', result.stdout)

    def test_required_behavior_cannot_be_disabled(self):
        for arguments in ((), ('--require-proofs', 'behavioral=0')):
            with self.subTest(arguments=arguments):
                result = self.run_differential(*arguments, required='1')
                self.assertEqual(result.returncode, 3, result.stdout + result.stderr)
                self.assertIn("proof-level 'behavioral' requires 1 passing, got 0", result.stdout)

    def test_differential_empty_registry_cannot_pass(self):
        result = self.run_differential(empty=True, required='1')
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn('No scenarios registered', result.stdout)

    def test_differential_bad_configuration_never_skips(self):
        for bad_image, bad_emulator in ((True, False), (False, True)):
            with self.subTest(image=bad_image, emulator=bad_emulator):
                result = self.run_differential(bad_image=bad_image, bad_emulator=bad_emulator)
                self.assertEqual(result.returncode, 1, result.stdout + result.stderr)

    def test_existing_unusable_emulator_never_skips(self):
        result = self.run_differential(bad_emulator='unusable')
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn('ROSETTA_EMULATOR_GSSQUARED', result.stdout)
        self.assertNotIn('[SKIP]', result.stdout)

    def test_boot_golden_requires_an_observed_hash(self):
        # LOOPA-09: the artifact binding requires stdout's SPIKE E1 hash to name
        # the spike_e1.bin it recomputes, so an absent or malformed hash now
        # fails there (missing-artifact), before the later missing-shr-hash
        # check, which a golden run can no longer reach.
        for hash_field in ('', 'hash=not-a-hash'):
            with self.subTest(hash_field=hash_field):
                result = self.run_boot_telemetry(self.boot_output(
                    f'SPIKE E1: nonzero=32768/32768 distinct=32 {hash_field}',
                    'SPIKE TRACE: (1 SHR writes)'))
                self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
                self.assertIn("stdout's SPIKE E1 hash (absent)", result.stdout)
                self.assertNotIn('matches golden', result.stdout)
                self.assertRegex(result.stdout, r'behavioral\s+pass=0\s+fail=1')
                self.assertEqual(len(result.retained_evidence), 1,
                                 'Missing golden observation discarded raw emulator evidence')
                evidence = result.retained_evidence[0]
                self.assertIn('distinct=32', evidence['stdout'])
                self.assertIn('(1 SHR writes)', evidence['stdout'])
                self.assertEqual(evidence['stderr'], '')
                self.assertIn("stdout's SPIKE E1 hash (absent)", evidence['manifest']['error'])
                self.assertEqual(evidence['manifest']['failure_contract']['detector'],
                                 'missing-artifact')

    def test_boot_progress_requires_a_changed_guest_signal(self):
        # A valid golden alone cannot establish that the guest ran. Missing
        # fields and cold-fill/zero fields must not vote for progress.
        for fields in ('', 'distinct=2', 'writes=0', 'distinct=2 writes=0'):
            with self.subTest(fields=fields):
                result = self.run_boot_telemetry(self.boot_output(
                    'SPIKE E1: nonzero=16384/32768 hash=2E304BF0147B220A'
                    + (' distinct=2' if 'distinct' in fields else ''),
                    *(['SPIKE TRACE: (0 SHR writes)'] if 'writes' in fields else [])))
                self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
                self.assertIn('progress', result.stdout)
                self.assertRegex(result.stdout, r'behavioral\s+pass=0\s+fail=1')
                self.assertEqual(len(result.retained_evidence), 1)
                self.assertEqual(result.retained_evidence[0]['manifest']['failure_contract']['detector'],
                                 'no-guest-progress' if fields == 'distinct=2 writes=0'
                                 else 'missing-progress-evidence')

    def test_boot_positive_signals_and_wrong_golden(self):
        for signal in ('distinct', 'writes', 'toolbox', 'wrong-golden'):
            with self.subTest(signal=signal):
                result = self.run_boot_telemetry(self.boot_output(
                    'SPIKE E1: nonzero=32768/32768 hash=' + FIXTURE_SHR
                    + (' distinct=32' if signal in ('distinct', 'wrong-golden') else ''),
                    *(['SPIKE TRACE: (1 SHR writes)'] if signal == 'writes' else []),
                    *(['IIGS TOOLBOX: ret Fixture ($0101) carry=0 err=$0000']
                      if signal == 'toolbox' else [])),
                    golden='0000000000000000' if signal == 'wrong-golden' else FIXTURE_SHR)
                self.assertEqual(result.returncode, 1 if signal == 'wrong-golden' else 0,
                                 result.stdout + result.stderr)
                if signal == 'wrong-golden':
                    self.assertIn('!= golden 0000000000000000', result.stdout)
                    self.assertEqual(len(result.retained_evidence), 1)
                    self.assertIn(FIXTURE_SHR, result.retained_evidence[0]['stdout'])
                else:
                    self.assertIn('matches golden', result.stdout)
                    self.assertRegex(result.stdout, r'behavioral\s+pass=1\s+fail=0')
                    self.assertEqual(result.retained_evidence, [], 'Successful runs must clean up')

    def test_differential_skip_is_declared(self):
        self.check_log(
            "1/1 Test #1: differential_harness ....***Skipped 0.01 sec\n"
            "100% tests passed, 0 tests failed out of 1\n", 0)

    def test_undeclared_skip(self):
        self.check_log(
            "1/1 Test #1: disappeared ....***Skipped 0.01 sec\n"
            "100% tests passed, 0 tests failed out of 1\n", 1)

    def test_incomplete(self):
        self.check_log("Start 1: unfinished\n", 1)

    def test_registration_floor(self):
        self.check_log("100% tests passed, 0 tests failed out of 1\n", 1, floor=2)

    def test_empty_suite(self):
        self.check_log("100% tests passed, 0 tests failed out of 0\n", 1, floor=0)

    def test_nested_success_does_not_hide_timeout(self):
        # --output-on-failure prints the timed-out child's output, including
        # summaries from any CTest process it ran, before the outer summary.
        self.check_log(
            "1/1 Test #1: integration ....***Timeout 10.00 sec\n"
            "100% tests passed, 0 tests failed out of 25\n"
            "0% tests passed, 1 tests failed out of 1\n", 1)

    def test_nested_success_does_not_hide_exception(self):
        self.check_log(
            "1/1 Test #1: integration ....***Exception: SegFault 0.01 sec\n"
            "100% tests passed, 0 tests failed out of 25\n"
            "0% tests passed, 1 tests failed out of 1\n", 1)


if __name__ == "__main__":
    unittest.main()
