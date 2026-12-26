"""Tests for the RegionMap data model."""

import pytest
from romiigs.core.region_map import (
    RegionType, RegionSource, Region, RegionMap,
)


# --- Region dataclass tests ---

class TestRegion:
    """Tests for the Region dataclass."""

    def test_region_size(self):
        r = Region(start=0x1000, end=0x2000, region_type=RegionType.CODE,
                   source=RegionSource.AUTO_DETECTED)
        assert r.size == 0x1000

    def test_region_contains(self):
        r = Region(start=0x1000, end=0x2000, region_type=RegionType.CODE,
                   source=RegionSource.AUTO_DETECTED)
        assert r.contains(0x1000)
        assert r.contains(0x1500)
        assert r.contains(0x1FFF)
        assert not r.contains(0x0FFF)
        assert not r.contains(0x2000)  # end is exclusive

    def test_region_overlaps(self):
        r1 = Region(start=0x1000, end=0x2000, region_type=RegionType.CODE,
                    source=RegionSource.AUTO_DETECTED)
        r2 = Region(start=0x1800, end=0x2800, region_type=RegionType.DATA_BYTE,
                    source=RegionSource.AUTO_DETECTED)
        assert r1.overlaps(r2)
        assert r2.overlaps(r1)

    def test_region_no_overlap(self):
        r1 = Region(start=0x1000, end=0x2000, region_type=RegionType.CODE,
                    source=RegionSource.AUTO_DETECTED)
        r2 = Region(start=0x2000, end=0x3000, region_type=RegionType.DATA_BYTE,
                    source=RegionSource.AUTO_DETECTED)
        assert not r1.overlaps(r2)
        assert not r2.overlaps(r1)

    def test_region_repr(self):
        r = Region(start=0xFF0000, end=0xFF1000, region_type=RegionType.CODE,
                   source=RegionSource.LISTING_FILE, label="Serial")
        s = repr(r)
        assert "FF0000" in s
        assert "CODE" in s
        assert "Serial" in s

    def test_region_metadata(self):
        r = Region(start=0, end=10, region_type=RegionType.FILL,
                   source=RegionSource.AUTO_DETECTED,
                   metadata={"fill_byte": 0x00})
        assert r.metadata["fill_byte"] == 0x00


# --- RegionMap basic operations ---

class TestRegionMapBasic:
    """Tests for basic RegionMap operations."""

    def test_empty_map(self):
        rm = RegionMap(0x40000)
        assert rm.rom_size == 0x40000
        assert rm.region_count == 0
        assert rm.get_region_at(0) is None

    def test_add_single_region(self):
        rm = RegionMap(0x40000)
        r = Region(start=0x1000, end=0x2000, region_type=RegionType.CODE,
                   source=RegionSource.AUTO_DETECTED)
        assert rm.add_region(r)
        assert rm.region_count == 1

    def test_add_invalid_region_start_ge_end(self):
        rm = RegionMap(0x40000)
        r = Region(start=0x2000, end=0x1000, region_type=RegionType.CODE,
                   source=RegionSource.AUTO_DETECTED)
        assert not rm.add_region(r)

    def test_add_zero_size_region(self):
        rm = RegionMap(0x40000)
        r = Region(start=0x1000, end=0x1000, region_type=RegionType.CODE,
                   source=RegionSource.AUTO_DETECTED)
        assert not rm.add_region(r)

    def test_add_negative_start(self):
        rm = RegionMap(0x40000)
        r = Region(start=-1, end=0x1000, region_type=RegionType.CODE,
                   source=RegionSource.AUTO_DETECTED)
        assert not rm.add_region(r)

    def test_add_multiple_non_overlapping(self):
        rm = RegionMap(0x40000)
        r1 = Region(start=0x1000, end=0x2000, region_type=RegionType.CODE,
                    source=RegionSource.AUTO_DETECTED)
        r2 = Region(start=0x3000, end=0x4000, region_type=RegionType.DATA_BYTE,
                    source=RegionSource.AUTO_DETECTED)
        r3 = Region(start=0x2000, end=0x3000, region_type=RegionType.STRING_ASCII,
                    source=RegionSource.AUTO_DETECTED)
        assert rm.add_region(r1)
        assert rm.add_region(r2)
        assert rm.add_region(r3)
        assert rm.region_count == 3

    def test_sorted_order(self):
        rm = RegionMap(0x40000)
        rm.add_region(Region(start=0x3000, end=0x4000,
                             region_type=RegionType.CODE,
                             source=RegionSource.AUTO_DETECTED))
        rm.add_region(Region(start=0x1000, end=0x2000,
                             region_type=RegionType.DATA_BYTE,
                             source=RegionSource.AUTO_DETECTED))
        regions = rm.all_regions()
        assert regions[0].start == 0x1000
        assert regions[1].start == 0x3000


