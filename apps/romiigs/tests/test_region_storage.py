"""Tests for RegionStorage — JSON persistence of RegionMap objects."""

import json
import pytest
from pathlib import Path

from romiigs.core.region_map import Region, RegionMap, RegionSource, RegionType
from romiigs.core.region_storage import RegionStorage


# ---------------------------------------------------------------------------
# Fixtures
# ---------------------------------------------------------------------------

@pytest.fixture
def storage(tmp_path):
    """RegionStorage pointing at a temp directory."""
    return RegionStorage(base_dir=tmp_path / "region_maps")


@pytest.fixture
def sample_map():
    """A small RegionMap with a few regions."""
    rm = RegionMap(256)
    rm.add_region(Region(
        start=0, end=64,
        region_type=RegionType.CODE,
        source=RegionSource.AUTO_DETECTED,
        label="boot",
    ))
    rm.add_region(Region(
        start=64, end=128,
        region_type=RegionType.FILL,
        source=RegionSource.AUTO_DETECTED,
        metadata={"fill_byte": 0x00},
    ))
    rm.add_region(Region(
        start=128, end=200,
        region_type=RegionType.STRING_C,
        source=RegionSource.ANNOTATION,
        label="version_string",
        metadata={"text": "ROM v4"},
    ))
    return rm


CHECKSUM = "abc123def45678"


# ---------------------------------------------------------------------------
# Tests: save / load round-trip
# ---------------------------------------------------------------------------

class TestSaveLoad:
    """Save and reload region maps."""

    def test_save_creates_file(self, storage, sample_map):
        path = storage.save(CHECKSUM, sample_map, rom_name="Test ROM", rom_size=256)
        assert path.exists()
        assert path.name == f"{CHECKSUM}.json"

    def test_save_creates_directory(self, storage, sample_map):
        assert not storage.base_dir.exists()
        storage.save(CHECKSUM, sample_map)
        assert storage.base_dir.exists()

    def test_load_returns_none_when_missing(self, storage):
        assert storage.load("nonexistent") is None

    def test_round_trip_preserves_regions(self, storage, sample_map):
        storage.save(CHECKSUM, sample_map)
        loaded = storage.load(CHECKSUM)
        assert loaded is not None

        original = sample_map.all_regions()
        restored = loaded.all_regions()
        assert len(restored) == len(original)

        for orig, rest in zip(original, restored):
            assert rest.start == orig.start
            assert rest.end == orig.end
            assert rest.region_type == orig.region_type
            assert rest.source == orig.source
            assert rest.label == orig.label
            assert rest.metadata == orig.metadata

    def test_round_trip_preserves_rom_size(self, storage, sample_map):
        storage.save(CHECKSUM, sample_map)
        loaded = storage.load(CHECKSUM)
        assert loaded._rom_size == sample_map._rom_size

    def test_save_overwrites_existing(self, storage, sample_map):
        storage.save(CHECKSUM, sample_map, rom_name="v1")
        # Create a different map
        rm2 = RegionMap(512)
        rm2.add_region(Region(0, 512, RegionType.FILL, RegionSource.AUTO_DETECTED))
        storage.save(CHECKSUM, rm2, rom_name="v2")

        loaded = storage.load(CHECKSUM)
        assert loaded is not None
        assert loaded._rom_size == 512
        assert len(loaded.all_regions()) == 1

    def test_save_preserves_created_timestamp(self, storage, sample_map):
        storage.save(CHECKSUM, sample_map)
        meta1 = storage.load_metadata(CHECKSUM)
        created1 = meta1["created"]

        # Save again — created should not change
        rm2 = RegionMap(256)
        storage.save(CHECKSUM, rm2)
        meta2 = storage.load_metadata(CHECKSUM)
        assert meta2["created"] == created1
        assert meta2["modified"] >= created1


# ---------------------------------------------------------------------------
# Tests: JSON format correctness
# ---------------------------------------------------------------------------

