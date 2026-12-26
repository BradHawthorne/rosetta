"""Tests for ROM5 packed ROM support."""

import pytest
from romiigs.core.rom_file import (
    RomFile, RomType, BankId, Rom5Metadata, Rom5ToolEntry,
    ROM5_SIGNATURE,
)
from romiigs.core.rom_packer import RomPacker, PackedRomLayout, ToolTier
from romiigs.core.compression import CompressionType


class TestRom5Detection:
    """Tests for ROM5 type detection."""

    def test_detect_rom5_signature(self):
        """ROM5 signature is detected correctly."""
        # Create a minimal ROM5 structure
        rom_data = bytearray(128 * 1024)

        # Write ROM5 signature at start
        for i, b in enumerate(ROM5_SIGNATURE):
            rom_data[i] = b

        # Write some firmware at end (simple valid structure)
        # Just put reset vector pointing somewhere valid
        rom_data[-4] = 0x00  # Reset vector low
        rom_data[-3] = 0xE0  # Reset vector high

        rom = RomFile(data=rom_data)
        rom._detect_type()

        assert rom.rom_type == RomType.ROM05_LITE
        assert "ROM5" in rom.rom_name
        assert "Lite" in rom.rom_name

    def test_detect_rom5_256k(self):
        """256K ROM5 is detected correctly."""
        rom_data = bytearray(256 * 1024)

        for i, b in enumerate(ROM5_SIGNATURE):
            rom_data[i] = b

        rom = RomFile(data=rom_data)
        rom._detect_type()

        assert rom.rom_type == RomType.ROM05
        assert "ROM5" in rom.rom_name

    def test_no_signature_not_rom5(self):
        """ROM without signature is not detected as ROM5."""
        rom_data = bytearray(128 * 1024)
        rom_data[0:4] = b'\xFF\xFF\xFF\xFF'

        rom = RomFile(data=rom_data)
        rom._detect_type()

        assert rom.rom_type != RomType.ROM05
        assert rom.rom_type != RomType.ROM05_LITE

    def test_is_rom5_packed_method(self):
        """is_rom5_packed method works correctly."""
        rom_data = bytearray(128 * 1024)
        for i, b in enumerate(ROM5_SIGNATURE):
            rom_data[i] = b

        rom = RomFile(data=rom_data)
        rom._detect_type()

        assert rom.is_rom5_packed() is True

        # Non-ROM5
        rom2 = RomFile(data=bytearray(128 * 1024))
        rom2._detect_type()
        assert rom2.is_rom5_packed() is False


class TestRom5Metadata:
    """Tests for ROM5 metadata structures."""

    def test_rom5_tool_entry(self):
        """Rom5ToolEntry compression ratio calculation."""
        entry = Rom5ToolEntry(
            tool_number=0x02,
            blob_offset=0,
            compressed_size=4096,
            decompressed_size=8192,
            target_ram_address=0x010000
        )

        assert entry.compression_ratio == 0.5

    def test_rom5_tool_entry_uncompressed(self):
        """Rom5ToolEntry with same size (uncompressed)."""
        entry = Rom5ToolEntry(
            tool_number=0x01,
            blob_offset=0,
            compressed_size=1024,
            decompressed_size=1024,
            target_ram_address=0x010000
        )

        assert entry.compression_ratio == 1.0

    def test_rom5_tool_entry_zero_size(self):
        """Rom5ToolEntry handles zero decompressed size."""
        entry = Rom5ToolEntry(
            tool_number=0x01,
            blob_offset=0,
            compressed_size=0,
            decompressed_size=0,
            target_ram_address=0x010000
        )

        assert entry.compression_ratio == 1.0


class TestRom5MetadataParsing:
    """Tests for parsing ROM5 metadata from ROM data."""

    def test_parse_rom5_metadata_basic(self):
        """Basic ROM5 metadata parsing."""
        rom_data = bytearray(128 * 1024)

        # Write signature
        for i, b in enumerate(ROM5_SIGNATURE):
            rom_data[i] = b

        rom = RomFile(data=rom_data)
        rom._detect_type()
        rom._parse_rom5_metadata()

        assert rom.rom5_metadata is not None
        assert rom.rom5_metadata.dispatcher_size == 2048
        assert rom.rom5_metadata.decompressor_size == 512
        assert rom.rom5_metadata.firmware_offset == 128 * 1024 - 32 * 1024

    def test_parse_rom5_with_directory(self):
        """Parse ROM5 with tool directory."""
        packer = RomPacker()

        # Create a simple layout with one tier2 component
        components = [
            ("Memory Manager", 0xFE0000, 4096, bytes([0xAA] * 4096)),
        ]
        layout = packer.analyze_components(components, 128 * 1024)

        # Build the ROM
        firmware = bytes(32768)
        rom_data = bytearray(packer.build_packed_rom(layout, firmware))

        # Load and parse
        rom = RomFile(data=rom_data)
        rom._detect_type()
        rom._parse_rom5_metadata()

        assert rom.is_rom5_packed()
        assert rom.rom5_metadata is not None