# --- Query operations ---

class TestRegionMapQuery:
    """Tests for querying the RegionMap."""

    def setup_method(self):
        self.rm = RegionMap(0x40000)
        self.rm.add_region(Region(start=0x1000, end=0x2000,
                                  region_type=RegionType.CODE,
                                  source=RegionSource.AUTO_DETECTED,
                                  label="code_block"))
        self.rm.add_region(Region(start=0x3000, end=0x3100,
                                  region_type=RegionType.STRING_ASCII,
                                  source=RegionSource.AUTO_DETECTED,
                                  label="message_table"))
        self.rm.add_region(Region(start=0x5000, end=0x6000,
                                  region_type=RegionType.FILL,
                                  source=RegionSource.AUTO_DETECTED))

    def test_get_region_at_start(self):
        r = self.rm.get_region_at(0x1000)
        assert r is not None
        assert r.region_type == RegionType.CODE

    def test_get_region_at_middle(self):
        r = self.rm.get_region_at(0x1800)
        assert r is not None
        assert r.region_type == RegionType.CODE

    def test_get_region_at_end_exclusive(self):
        r = self.rm.get_region_at(0x2000)
        assert r is None  # end is exclusive

    def test_get_region_at_gap(self):
        r = self.rm.get_region_at(0x2500)
        assert r is None

    def test_get_region_at_before_all(self):
        r = self.rm.get_region_at(0x0500)
        assert r is None

    def test_get_type_at(self):
        assert self.rm.get_type_at(0x1000) == RegionType.CODE
        assert self.rm.get_type_at(0x3050) == RegionType.STRING_ASCII
        assert self.rm.get_type_at(0x5500) == RegionType.FILL
        assert self.rm.get_type_at(0x0000) == RegionType.UNKNOWN

    def test_get_regions_in_range_exact(self):
        regions = self.rm.get_regions_in_range(0x1000, 0x2000)
        assert len(regions) == 1
        assert regions[0].region_type == RegionType.CODE

    def test_get_regions_in_range_partial_overlap(self):
        regions = self.rm.get_regions_in_range(0x1800, 0x3200)
        assert len(regions) == 2  # CODE and STRING_ASCII

    def test_get_regions_in_range_all(self):
        regions = self.rm.get_regions_in_range(0x0000, 0x40000)
        assert len(regions) == 3

    def test_get_regions_in_range_no_match(self):
        regions = self.rm.get_regions_in_range(0x2000, 0x3000)
        assert len(regions) == 0


# --- Overlap handling ---

