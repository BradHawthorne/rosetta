"""Integration tests for the full region classification pipeline.

Tests the end-to-end flow: create synthetic ROM data → pre-populate
from definitions → run DetectionEngine → verify correct classification.
"""

import pytest

from romiigs.core.detection_engine import DetectionEngine
from romiigs.core.region_loader import RegionLoader
from romiigs.core.region_map import Region, RegionMap, RegionSource, RegionType
from romiigs.core.region_storage import RegionStorage
from romiigs.core.rom_definitions import (
    BankDefinition, ComponentDef, EntryPointDef, RomDefinition,
    RomVariant, VectorsDef,
)
from romiigs.core.annotations import (
    ComponentSignature, InterruptVector, RomAnnotations,
)
from romiigs.core.structure_defs import KNOWN_STRUCTURES


# ---------------------------------------------------------------------------
# Helpers
# ---------------------------------------------------------------------------

def _make_bank_data() -> bytearray:
    """Create a 64KB bank of synthetic ROM data.

    Layout:
      $0000-$000F: 16 bytes of NOP ($EA) — code region
      $0010-$0012: RTS ($60) + 2 NOPs — code continuation
      $0013-$001F: fill with $FF — fill region
      $0020-$002B: ASCII "Hello World\\x00" — C string
      $002C-$00FF: fill $00 — fill
      $0100-$010F: 16 bytes of table-like data (8 words)
      $0110-$FFFF: fill $00
    """
    data = bytearray(0x10000)

    # Code: NOP sled + RTS
    for i in range(0x10):
        data[i] = 0xEA  # NOP
    data[0x10] = 0x60    # RTS
    data[0x11] = 0xEA    # NOP
    data[0x12] = 0xEA    # NOP

    # Fill region
    for i in range(0x13, 0x20):
        data[i] = 0xFF

    # ASCII string
    hello = b"Hello World\x00"
    data[0x20:0x20 + len(hello)] = hello

    # Table-like data: 8 words pointing into the bank
    for i in range(8):
        addr = 0x0000 + i * 2  # simple pattern
        data[0x100 + i * 2] = addr & 0xFF
        data[0x100 + i * 2 + 1] = (addr >> 8) & 0xFF

    return data


# ---------------------------------------------------------------------------
# Integration: Pre-populate + detect
# ---------------------------------------------------------------------------

class TestPrePopulateAndDetect:
    """Verify that pre-populated regions feed into the detection engine."""

    def test_definitions_seed_entry_points(self):
        """Pre-populated CODE regions from definitions become entry points."""
        data = _make_bank_data()
        base = 0xFF0000

        rm = RegionMap(len(data))
        loader = RegionLoader()

        # Simulate loading a ROM definition with a known component
        rom_def = RomDefinition(
            rom_id="TEST", rom_name="Test", description="",
            size_bytes=len(data), banks=["FF"], checksum_offset=0,
            components=[
                ComponentDef(
                    id="code_block", name="CodeBlock",
                    address=base, size=0x13,
                    entry_points=[
                        EntryPointDef(
                            address=base, name="ENTRY",
                            description="Main entry",
                        ),
                    ],
                ),
            ],
            vectors=VectorsDef(),
            signatures=[],
        )

        added = loader.load_from_rom_definition(rom_def, rm)
        assert added >= 2  # component body + entry point

        # Now run detection — entry points from the map should be used
        engine = DetectionEngine(
            rom_data=bytes(data),
            base_address=base,
            region_map=rm,
        )
        engine.run_all()

        # The CODE region should still exist
        r = rm.get_region_at(base)
        assert r is not None
        assert r.region_type == RegionType.CODE

    def test_annotations_seed_vectors(self):
        """Pre-populated VECTOR regions from annotations are preserved."""
        data = _make_bank_data()
        base = 0xFF0000

        rm = RegionMap(len(data))
        loader = RegionLoader()

        ann = RomAnnotations(
            interrupt_vectors=[
                InterruptVector(
                    address=base + 0xFFFC, name="RESET",
                    source="CPU", purpose="Reset vector",
                ),
            ],
        )
        added = loader.load_from_annotations(ann, rm)
        assert added == 1

        # Run detection
        engine = DetectionEngine(
            rom_data=bytes(data),
            base_address=base,
            region_map=rm,
        )
        engine.run_all()

        # Vector region should still be there (ANNOTATION priority > AUTO_DETECTED)
        vec = rm.get_region_at(base + 0xFFFC)
        assert vec is not None
        assert vec.region_type == RegionType.VECTOR

    def test_fill_detection_on_synthetic_bank(self):
        """Fill detector should find the $FF fill region."""
        data = _make_bank_data()
        base = 0xFF0000

        rm = RegionMap(len(data))
        engine = DetectionEngine(bytes(data), base, rm)
        engine.run_all()

        # The $FF fill at $0013-$001F should be detected (13 bytes)
        r = rm.get_region_at(base + 0x13)
        assert r is not None
        assert r.region_type == RegionType.FILL

    def test_string_detection_on_synthetic_bank(self):
        """String detector should find 'Hello World'."""
        data = _make_bank_data()
        base = 0xFF0000

        rm = RegionMap(len(data))
        engine = DetectionEngine(bytes(data), base, rm)
        engine.run_all()

        # "Hello World\0" at $0020 should be detected as string
        r = rm.get_region_at(base + 0x20)
        assert r is not None
        assert r.region_type in (
            RegionType.STRING_C, RegionType.STRING_ASCII,
        )

    def test_no_overlap_between_detected_regions(self):
        """Detected regions should not overlap in the final map."""
        data = _make_bank_data()
        base = 0xFF0000

        rm = RegionMap(len(data))
        engine = DetectionEngine(bytes(data), base, rm)
        engine.run_all()

        regions = rm.all_regions()
        for i in range(len(regions) - 1):
            r1 = regions[i]
            r2 = regions[i + 1]
            assert r1.end <= r2.start, (
                f"Overlap: {r1.region_type.name} [{r1.start:#x}..{r1.end:#x}) "
                f"and {r2.region_type.name} [{r2.start:#x}..{r2.end:#x})"
            )


