"""The image oracle must consume symbols without changing or hiding image bytes."""
import contextlib
import io
from pathlib import Path
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from omf_image_diff import parse_omf_segments, main


def segment(body):
    header = bytearray(56)
    struct.pack_into('<I', header, 0, 57 + len(body))
    header[14:16] = b'\x04\x02'
    struct.pack_into('<HH', header, 40, 44, 56)
    header[54:56] = b'\x01S'
    return header + body + b'\0'


class ImageOracleTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='image-oracle-')
        self.addCleanup(self.temp.cleanup)
        self.path = Path(self.temp.name) / 'fixture.omf'

    def decode(self, body):
        self.path.write_bytes(segment(body))
        return parse_omf_segments(self.path)

    def test_positional_and_legacy_symbols_preserve_following_data(self):
        for tail in (b'\0\0N\0', b'N\0\x03\0\0'):
            with self.subTest(tail=tail):
                result = self.decode(b'\x02\xaa\xbb' + b'\xe6\x01F' + tail
                                     + b'\x02\xcc\xdd')
                self.assertEqual(result, ([(0, b'\xaa\xbb\xcc\xdd')], 0))

    def test_local_and_equate_records_do_not_end_image(self):
        equ = b'\xe7\x01C\0\0G\0\x81\x03\0\0\0\0'
        local = b'\xef\x01L\0\0N\0'
        self.assertEqual(self.decode(b'\x01\xaa' + equ + local + b'\x01\xbb'),
                         ([(0, b'\xaa\xbb')], 0))

    def test_unknown_record_cannot_hide_different_tail(self):
        self.path.write_bytes(segment(b'\x01\xaa\xff\x01\xbb'))
        other = self.path.with_name('other.omf')
        other.write_bytes(segment(b'\x01\xaa\xff\x01\xcc'))
        with contextlib.redirect_stdout(io.StringIO()):
            old = sys.argv
            try:
                sys.argv = ['omf_image_diff', str(self.path), str(other)]
                self.assertNotEqual(main(), 0)
            finally:
                sys.argv = old


if __name__ == '__main__':
    unittest.main()