class TestRegionMapOverlap:
    """Tests for overlap handling with priority."""

    def test_reject_overlap_default(self):
        rm = RegionMap(0x40000)
        r1 = Region(start=0x1000, end=0x2000, region_type=RegionType.CODE,
                    source=RegionSource.AUTO_DETECTED)
        r2 = Region(start=0x1800, end=0x2800, region_type=RegionType.DATA_BYTE,
                    source=RegionSource.AUTO_DETECTED)
        assert rm.add_region(r1)
        assert not rm.add_region(r2)  # rejected, no allow_overlap

    def test_higher_priority_replaces(self):
        rm = RegionMap(0x40000)
        r1 = Region(start=0x1000, end=0x2000, region_type=RegionType.CODE,
                    source=RegionSource.AUTO_DETECTED)  # priority 10
        r2 = Region(start=0x1000, end=0x2000, region_type=RegionType.DATA_BYTE,
                    source=RegionSource.LISTING_FILE)  # priority 50
        assert rm.add_region(r1)
        assert rm.add_region(r2, allow_overlap=True)
        assert rm.region_count == 1
        assert rm.get_type_at(0x1500) == RegionType.DATA_BYTE

    def test_lower_priority_blocked(self):
        rm = RegionMap(0x40000)
        r1 = Region(start=0x1000, end=0x2000, region_type=RegionType.CODE,
                    source=RegionSource.LISTING_FILE)  # priority 50
        r2 = Region(start=0x1000, end=0x2000, region_type=RegionType.DATA_BYTE,
                    source=RegionSource.AUTO_DETECTED)  # priority 10
        assert rm.add_region(r1)
        assert rm.add_region(r2, allow_overlap=True)
        # Lower priority should not replace
        assert rm.get_type_at(0x1500) == RegionType.CODE

    def test_partial_overlap_higher_priority_splits_existing(self):
        rm = RegionMap(0x40000)
        r1 = Region(start=0x1000, end=0x3000, region_type=RegionType.CODE,
                    source=RegionSource.AUTO_DETECTED)  # priority 10
        r2 = Region(start=0x1800, end=0x2800, region_type=RegionType.DATA_BYTE,
                    source=RegionSource.LISTING_FILE)  # priority 50
        assert rm.add_region(r1)
        assert rm.add_region(r2, allow_overlap=True)
        # Should have 3 regions: CODE[1000-1800], DATA[1800-2800], CODE[2800-3000]
        assert rm.get_type_at(0x1000) == RegionType.CODE
        assert rm.get_type_at(0x1800) == RegionType.DATA_BYTE
        assert rm.get_type_at(0x2800) == RegionType.CODE

    def test_user_override_always_wins(self):
        rm = RegionMap(0x40000)
        r1 = Region(start=0x1000, end=0x2000, region_type=RegionType.CODE,
                    source=RegionSource.LISTING_FILE)
        r2 = Region(start=0x1000, end=0x2000, region_type=RegionType.DATA_BYTE,
                    source=RegionSource.USER_OVERRIDE)
        assert rm.add_region(r1)
        assert rm.add_region(r2, allow_overlap=True)
        assert rm.get_type_at(0x1500) == RegionType.DATA_BYTE

    def test_same_priority_new_wins(self):
        rm = RegionMap(0x40000)
        r1 = Region(start=0x1000, end=0x2000, region_type=RegionType.CODE,
                    source=RegionSource.AUTO_DETECTED)
        r2 = Region(start=0x1000, end=0x2000, region_type=RegionType.DATA_BYTE,
                    source=RegionSource.AUTO_DETECTED)
        assert rm.add_region(r1)
        assert rm.add_region(r2, allow_overlap=True)
        assert rm.get_type_at(0x1500) == RegionType.DATA_BYTE


# --- Merge operations ---