class TestJsonFormat:
    """Verify the on-disk JSON structure."""

    def test_json_has_required_keys(self, storage, sample_map):
        path = storage.save(CHECKSUM, sample_map, rom_name="Test", rom_size=256)
        with open(path, "r", encoding="utf-8") as fh:
            data = json.load(fh)

        assert data["format_version"] == 1
        assert data["rom_checksum"] == CHECKSUM
        assert data["rom_name"] == "Test"
        assert data["rom_size"] == 256
        assert "created" in data
        assert "modified" in data
        assert "region_map" in data
        assert "regions" in data["region_map"]

    def test_json_is_pretty_printed(self, storage, sample_map):
        path = storage.save(CHECKSUM, sample_map)
        text = path.read_text(encoding="utf-8")
        # Pretty-printed JSON has newlines and indentation
        assert "\n" in text
        assert "  " in text

    def test_corrupt_json_returns_none(self, storage):
        storage.base_dir.mkdir(parents=True, exist_ok=True)
        bad_path = storage._path_for("bad_checksum")
        bad_path.write_text("NOT VALID JSON {{{", encoding="utf-8")
        assert storage.load("bad_checksum") is None

    def test_missing_region_map_key_returns_none(self, storage):
        storage.base_dir.mkdir(parents=True, exist_ok=True)
        path = storage._path_for("partial")
        path.write_text('{"format_version": 1}', encoding="utf-8")
        assert storage.load("partial") is None


# ---------------------------------------------------------------------------
# Tests: metadata queries
# ---------------------------------------------------------------------------

class TestMetadata:
    """Test load_metadata and has_saved_map."""

    def test_has_saved_map_false(self, storage):
        assert storage.has_saved_map("nope") is False

    def test_has_saved_map_true(self, storage, sample_map):
        storage.save(CHECKSUM, sample_map)
        assert storage.has_saved_map(CHECKSUM) is True

    def test_load_metadata_returns_none_when_missing(self, storage):
        assert storage.load_metadata("missing") is None

    def test_load_metadata_fields(self, storage, sample_map):
        storage.save(CHECKSUM, sample_map, rom_name="ROM 04", rom_size=262144)
        meta = storage.load_metadata(CHECKSUM)
        assert meta is not None
        assert meta["rom_checksum"] == CHECKSUM
        assert meta["rom_name"] == "ROM 04"
        assert meta["rom_size"] == 262144
        assert meta["format_version"] == 1
        assert meta["region_count"] == 3
        assert meta["created"] != ""
        assert meta["modified"] != ""


# ---------------------------------------------------------------------------
# Tests: list and delete
# ---------------------------------------------------------------------------

class TestListDelete:
    """Test list_saved and delete."""

    def test_list_empty(self, storage):
        assert storage.list_saved() == []

    def test_list_multiple(self, storage):
        rm1 = RegionMap(128)
        rm2 = RegionMap(256)
        rm1.add_region(Region(0, 10, RegionType.CODE, RegionSource.AUTO_DETECTED))
        rm2.add_region(Region(0, 20, RegionType.FILL, RegionSource.AUTO_DETECTED))

        storage.save("aaa111", rm1, rom_name="ROM A")
        storage.save("bbb222", rm2, rom_name="ROM B")

        saved = storage.list_saved()
        assert len(saved) == 2
        names = {s["rom_name"] for s in saved}
        assert names == {"ROM A", "ROM B"}

    def test_delete_existing(self, storage, sample_map):
        storage.save(CHECKSUM, sample_map)
        assert storage.has_saved_map(CHECKSUM)
        assert storage.delete(CHECKSUM) is True
        assert storage.has_saved_map(CHECKSUM) is False

    def test_delete_nonexistent(self, storage):
        assert storage.delete("nothing") is False

    def test_list_skips_corrupt_files(self, storage, sample_map):
        storage.save(CHECKSUM, sample_map, rom_name="Good")
        # Write a corrupt file alongside
        bad = storage._path_for("corrupt")
        storage.base_dir.mkdir(parents=True, exist_ok=True)
        bad.write_text("{bad json", encoding="utf-8")

        saved = storage.list_saved()
        assert len(saved) == 1
        assert saved[0]["rom_name"] == "Good"


# ---------------------------------------------------------------------------
# Tests: empty / edge cases
# ---------------------------------------------------------------------------

class TestEdgeCases:
    """Edge cases for persistence."""

    def test_empty_region_map(self, storage):
        rm = RegionMap(0)
        storage.save("empty", rm)
        loaded = storage.load("empty")
        assert loaded is not None
        assert len(loaded.all_regions()) == 0

    def test_large_metadata_values(self, storage):
        rm = RegionMap(1024)
        rm.add_region(Region(
            start=0, end=1024,
            region_type=RegionType.DATA_BYTE,
            source=RegionSource.USER_OVERRIDE,
            label="big_block",
            metadata={"notes": "x" * 5000},
        ))
        storage.save("big", rm)
        loaded = storage.load("big")
        assert loaded is not None
        r = loaded.all_regions()[0]
        assert len(r.metadata["notes"]) == 5000
