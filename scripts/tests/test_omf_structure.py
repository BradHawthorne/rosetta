"""Independent wire fixtures keep structural/pipeline OMF checks honest."""
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from omf_compare import parse_omf
from test_pipeline import is_valid_omf, omf_has_global, omf_has_interseg


def segment(body, length=1):
    header = bytearray(56)
    struct.pack_into('<I', header, 0, len(header) + len(body))
    struct.pack_into('<I', header, 8, length)
    header[14:16] = b'\x04\x02'
    struct.pack_into('<HH', header, 40, 44, 56)
    header[54:56] = b'\x01S'
    return bytes(header) + body


def symbol(op, name, attrs=b'\0\0N\0'):
    return bytes((op, len(name))) + name + attrs


class OmfStructureTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='omf-structure-')
        self.addCleanup(self.temp.cleanup)
        self.path = Path(self.temp.name) / 'fixture.omf'

    def write(self, data):
        self.path.write_bytes(data)
        return self.path

    def test_positional_global_equate_and_expression(self):
        expr = b'\x81\x07\0\0\0\0'
        body = (b'\x02\xaa\xbb\xeb\x02' + expr
                + symbol(0xE6, b'foo', b'\0\0N\x01')
                + symbol(0xE7, b'constant', b'\0\0G\0') + expr
                + symbol(0xEF, b'local') + b'\x01\xcc\0')
        records = parse_omf(self.write(segment(body, 5)))[0]['records']
        global_ = next(r for r in records if r[0] == 'GLOBAL')
        self.assertEqual(global_[2:5], ('foo', ord('N'), 4))
        equate = next(r for r in records if r[0] == 'GEQU')
        self.assertEqual(equate[2:5], ('constant', ord('G'), expr))
        local = next(r for r in records if r[0] == 'LOCAL')
        self.assertEqual(local[4], 4)
        self.assertEqual(records[-1][0], 'END')
        self.assertTrue(omf_has_global(self.path, 'foo'))

    def test_legacy_global_and_mixed_entry_are_complete(self):
        legacy = symbol(0xE6, b'old', b'N\0\x56\x34\x12')
        records = parse_omf(self.write(segment(legacy + b'\x01\xaa\0')))[0]['records']
        self.assertEqual(records[0][2:5], ('old', ord('N'), 0x123456))
        mixed = symbol(0xE6, b'new') + symbol(0xF4, b'entry', b'N\0\x03\0\0')
        records = parse_omf(self.write(segment(mixed + b'\x01\xbb\0')))[0]['records']
        self.assertEqual([r[0] for r in records], ['GLOBAL', 'ENTRY_LEGACY', 'CONST', 'END'])

    def test_markers_inside_const_are_not_records(self):
        payload = symbol(0xE6, b'fake') + b'\xf6\x02\0\0\0\x01\0\0'
        self.write(segment(bytes([len(payload)]) + payload + b'\0', len(payload)))
        self.assertTrue(is_valid_omf(self.path))
        self.assertFalse(omf_has_global(self.path, 'fake'))
        self.assertFalse(omf_has_interseg(self.path))

    def test_foreign_and_ambiguous_entry_are_refused_explicitly(self):
        foreign = b'\xf4\x01\0\x34\x12\0\0\x03foo\0'
        with self.assertRaisesRegex(ValueError, 'foreign library ENTRY'):
            parse_omf(self.write(segment(foreign, 0)))
        # Both complete walks are plausible: historical name AB/value $5A0100,
        # versus library segment $4102/offset $4E42/name Z. Never guess a format.
        ambiguous = b'\xf4\x02ABN\0\0\x01Z\0'
        with self.assertRaisesRegex(ValueError, 'ambiguous OMF symbol/ENTRY'):
            parse_omf(self.write(segment(ambiguous, 0)))

    def test_relative_expression_origin_and_equate_framing(self):
        expr = b'\x87\x07\0\0\0\0'
        body = (b'\xee\x02\x04\0\0\0' + expr
                + symbol(0xE6, b'after')
                + symbol(0xF0, b'local_equate', b'\0\0G\0') + expr + b'\0')
        records = parse_omf(self.write(segment(body, 2)))[0]['records']
        self.assertEqual(records[0], ('RELEXPR', 56, 2, expr, 0, 4))
        self.assertEqual(records[1][2:5], ('after', ord('N'), 2))
        self.assertEqual(records[2][2:5], ('local_equate', ord('G'), expr))

    def test_real_interseg_after_data_is_found(self):
        body = b'\x02\0\0\xf6\x02\0\0\0\x01\0\0\0'
        self.write(segment(body, 2))
        self.assertTrue(is_valid_omf(self.path))
        self.assertTrue(omf_has_interseg(self.path))

    def test_unknown_record_invalidates_entire_prefix(self):
        body = symbol(0xE6, b'foo') + b'\x01\xaa\xff\x01\xbb\0'
        self.write(segment(body, 2))
        with self.assertRaises(ValueError):
            parse_omf(self.path)
        self.assertFalse(is_valid_omf(self.path))
        self.assertFalse(omf_has_global(self.path, 'foo'))

    def test_invalid_later_segment_invalidates_earlier_global(self):
        first = segment(symbol(0xE6, b'foo') + b'\x01\xaa\0')
        second = segment(b'\xff\0')
        self.write(first + second)
        self.assertFalse(is_valid_omf(self.path))
        self.assertFalse(omf_has_global(self.path, 'foo'))

    def test_truncated_headers_records_and_trailing_bytes_are_refused(self):
        valid = segment(b'\x01\xaa\0')
        malformed = [b'', valid[:43], valid[:-1], valid + b'junk',
                     segment(b'\x05\xaa\0'), segment(b'\xf2\xff\xff\xff\xff\0'),
                     segment(b'\xeb\x02\x81\x01\0\0\0'),
                     segment(b'\xeb\x02\x99\0\0'),
                     segment(b'\xe7\x7fA\0'), segment(b'\x01\xaa\0\x01\xbb')]
        for data in malformed:
            with self.subTest(data=data):
                self.write(data)
                with self.assertRaises(ValueError):
                    parse_omf(self.path)
                self.assertFalse(is_valid_omf(self.path))

    def test_cli_cannot_score_partially_parsed_inputs(self):
        self.write(segment(b'\x01\xaa\xff\x01\xbb\0', 2))
        other = self.path.with_name('other.omf')
        other.write_bytes(segment(b'\x01\xaa\xff\x01\xcc\0', 2))
        result = subprocess.run([sys.executable, str(Path(__file__).resolve().parents[1]
                                                   / 'omf_compare.py'),
                                 str(self.path), str(other)], capture_output=True, text=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('unsupported OMF record', result.stdout + result.stderr)


if __name__ == '__main__':
    unittest.main()