class TestRegionMapMerge:
    """Tests for merging adjacent regions."""

    def test_merge_adjacent_same_type_source(self):
        rm = RegionMap(0x40000)
        rm.add_region(Region(start=0x1000, end=0x2000,
                             region_type=RegionType.CODE,
                             source=RegionSource.AUTO_DETECTED))
        rm.add_region(Region(start=0x2000, end=0x3000,
                             region_type=RegionType.CODE,
                             source=RegionSource.AUTO_DETECTED))
        merged = rm.merge_adjacent()
        assert merged == 1
        assert rm.region_count == 1
        r = rm.get_region_at(0x1000)
        assert r.end == 0x3000

    def test_no_merge_different_type(self):
        rm = RegionMap(0x40000)
        rm.add_region(Region(start=0x1000, end=0x2000,
                             region_type=RegionType.CODE,
                             source=RegionSource.AUTO_DETECTED))
        rm.add_region(Region(start=0x2000, end=0x3000,
                             region_type=RegionType.DATA_BYTE,
                             source=RegionSource.AUTO_DETECTED))
        merged = rm.merge_adjacent()
        assert merged == 0
        assert rm.region_count == 2

    def test_no_merge_gap_between(self):
        rm = RegionMap(0x40000)
        rm.add_region(Region(start=0x1000, end=0x2000,
                             region_type=RegionType.CODE,
                             source=RegionSource.AUTO_DETECTED))
        rm.add_region(Region(start=0x2001, end=0x3000,
                             region_type=RegionType.CODE,
                             source=RegionSource.AUTO_DETECTED))
        merged = rm.merge_adjacent()
        assert merged == 0

    def test_merge_not_same_type_only(self):
        rm = RegionMap(0x40000)
        rm.add_region(Region(start=0x1000, end=0x2000,
                             region_type=RegionType.CODE,
                             source=RegionSource.AUTO_DETECTED))
        rm.add_region(Region(start=0x2000, end=0x3000,
                             region_type=RegionType.CODE,
                             source=RegionSource.LISTING_FILE))
        # With same_type_only=True, different sources prevent merge
        merged = rm.merge_adjacent(same_type_only=True)
        assert merged == 0
        # With same_type_only=False, same type is enough
        merged = rm.merge_adjacent(same_type_only=False)
        assert merged == 1

    def test_merge_chain(self):
        rm = RegionMap(0x40000)
        for i in range(5):
            rm.add_region(Region(start=0x1000 + i * 0x100,
                                 end=0x1000 + (i + 1) * 0x100,
                                 region_type=RegionType.FILL,
                                 source=RegionSource.AUTO_DETECTED,
                                 metadata={"fill_byte": 0x00}))
        assert rm.region_count == 5
        merged = rm.merge_adjacent()
        assert merged == 4
        assert rm.region_count == 1
        r = rm.get_region_at(0x1000)
        assert r.end == 0x1500

    def test_merge_preserves_label(self):
        rm = RegionMap(0x40000)
        rm.add_region(Region(start=0x1000, end=0x2000,
                             region_type=RegionType.CODE,
                             source=RegionSource.AUTO_DETECTED))
        rm.add_region(Region(start=0x2000, end=0x3000,
                             region_type=RegionType.CODE,
                             source=RegionSource.AUTO_DETECTED,
                             label="subroutine"))
        rm.merge_adjacent()
        r = rm.get_region_at(0x1000)
        assert r.label == "subroutine"


# --- Coverage statistics ---

class TestRegionMapCoverage:
    """Tests for coverage statistics."""

    def test_coverage_stats(self):
        rm = RegionMap(0x40000)
        rm.add_region(Region(start=0x0000, end=0x1000,
                             region_type=RegionType.CODE,
                             source=RegionSource.AUTO_DETECTED))
        rm.add_region(Region(start=0x1000, end=0x1100,
                             region_type=RegionType.STRING_ASCII,
                             source=RegionSource.AUTO_DETECTED))
        stats = rm.get_coverage_stats()
        assert stats[RegionType.CODE] == 0x1000
        assert stats[RegionType.STRING_ASCII] == 0x100

    def test_total_classified(self):
        rm = RegionMap(0x40000)
        rm.add_region(Region(start=0x0000, end=0x10000,
                             region_type=RegionType.CODE,
                             source=RegionSource.AUTO_DETECTED))
        rm.add_region(Region(start=0x10000, end=0x20000,
                             region_type=RegionType.FILL,
                             source=RegionSource.AUTO_DETECTED))
        assert rm.get_total_classified() == 0x20000

    def test_coverage_percentage(self):
        rm = RegionMap(0x40000)  # 256KB
        rm.add_region(Region(start=0x0000, end=0x20000,
                             region_type=RegionType.CODE,
                             source=RegionSource.AUTO_DETECTED))
        assert rm.get_coverage_percentage() == pytest.approx(50.0)

    def test_coverage_percentage_empty(self):
        rm = RegionMap(0x40000)
        assert rm.get_coverage_percentage() == pytest.approx(0.0)

    def test_coverage_percentage_zero_size_rom(self):
        rm = RegionMap(0)
        assert rm.get_coverage_percentage() == pytest.approx(0.0)

    def test_unclassified_ranges(self):
        rm = RegionMap(0x5000)
        rm.add_region(Region(start=0x1000, end=0x2000,
                             region_type=RegionType.CODE,
                             source=RegionSource.AUTO_DETECTED))
        rm.add_region(Region(start=0x3000, end=0x4000,
                             region_type=RegionType.DATA_BYTE,
                             source=RegionSource.AUTO_DETECTED))
        gaps = rm.get_unclassified_ranges()
        assert (0x0000, 0x1000) in gaps
        assert (0x2000, 0x3000) in gaps
        assert (0x4000, 0x5000) in gaps

    def test_unclassified_ranges_fully_covered(self):
        rm = RegionMap(0x2000)
        rm.add_region(Region(start=0x0000, end=0x2000,
                             region_type=RegionType.CODE,
                             source=RegionSource.AUTO_DETECTED))
        gaps = rm.get_unclassified_ranges()
        assert len(gaps) == 0