class TestRom5Integration:
    """Integration tests for ROM5 with packer."""

    def test_build_and_load_rom5(self):
        """Build a ROM5 and verify it can be loaded."""
        packer = RomPacker()

        # Create components
        components = [
            ("Tool Locator", 0xFF0000, 1024, bytes(1024)),
            ("Memory Manager", 0xFE0000, 2048, bytes([0x55] * 2048)),
        ]

        layout = packer.analyze_components(components, 128 * 1024)
        firmware = bytes(32768)
        rom_data = packer.build_packed_rom(layout, firmware)

        # Load the built ROM
        rom = RomFile(data=bytearray(rom_data))
        rom._detect_type()

        assert rom.rom_type == RomType.ROM05_LITE
        assert rom.is_rom5_packed()

    def test_generate_definition_json(self):
        """Definition JSON generation produces valid structure."""
        packer = RomPacker()

        components = [
            ("Tool Locator", 0xFF0000, 1024, bytes(1024)),
        ]
        layout = packer.analyze_components(components, 128 * 1024)

        definition = packer.generate_definition_json(layout)

        assert definition["rom_id"] in ("ROM05", "ROM05_LITE")
        assert "ROM5" in definition["rom_name"]
        assert definition["size_bytes"] == 128 * 1024
        assert len(definition["components"]) >= 2  # At least dispatcher + decompressor
        assert len(definition["signatures"]) >= 1
        assert "rom5_metadata" in definition

    def test_definition_includes_tier_info(self):
        """Definition JSON includes tier metadata."""
        packer = RomPacker()

        components = [
            ("Tool Locator", 0xFF0000, 1024, bytes(1024)),
            ("Window Manager", 0xFD0000, 4096, bytes([0xAA] * 4096)),
        ]
        layout = packer.analyze_components(components, 128 * 1024)

        definition = packer.generate_definition_json(layout)
        metadata = definition["rom5_metadata"]

        assert "tier1_size" in metadata
        assert "tier2_compressed_size" in metadata
        assert "ram_required" in metadata
        assert metadata["tier1_count"] >= 1


class TestRom5BankParsing:
    """Tests for ROM5 bank parsing."""

    def test_rom5_128k_has_banks(self):
        """128K ROM5 still exposes bank structure."""
        rom_data = bytearray(128 * 1024)
        for i, b in enumerate(ROM5_SIGNATURE):
            rom_data[i] = b

        rom = RomFile(data=rom_data)
        rom._detect_type()
        rom._parse_banks()

        # 128K ROM should have FE and FF banks
        assert len(rom.banks) >= 1

    def test_rom5_256k_has_all_banks(self):
        """256K ROM5 has all four banks."""
        rom_data = bytearray(256 * 1024)
        for i, b in enumerate(ROM5_SIGNATURE):
            rom_data[i] = b

        rom = RomFile(data=rom_data)
        rom._detect_type()
        rom._parse_banks()

        # 256K ROM should have FC, FD, FE, FF banks
        assert BankId.FF in rom.banks
        assert BankId.FE in rom.banks
        assert BankId.FD in rom.banks
        assert BankId.FC in rom.banks