# ---------------------------------------------------------------------------
# Integration: Round-trip persistence
# ---------------------------------------------------------------------------

class TestPersistenceRoundTrip:
    """Verify that detected regions survive a save→load cycle."""

    def test_detect_save_load_matches(self, tmp_path):
        data = _make_bank_data()
        base = 0xFF0000

        # Detect
        rm = RegionMap(len(data))
        engine = DetectionEngine(bytes(data), base, rm)
        engine.run_all()
        original_regions = rm.all_regions()

        # Save
        storage = RegionStorage(base_dir=tmp_path / "maps")
        storage.save("test_checksum", rm, rom_name="TestROM", rom_size=len(data))

        # Load
        loaded = storage.load("test_checksum")
        assert loaded is not None
        loaded_regions = loaded.all_regions()

        assert len(loaded_regions) == len(original_regions)
        for orig, rest in zip(original_regions, loaded_regions):
            assert rest.start == orig.start
            assert rest.end == orig.end
            assert rest.region_type == orig.region_type
            assert rest.source == orig.source


# ---------------------------------------------------------------------------
# Integration: User overrides survive re-detection
# ---------------------------------------------------------------------------

class TestUserOverrides:
    """USER_OVERRIDE regions must survive auto-detection re-runs."""

    def test_user_override_preserved_after_redetect(self):
        data = _make_bank_data()
        base = 0xFF0000

        rm = RegionMap(len(data))

        # Simulate a user marking bytes $0020-$002C as DATA_BYTE
        rm.add_region(Region(
            start=base + 0x20, end=base + 0x2C,
            region_type=RegionType.DATA_BYTE,
            source=RegionSource.USER_OVERRIDE,
            label="user_data",
        ))

        # Run auto-detection (string detector would normally claim this)
        engine = DetectionEngine(bytes(data), base, rm)
        engine.run_all()

        # User override should win
        r = rm.get_region_at(base + 0x20)
        assert r is not None
        assert r.source == RegionSource.USER_OVERRIDE
        assert r.region_type == RegionType.DATA_BYTE
        assert r.label == "user_data"

    def test_clear_auto_keeps_user(self):
        data = _make_bank_data()
        base = 0xFF0000

        rm = RegionMap(len(data))
        rm.add_region(Region(
            start=base, end=base + 0x10,
            region_type=RegionType.CODE,
            source=RegionSource.USER_OVERRIDE,
            label="my_code",
        ))

        # Detect first
        engine = DetectionEngine(bytes(data), base, rm)
        engine.run_all()

        total_before = len(rm.all_regions())

        # Clear auto-detected
        engine.clear_auto_detected()

        total_after = len(rm.all_regions())
        assert total_after < total_before

        # User region still present
        r = rm.get_region_at(base)
        assert r is not None
        assert r.source == RegionSource.USER_OVERRIDE


# ---------------------------------------------------------------------------
# Integration: Structure definitions
# ---------------------------------------------------------------------------

class TestStructureDefinitions:
    """Verify built-in structure definitions are valid."""

    def test_all_structures_validate(self):
        for name, s in KNOWN_STRUCTURES.items():
            errors = s.validate()
            assert errors == [], f"{name}: {errors}"

    def test_structure_field_lookup(self):
        td = KNOWN_STRUCTURES["ToolDispatchEntry"]
        assert td.get_field_at(0).name == "addr_low"
        assert td.get_field_at(2).name == "addr_high"
        assert td.get_field_at(3).name == "flags"


# ---------------------------------------------------------------------------
# RomVariant enum
# ---------------------------------------------------------------------------

class TestRomVariant:
    """Test the RomVariant enum."""

    def test_rom_variant_values(self):
        assert RomVariant.ROM_01.value == "rom01"
        assert RomVariant.ROM_03.value == "rom03"
        assert RomVariant.ROM_04_MARK_TWAIN.value == "rom04"
        assert RomVariant.ROM_05.value == "rom05"
        assert RomVariant.ROM_CUSTOM.value == "custom"

    def test_rom_variant_from_value(self):
        assert RomVariant("rom04") == RomVariant.ROM_04_MARK_TWAIN
        assert RomVariant("custom") == RomVariant.ROM_CUSTOM
