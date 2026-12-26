"""Tests for diff_engine.py - ROM comparison functionality."""

import pytest

from romiigs.core.diff_engine import (
    DiffEngine, DiffRegion, DiffSummary, DiffByte, DiffType
)


class TestDiffByte:
    """Tests for DiffByte dataclass."""

    def test_modified_byte(self):
        """Test detecting modified byte."""
        diff = DiffByte(address=0x1000, rom1_value=0x00, rom2_value=0xFF)

        assert diff.diff_type == DiffType.MODIFIED
        assert diff.address == 0x1000

    def test_added_byte(self):
        """Test detecting added byte (in ROM2 only)."""
        diff = DiffByte(address=0x1000, rom1_value=None, rom2_value=0xFF)

        assert diff.diff_type == DiffType.ADDED

    def test_removed_byte(self):
        """Test detecting removed byte (in ROM1 only)."""
        diff = DiffByte(address=0x1000, rom1_value=0xFF, rom2_value=None)

        assert diff.diff_type == DiffType.REMOVED

    def test_identical_byte(self):
        """Test detecting identical byte."""
        diff = DiffByte(address=0x1000, rom1_value=0xFF, rom2_value=0xFF)

        assert diff.diff_type == DiffType.IDENTICAL


class TestDiffRegion:
    """Tests for DiffRegion dataclass."""

    def test_diff_region_creation(self):
        """Test creating a diff region."""
        region = DiffRegion(
            start_address=0x1000,
            end_address=0x1010,
            rom1_bytes=b'\x00' * 16,
            rom2_bytes=b'\xFF' * 16,
        )

        assert region.start_address == 0x1000
        assert region.end_address == 0x1010
        assert region.size == 16
        assert len(region.rom1_bytes) == 16

    def test_diff_region_type_modified(self):
        """Test region type is MODIFIED."""
        region = DiffRegion(
            start_address=0x100,
            end_address=0x200,
            rom1_bytes=b'\x00' * 256,
            rom2_bytes=b'\xFF' * 256,
        )

        assert region.diff_type == DiffType.MODIFIED

    def test_diff_region_type_added(self):
        """Test region type is ADDED."""
        region = DiffRegion(
            start_address=0x100,
            end_address=0x200,
            rom1_bytes=b'',
            rom2_bytes=b'\xFF' * 256,
        )

        assert region.diff_type == DiffType.ADDED

    def test_to_dict(self):
        """Test converting region to dictionary."""
        region = DiffRegion(
            start_address=0xFF0000,
            end_address=0xFF0010,
            rom1_bytes=b'\x00' * 16,
            rom2_bytes=b'\xFF' * 16,
            component="Serial",
        )

        d = region.to_dict()

        assert d['start'] == "$FF0000"
        assert d['end'] == "$FF0010"
        assert d['size'] == 16
        assert d['component'] == "Serial"


class TestDiffEngine:
    """Tests for DiffEngine class."""

    def test_engine_creation(self):
        """Test creating a diff engine."""
        engine = DiffEngine()
        assert engine is not None
        assert engine.gap_threshold > 0

    def test_compare_identical(self):
        """Test comparing identical data."""
        data = bytes(1024)
        engine = DiffEngine()

        diffs = list(engine.compare_bytes(data, data))

        assert len(diffs) == 0

    def test_compare_single_diff(self):
        """Test comparing data with single byte difference."""
        data1 = bytearray(1024)
        data2 = bytearray(1024)
        data2[512] = 0xFF  # Single difference at offset 512

        engine = DiffEngine()
        diffs = list(engine.compare_bytes(bytes(data1), bytes(data2)))

        assert len(diffs) == 1
        assert diffs[0].address == 512
        assert diffs[0].rom1_value == 0x00
        assert diffs[0].rom2_value == 0xFF

    def test_find_diff_regions_single(self):
        """Test finding single diff region."""
        data1 = bytearray(1024)
        data2 = bytearray(1024)
        data2[512] = 0xFF

        engine = DiffEngine()
        regions = engine.find_diff_regions(bytes(data1), bytes(data2))

        assert len(regions) == 1
        assert regions[0].start_address == 512
        assert regions[0].size == 1

    def test_find_diff_regions_contiguous(self):
        """Test that contiguous differences are grouped."""
        data1 = bytearray(1024)
        data2 = bytearray(1024)

        # Modify bytes 100-109 (10 consecutive bytes)
        for i in range(100, 110):
            data2[i] = 0xFF

        engine = DiffEngine()
        regions = engine.find_diff_regions(bytes(data1), bytes(data2))

        # Should be grouped into one region
        assert len(regions) == 1
        assert regions[0].start_address == 100
        assert regions[0].size == 10

    def test_find_diff_regions_with_gap(self):
        """Test regions with small gap are merged."""
        data1 = bytearray(1024)
        data2 = bytearray(1024)

        # Two modifications with small gap (within gap_threshold)
        data2[100] = 0xFF
        data2[105] = 0xFF  # Gap of 4

        engine = DiffEngine()
        engine.gap_threshold = 8
        regions = engine.find_diff_regions(bytes(data1), bytes(data2))

        # Should be merged into one region
        assert len(regions) == 1

    def test_find_diff_regions_separate(self):
        """Test regions with large gap are separate."""
        data1 = bytearray(1024)
        data2 = bytearray(1024)

        # Two modifications far apart
        data2[100] = 0xFF
        data2[500] = 0xFF

        engine = DiffEngine()
        engine.gap_threshold = 8
        regions = engine.find_diff_regions(bytes(data1), bytes(data2))

        # Should be two separate regions
        assert len(regions) == 2

    def test_compare_different_sizes(self):
        """Test comparing data of different sizes."""
        data1 = bytes(1024)
        data2 = bytes(2048)

        engine = DiffEngine()
        diffs = list(engine.compare_bytes(data1, data2))

        # All extra bytes in data2 should be differences
        assert len(diffs) == 1024

    def test_base_address(self):
        """Test base address offset is applied."""
        data1 = bytearray(100)
        data2 = bytearray(100)
        data2[50] = 0xFF

        engine = DiffEngine()
        regions = engine.find_diff_regions(
            bytes(data1), bytes(data2),
            base_address=0xFF0000
        )

        assert regions[0].start_address == 0xFF0000 + 50


class TestDiffSummary:
    """Tests for DiffSummary dataclass."""

    def test_summary_creation(self):
        """Test creating a diff summary."""
        summary = DiffSummary(
            rom1_name="ROM1",
            rom2_name="ROM2",
            rom1_size=1024,
            rom2_size=1024,
            rom1_checksum="abc123",
            rom2_checksum="def456",
            total_bytes_compared=1024,
            identical_bytes=974,
            modified_bytes=50,
            added_bytes=0,
            removed_bytes=0,
        )

        assert summary.rom1_name == "ROM1"
        assert summary.identical_bytes == 974

    def test_match_percentage(self):
        """Test match percentage calculation."""
        summary = DiffSummary(
            rom1_name="ROM1",
            rom2_name="ROM2",
            rom1_size=100,
            rom2_size=100,
            rom1_checksum="",
            rom2_checksum="",
            total_bytes_compared=100,
            identical_bytes=90,
            modified_bytes=10,
            added_bytes=0,
            removed_bytes=0,
        )

        assert summary.match_percentage == 90.0