# --- Source management ---

class TestRegionMapSource:
    """Tests for source-based operations."""

    def test_clear_source(self):
        rm = RegionMap(0x40000)
        rm.add_region(Region(start=0x1000, end=0x2000,
                             region_type=RegionType.CODE,
                             source=RegionSource.AUTO_DETECTED))
        rm.add_region(Region(start=0x3000, end=0x4000,
                             region_type=RegionType.DATA_BYTE,
                             source=RegionSource.LISTING_FILE))
        rm.add_region(Region(start=0x5000, end=0x6000,
                             region_type=RegionType.FILL,
                             source=RegionSource.AUTO_DETECTED))

        removed = rm.clear_source(RegionSource.AUTO_DETECTED)
        assert removed == 2
        assert rm.region_count == 1
        assert rm.get_type_at(0x3500) == RegionType.DATA_BYTE

    def test_clear_all(self):
        rm = RegionMap(0x40000)
        rm.add_region(Region(start=0x1000, end=0x2000,
                             region_type=RegionType.CODE,
                             source=RegionSource.AUTO_DETECTED))
        rm.clear_all()
        assert rm.region_count == 0

    def test_remove_region(self):
        rm = RegionMap(0x40000)
        r1 = Region(start=0x1000, end=0x2000,
                     region_type=RegionType.CODE,
                     source=RegionSource.AUTO_DETECTED)
        r2 = Region(start=0x3000, end=0x4000,
                     region_type=RegionType.DATA_BYTE,
                     source=RegionSource.USER_OVERRIDE)
        rm.add_region(r1)
        rm.add_region(r2)
        assert rm.region_count == 2

        result = rm.remove_region(r1)
        assert result is True
        assert rm.region_count == 1
        assert rm.get_region_at(0x1500) is None
        assert rm.get_region_at(0x3500) is not None

    def test_remove_region_not_found(self):
        rm = RegionMap(0x40000)
        r = Region(start=0x1000, end=0x2000,
                   region_type=RegionType.CODE,
                   source=RegionSource.AUTO_DETECTED)
        result = rm.remove_region(r)
        assert result is False


# --- Serialization ---