class TestRom5Extended:
    """Tests for ROM5 Extended (512KB) and Max (1MB) support."""

    def test_detect_rom5_extended(self):
        """512KB ROM5 is detected as Extended."""
        rom_data = bytearray(512 * 1024)
        for i, b in enumerate(ROM5_SIGNATURE):
            rom_data[i] = b

        rom = RomFile(data=rom_data)
        rom._detect_type()

        assert rom.rom_type == RomType.ROM05_EXTENDED
        assert "Extended" in rom.rom_name
        assert rom.is_rom5_packed()

    def test_detect_rom5_max(self):
        """1MB ROM5 is detected as Max."""
        rom_data = bytearray(1024 * 1024)
        for i, b in enumerate(ROM5_SIGNATURE):
            rom_data[i] = b

        rom = RomFile(data=rom_data)
        rom._detect_type()

        assert rom.rom_type == RomType.ROM05_MAX
        assert "Max" in rom.rom_name
        assert rom.is_rom5_packed()

    def test_packer_512k_no_compression(self):
        """512KB target should not require compression."""
        from romiigs.core.rom_packer import RomPacker

        packer = RomPacker()
        components = [
            ("Tool Locator", 0xFF0000, 1024, bytes(1024)),
            ("Memory Manager", 0xFE0000, 2048, bytes(2048)),
            ("Window Manager", 0xFD0000, 4096, bytes(4096)),
        ]

        layout = packer.analyze_components(components, 512 * 1024)

        # All should be tier 1 (uncompressed) with plenty of space
        assert len(layout.tier1_components) == 3
        assert len(layout.tier2_components) == 0
        assert layout.uses_bank_switching is True

    def test_packer_extended_banks(self):
        """Extended ROM should have bank info."""
        from romiigs.core.rom_packer import RomPacker

        packer = RomPacker()
        components = [
            ("Tool Locator", 0xFF0000, 1024, bytes(1024)),
        ]

        layout = packer.analyze_components(components, 512 * 1024)

        # Should have 8 banks (512KB / 64KB)
        assert len(layout.extended_banks) == 8
        assert layout.extended_banks[0].bank_index == 0
        assert layout.extended_banks[7].bank_index == 7

    def test_packer_1mb_banks(self):
        """1MB ROM should have 16 banks."""
        from romiigs.core.rom_packer import RomPacker

        packer = RomPacker()
        layout = packer.analyze_components([], 1024 * 1024)

        # Should have 16 banks (1MB / 64KB)
        assert len(layout.extended_banks) == 16

    def test_definition_extended_metadata(self):
        """Extended ROM definition includes bank switching info."""
        from romiigs.core.rom_packer import RomPacker

        packer = RomPacker()
        components = [
            ("Tool Locator", 0xFF0000, 1024, bytes(1024)),
        ]

        layout = packer.analyze_components(components, 512 * 1024)
        definition = packer.generate_definition_json(layout)

        assert definition["rom_id"] == "ROM05_EXTENDED"
        assert definition["rom5_metadata"]["uses_bank_switching"] is True
        assert len(definition["rom5_metadata"]["extended_banks"]) > 0

    def test_build_extended_rom_size(self):
        """Built extended ROM matches target size."""
        from romiigs.core.rom_packer import RomPacker

        packer = RomPacker()
        components = [
            ("Tool Locator", 0xFF0000, 1024, bytes(1024)),
        ]

        layout = packer.analyze_components(components, 512 * 1024)
        firmware = bytes(32768)
        rom = packer.build_packed_rom(layout, firmware)

        assert len(rom) == 512 * 1024

    def test_extended_metadata_parsed_on_load(self, tmp_path):
        """ROM05_EXTENDED (512KB) gets rom5_metadata populated, not left None.

        Regression: load() previously gated _parse_rom5_metadata on
        (ROM05, ROM05_LITE) only, so 512KB/1MB packed ROMs stayed None.
        """
        rom_data = bytearray(512 * 1024)
        for i, b in enumerate(ROM5_SIGNATURE):
            rom_data[i] = b
        path = tmp_path / "ext.rom"
        path.write_bytes(bytes(rom_data))

        rom = RomFile.load(path)

        assert rom.rom_type == RomType.ROM05_EXTENDED
        assert rom.rom5_metadata is not None

    def test_max_metadata_parsed_on_load(self, tmp_path):
        """ROM05_MAX (1MB) also gets rom5_metadata populated on load."""
        rom_data = bytearray(1024 * 1024)
        for i, b in enumerate(ROM5_SIGNATURE):
            rom_data[i] = b
        path = tmp_path / "max.rom"
        path.write_bytes(bytes(rom_data))

        rom = RomFile.load(path)

        assert rom.rom_type == RomType.ROM05_MAX
        assert rom.rom5_metadata is not None

    def test_extended_layout_gap_warns(self, caplog):
        """Bank-switched extended layout emits a loud not-fully-modeled warning."""
        import logging

        rom_data = bytearray(512 * 1024)
        for i, b in enumerate(ROM5_SIGNATURE):
            rom_data[i] = b

        rom = RomFile(data=rom_data)
        rom._detect_type()
        with caplog.at_level(logging.WARNING):
            rom._parse_rom5_metadata()

        assert any("bank-switched" in rec.message for rec in caplog.records)

    def test_layout_rom5_variant_property(self):
        """Layout correctly reports ROM5 variant."""
        from romiigs.core.rom_packer import PackedRomLayout

        layout_lite = PackedRomLayout(target_size=128 * 1024)
        assert layout_lite.rom5_variant == "ROM05_LITE"

        layout_std = PackedRomLayout(target_size=256 * 1024)
        assert layout_std.rom5_variant == "ROM05"

        layout_ext = PackedRomLayout(target_size=512 * 1024)
        assert layout_ext.rom5_variant == "ROM05_EXTENDED"

        layout_max = PackedRomLayout(target_size=1024 * 1024)
        assert layout_max.rom5_variant == "ROM05_MAX"
