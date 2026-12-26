#!/usr/bin/env python3
"""Apple Partition Map offsets have an independent format oracle.

Inside Macintosh: Devices, SCSI Manager, pp. 3-12, 3-15 and 3-26:
https://developer.apple.com/library/archive/documentation/mac/pdf/Devices/SCSI_Manager.pdf
pmLgDataStart addresses blocks within the partition, beginning at zero.
These fixtures do not use diskiigs to construct their maps.
"""
import argparse
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest

TOOL = None


def entry(start, count, logical, data_count, name, kind):
    result = bytearray(512)
    result[:2] = b"PM"
    struct.pack_into(">III", result, 4, 2, start, count)
    result[16:16 + len(name)] = name
    result[48:48 + len(kind)] = kind
    struct.pack_into(">II", result, 80, logical, data_count)
    return result


class PartitionRanges(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)

    def run_tool(self, *args):
        return subprocess.run([TOOL, *map(str, args)], capture_output=True,
                              text=True, timeout=20)

    def fixture(self, logical, count):
        payload = bytes((i * 17 + 9) % 256 for i in range(280 * 512))
        image = bytearray(1600 * 512)
        image[512:1024] = entry(1, 2, 0, 2, b"Map", b"Apple_partition_map")
        image[1024:1536] = entry(32, 280, logical, count, b"Data", b"Apple_PRODOS")
        image[32 * 512:312 * 512] = payload
        path = self.root / "foreign.po"
        path.write_bytes(image)
        return path, payload

    def check_valid(self, logical, count):
        path, expected = self.fixture(logical, count)
        for command in ("smartport-info", "smartport-verify"):
            with self.subTest(command=command):
                result = self.run_tool(command, path)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        output = self.root / "extracted"
        result = self.run_tool("smartport-extract", path, output)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        files = list(output.glob("*.po"))
        self.assertEqual(len(files), 1)
        # Extract is a physical partition copy and preserves prefix blocks too.
        self.assertEqual(files[0].read_bytes(), expected)

    def test_foreign_partition_starts_at_logical_zero(self):
        self.check_valid(0, 280)

    def test_foreign_partition_has_reserved_prefix(self):
        self.check_valid(3, 277)

    def test_logical_end_must_fit_partition_including_overflow(self):
        for logical, count in ((1, 280), (280, 1), (0xFFFFFFFF, 2)):
            with self.subTest(logical=logical, count=count):
                path, _ = self.fixture(logical, count)
                for command in ("smartport-info", "smartport-verify", "smartport-extract"):
                    args = [command, path]
                    output = self.root / f"invalid_{logical}_{command}"
                    if command == "smartport-extract":
                        args.append(output)
                    result = self.run_tool(*args)
                    self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
                    self.assertFalse(list(output.glob("*.po")))

    def test_writer_uses_relative_zero_for_every_partition(self):
        part = self.root / "part.po"
        part.write_bytes(bytes(280 * 512))
        for suffix in ("po", "2mg"):
            with self.subTest(format=suffix):
                output = self.root / f"built.{suffix}"
                result = self.run_tool("smartport-build", output, part)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                raw = output.read_bytes()
                offset = struct.unpack_from("<I", raw, 24)[0] if suffix == "2mg" else 0
                for index in (1, 2):
                    actual = struct.unpack_from(">I", raw, offset + index * 512 + 80)[0]
                    self.assertEqual(actual, 0, f"partition {index} logical start")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--diskiigs", required=True)
    args, remaining = parser.parse_known_args()
    TOOL = str(Path(args.diskiigs).resolve())
    unittest.main(argv=[__file__, *remaining])