class TestRegionMapSerialization:
    """Tests for serialization/deserialization."""

    def test_to_dict(self):
        rm = RegionMap(0x40000)
        rm.add_region(Region(start=0x1000, end=0x2000,
                             region_type=RegionType.CODE,
                             source=RegionSource.LISTING_FILE,
                             label="entry",
                             metadata={"m_flag": True}))
        d = rm.to_dict()
        assert d["rom_size"] == 0x40000
        assert len(d["regions"]) == 1
        assert d["regions"][0]["type"] == "CODE"
        assert d["regions"][0]["source"] == "LISTING_FILE"
        assert d["regions"][0]["label"] == "entry"
        assert d["regions"][0]["metadata"]["m_flag"] is True

    def test_from_dict(self):
        data = {
            "rom_size": 0x40000,
            "regions": [
                {
                    "start": 0x1000,
                    "end": 0x2000,
                    "type": "CODE",
                    "source": "LISTING_FILE",
                    "label": "test",
                    "metadata": {},
                },
                {
                    "start": 0x3000,
                    "end": 0x4000,
                    "type": "STRING_ASCII",
                    "source": "AUTO_DETECTED",
                },
            ],
        }
        rm = RegionMap.from_dict(data)
        assert rm.rom_size == 0x40000
        assert rm.region_count == 2
        assert rm.get_type_at(0x1500) == RegionType.CODE
        assert rm.get_type_at(0x3500) == RegionType.STRING_ASCII

    def test_round_trip(self):
        rm = RegionMap(0x40000)
        rm.add_region(Region(start=0x0000, end=0x1000,
                             region_type=RegionType.VECTOR,
                             source=RegionSource.JSON_DEFINITION,
                             label="vectors"))
        rm.add_region(Region(start=0x1000, end=0x8000,
                             region_type=RegionType.CODE,
                             source=RegionSource.LISTING_FILE,
                             label="main_code"))
        rm.add_region(Region(start=0x8000, end=0x8100,
                             region_type=RegionType.STRING_C,
                             source=RegionSource.AUTO_DETECTED,
                             metadata={"encoding": "ascii"}))

        d = rm.to_dict()
        rm2 = RegionMap.from_dict(d)

        assert rm2.rom_size == rm.rom_size
        assert rm2.region_count == rm.region_count

        for orig, restored in zip(rm.all_regions(), rm2.all_regions()):
            assert orig.start == restored.start
            assert orig.end == restored.end
            assert orig.region_type == restored.region_type
            assert orig.source == restored.source
            assert orig.label == restored.label
            assert orig.metadata == restored.metadata

    def test_from_dict_skips_malformed(self):
        data = {
            "rom_size": 0x40000,
            "regions": [
                {
                    "start": 0x1000,
                    "end": 0x2000,
                    "type": "CODE",
                    "source": "LISTING_FILE",
                },
                {
                    "start": 0x3000,
                    "end": 0x4000,
                    "type": "INVALID_TYPE",  # bad type
                    "source": "AUTO_DETECTED",
                },
                {
                    "start": 0x5000,
                    # missing "end" key
                    "type": "CODE",
                    "source": "AUTO_DETECTED",
                },
            ],
        }
        rm = RegionMap.from_dict(data)
        assert rm.region_count == 1  # only the valid one


# --- RegionSource priority ---

class TestRegionSourcePriority:
    """Tests for RegionSource priority ordering."""

    def test_priority_values_ordered(self):
        assert RegionSource.AUTO_DETECTED.value < RegionSource.PLUGIN.value
        assert RegionSource.PLUGIN.value < RegionSource.ANNOTATION.value
        assert RegionSource.ANNOTATION.value < RegionSource.JSON_DEFINITION.value
        assert RegionSource.JSON_DEFINITION.value < RegionSource.LISTING_FILE.value
        assert RegionSource.LISTING_FILE.value < RegionSource.USER_OVERRIDE.value

    def test_user_override_highest(self):
        assert RegionSource.USER_OVERRIDE.value == max(
            s.value for s in RegionSource
        )

    def test_auto_detected_lowest(self):
        assert RegionSource.AUTO_DETECTED.value == min(
            s.value for s in RegionSource
        )


# --- RegionType categories ---

class TestRegionType:
    """Tests for RegionType enum."""

    def test_all_types_exist(self):
        expected = {
            "UNKNOWN", "CODE", "DATA_BYTE", "DATA_WORD", "DATA_LONG",
            "DATA_DWORD", "STRING_ASCII", "STRING_HIGH", "STRING_PASCAL",
            "STRING_C", "TABLE_JUMP", "TABLE_DISPATCH", "TABLE_DATA",
            "POINTER", "POINTER_TABLE", "STRUCTURE", "FILL", "HEADER",
            "VECTOR",
        }
        actual = {t.name for t in RegionType}
        assert expected == actual

    def test_string_types(self):
        string_types = [RegionType.STRING_ASCII, RegionType.STRING_HIGH,
                        RegionType.STRING_PASCAL, RegionType.STRING_C]
        for st in string_types:
            assert st.name.startswith("STRING_")

    def test_table_types(self):
        table_types = [RegionType.TABLE_JUMP, RegionType.TABLE_DISPATCH,
                       RegionType.TABLE_DATA]
        for tt in table_types:
            assert tt.name.startswith("TABLE_")
