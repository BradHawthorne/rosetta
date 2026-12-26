"""Exercise fuzz verdicts with the process exit codes Python actually returns."""
import importlib.util
from pathlib import Path
import unittest


SPEC = importlib.util.spec_from_file_location(
    "fuzz_omf", Path(__file__).resolve().parents[1] / "fuzz_omf_readers.py")
FUZZ = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(FUZZ)


class FuzzExitTests(unittest.TestCase):
    def test_success_and_parser_rejections(self):
        for code in (0, 1, 2, 77, 127, 255, 0xFFFFFFFF):
            with self.subTest(code=code):
                self.assertFalse(FUZZ.crash_exit_code(code, windows=True))

    def test_windows_exceptions(self):
        for code in (0xC0000005, 0xC000001D, 0xC0000094, 0xC00000FD,
                     0xC0000409, 0x80000003, 0x40000015):
            with self.subTest(code=code):
                self.assertTrue(FUZZ.crash_exit_code(code, windows=True))

    def test_posix_signals(self):
        for code in (-4, -6, -8, -11):
            self.assertTrue(FUZZ.crash_exit_code(code, windows=False))


if __name__ == "__main__":
    unittest.main()
