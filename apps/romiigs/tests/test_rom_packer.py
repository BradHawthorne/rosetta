"""Tests for ROM Packer module."""

import pytest
from romiigs.core.rom_packer import (
    ToolTier,
    ToolRequirement,
    TOOL_REQUIREMENTS,
    ComponentPlan,
    PackedRomLayout,
    PackerProgress,
    RomPacker,
)
from romiigs.core.compression import CompressionType


class TestToolRequirements:
    """Tests for tool requirements data."""

    def test_tool_locator_required_for_boot(self):
        """Tool Locator is required for boot."""
        req = TOOL_REQUIREMENTS.get(0x01)
        assert req is not None
        assert req.name == "Tool Locator"
        assert req.required_for_boot is True
        assert req.can_be_ram_based is False

    def test_memory_manager_depends_on_locator(self):
        """Memory Manager depends on Tool Locator."""
        req = TOOL_REQUIREMENTS.get(0x02)
        assert req is not None
        assert 0x01 in req.depends_on

    def test_quickdraw_depends_on_core(self):
        """QuickDraw depends on locator, memory, and misc."""
        req = TOOL_REQUIREMENTS.get(0x04)
        assert req is not None
        assert 0x01 in req.depends_on
        assert 0x02 in req.depends_on
        assert 0x03 in req.depends_on


class TestPackedRomLayout:
    """Tests for PackedRomLayout dataclass."""

    def test_total_rom_size(self):
        """Total ROM size calculation."""
        layout = PackedRomLayout(target_size=128 * 1024)
        layout.tier1_size = 50000
        layout.tier2_compressed_size = 30000

        expected = 50000 + 30000 + layout.dispatcher_size + layout.decompressor_size
        assert layout.total_rom_size == expected

    def test_fits_target(self):
        """fits_target property."""
        layout = PackedRomLayout(target_size=128 * 1024)
        layout.tier1_size = 50000
        layout.tier2_compressed_size = 30000

        assert layout.fits_target is True

        # Make it too large
        layout.tier1_size = 100000
        layout.tier2_compressed_size = 50000
        assert layout.fits_target is False

    def test_free_space(self):
        """free_space calculation."""
        layout = PackedRomLayout(target_size=128 * 1024)
        layout.tier1_size = 50000
        layout.tier2_compressed_size = 30000

        expected = layout.target_size - layout.total_rom_size
        assert layout.free_space == expected

    def test_ram_required(self):
        """RAM required equals tier2 decompressed size."""
        layout = PackedRomLayout(target_size=128 * 1024)
        layout.tier2_decompressed_size = 80000

        assert layout.ram_required == 80000


class TestRomPacker:
    """Tests for RomPacker class."""

    def test_analyze_empty_components(self):
        """Analyze with no components."""
        packer = RomPacker()
        layout = packer.analyze_components([], 128 * 1024)

        assert len(layout.tier1_components) == 0
        assert len(layout.tier2_components) == 0
        assert layout.fits_target is True

    def test_analyze_boot_tool(self):
        """Boot-required tools go to tier 1."""
        packer = RomPacker()

        # Create a component that matches Tool Locator
        components = [
            ("Tool Locator", 0xFF0000, 1024, bytes(1024)),
        ]
        layout = packer.analyze_components(components, 128 * 1024)

        assert len(layout.tier1_components) == 1
        assert layout.tier1_components[0].tier == ToolTier.TIER1_BOOT

    def test_analyze_non_boot_tool(self):
        """Non-boot tools go to tier 2 for 128K target."""
        packer = RomPacker()

        # Create a component that matches Print Manager (not boot required)
        components = [
            ("Print Manager", 0xFE0000, 4096, bytes(4096)),
        ]
        layout = packer.analyze_components(components, 128 * 1024)

        # Print Manager should be tier 3 (disk loaded) for 128K
        assert len(layout.tier3_components) == 1

    def test_analyze_compression(self):
        """Tier 2 components get compressed."""
        packer = RomPacker()

        # Repetitive data that compresses well
        data = bytes([0xAA] * 8192)
        components = [
            ("Window Manager", 0xFD0000, len(data), data),
        ]
        layout = packer.analyze_components(components, 128 * 1024)

        # Window Manager is not boot-required, should be tier 2
        if layout.tier2_components:
            plan = layout.tier2_components[0]
            assert plan.compression != CompressionType.NONE
            assert plan.compressed_size < plan.size

    def test_analyze_256k_target(self):
        """256K target keeps everything uncompressed."""
        packer = RomPacker()

        components = [
            ("Window Manager", 0xFD0000, 4096, bytes(4096)),
            ("Menu Manager", 0xFD1000, 2048, bytes(2048)),
        ]
        layout = packer.analyze_components(components, 256 * 1024)

        # Everything should be tier 1 for 256K
        assert len(layout.tier1_components) == 2
        assert len(layout.tier2_components) == 0

    def test_get_tool_number(self):
        """Tool number detection from name."""
        packer = RomPacker()

        assert packer._get_tool_number("Tool Locator", 0) == 0x01
        assert packer._get_tool_number("Memory Manager", 0) == 0x02
        assert packer._get_tool_number("QuickDraw II", 0) == 0x04
        assert packer._get_tool_number("Unknown Tool", 0) == 0

    def test_determine_tier_boot_required(self):
        """Boot-required tools return TIER1."""
        packer = RomPacker()

        assert packer._determine_tier(0x01, 128 * 1024) == ToolTier.TIER1_BOOT
        assert packer._determine_tier(0x02, 128 * 1024) == ToolTier.TIER1_BOOT
        assert packer._determine_tier(0x06, 128 * 1024) == ToolTier.TIER1_BOOT

    def test_determine_tier_disk_loaded(self):
        """Rarely-used tools go to tier 3."""
        packer = RomPacker()

        # Sound, Print, SANE go to disk
        assert packer._determine_tier(0x1A, 128 * 1024) == ToolTier.TIER3_DISK
        assert packer._determine_tier(0x13, 128 * 1024) == ToolTier.TIER3_DISK
        assert packer._determine_tier(0x0A, 128 * 1024) == ToolTier.TIER3_DISK

    def test_build_packed_rom_size(self):
        """Built ROM matches target size."""
        packer = RomPacker()

        components = [
            ("Tool Locator", 0xFF0000, 1024, bytes(1024)),
        ]
        layout = packer.analyze_components(components, 128 * 1024)
        firmware = bytes(32768)

        rom = packer.build_packed_rom(layout, firmware)

        assert len(rom) == 128 * 1024

    def test_build_packed_rom_fill(self):
        """ROM is filled with $FF (erased flash state)."""
        packer = RomPacker()

        layout = PackedRomLayout(target_size=128 * 1024)
        firmware = bytes(32768)

        rom = packer.build_packed_rom(layout, firmware)

        # Most of ROM should be $FF
        ff_count = sum(1 for b in rom if b == 0xFF)
        assert ff_count > len(rom) * 0.5  # At least 50% should be $FF

    def test_generate_report(self):
        """Report generation includes key sections."""
        packer = RomPacker()

        components = [
            ("Tool Locator", 0xFF0000, 1024, bytes(1024)),
            ("Window Manager", 0xFD0000, 4096, bytes(4096)),
        ]
        layout = packer.analyze_components(components, 128 * 1024)
        report = packer.generate_report(layout)

        assert "ROM5 PACKER ANALYSIS REPORT" in report
        assert "Target ROM Size:" in report
        assert "TIER 1" in report
        assert "RAM REQUIRED" in report

    def test_generate_build_script(self):
        """Build script generation includes header."""
        packer = RomPacker()

        layout = PackedRomLayout(target_size=128 * 1024)
        script = packer.generate_build_script(layout)

        assert "#!/bin/bash" in script
        assert "ROM5 Packed ROM Build Script" in script

    def test_progress_callback(self):
        """Progress callback is invoked during analysis."""
        packer = RomPacker()

        progress_calls = []

        def callback(progress):
            progress_calls.append(progress)

        packer.set_progress_callback(callback)

        components = [
            ("Tool Locator", 0xFF0000, 1024, bytes(1024)),
        ]
        packer.analyze_components(components, 128 * 1024)

        assert len(progress_calls) > 0
        assert progress_calls[-1].phase == "Complete"

    def test_count_dependents(self):
        """Dependent counting works correctly."""
        packer = RomPacker()

        # Tool Locator (0x01) is depended on by many tools
        count = packer._count_dependents("Tool Locator")
        assert count > 5

        # Unknown tool has no dependents
        count = packer._count_dependents("Unknown Widget")
        assert count == 0


class TestComponentPlan:
    """Tests for ComponentPlan dataclass."""

    def test_basic_creation(self):
        """Basic component plan creation."""
        plan = ComponentPlan(
            name="Test Tool",
            address=0xFF0000,
            size=4096,
            tier=ToolTier.TIER1_BOOT,
            compression=CompressionType.NONE,
        )

        assert plan.name == "Test Tool"
        assert plan.address == 0xFF0000
        assert plan.size == 4096
        assert plan.tier == ToolTier.TIER1_BOOT

    def test_compressed_plan(self):
        """Compressed component plan."""
        plan = ComponentPlan(
            name="Compressed Tool",
            address=0xFE0000,
            size=8192,
            tier=ToolTier.TIER2_COMPRESSED,
            compression=CompressionType.LZ4,
            compressed_size=4096,
        )

        assert plan.tier == ToolTier.TIER2_COMPRESSED
        assert plan.compressed_size < plan.size


class TestPackerProgress:
    """Tests for PackerProgress dataclass."""

    def test_progress_fields(self):
        """Progress has expected fields."""
        progress = PackerProgress(
            phase="Analyzing",
            current=5,
            total=10,
            message="Processing Tool Locator..."
        )

        assert progress.phase == "Analyzing"
        assert progress.current == 5
        assert progress.total == 10
        assert "Tool Locator" in progress.message


class TestDefinitionGeneration:
    """Tests for ROM definition JSON generation."""

    def test_generate_definition_basic(self):
        """Basic definition JSON generation."""
        packer = RomPacker()

        components = [
            ("Tool Locator", 0xFF0000, 1024, bytes(1024)),
        ]
        layout = packer.analyze_components(components, 128 * 1024)
        definition = packer.generate_definition_json(layout)

        assert "rom_id" in definition
        assert "rom_name" in definition
        assert "components" in definition
        assert "signatures" in definition
        assert definition["rom_id"] in ("ROM05", "ROM05_LITE")

    def test_definition_has_dispatcher_component(self):
        """Definition includes dispatcher component."""
        packer = RomPacker()
        layout = PackedRomLayout(target_size=128 * 1024)

        definition = packer.generate_definition_json(layout)

        dispatcher = next(
            (c for c in definition["components"] if "Dispatcher" in c["name"]),
            None
        )
        assert dispatcher is not None
        assert dispatcher["size"] == layout.dispatcher_size

    def test_definition_has_decompressor_component(self):
        """Definition includes decompressor component."""
        packer = RomPacker()
        layout = PackedRomLayout(target_size=128 * 1024)

        definition = packer.generate_definition_json(layout)

        decompressor = next(
            (c for c in definition["components"] if "Decompressor" in c["name"]),
            None
        )
        assert decompressor is not None

    def test_definition_metadata_includes_sizes(self):
        """Definition metadata includes all size info."""
        packer = RomPacker()

        components = [
            ("Tool Locator", 0xFF0000, 1024, bytes(1024)),
            ("Window Manager", 0xFD0000, 4096, bytes([0xAA] * 4096)),
        ]
        layout = packer.analyze_components(components, 128 * 1024)
        definition = packer.generate_definition_json(layout)

        metadata = definition["rom5_metadata"]
        assert "dispatcher_size" in metadata
        assert "decompressor_size" in metadata
        assert "tier1_size" in metadata
        assert "tier2_compressed_size" in metadata
        assert "ram_required" in metadata

    def test_definition_signature_correct(self):
        """Definition has correct ROM5 signature."""
        packer = RomPacker()
        layout = PackedRomLayout(target_size=128 * 1024)

        definition = packer.generate_definition_json(layout)

        assert len(definition["signatures"]) >= 1
        sig = definition["signatures"][0]
        assert sig["offset"] == "0x000000"
        assert "ROM5" in sig["name"]


# ---------------------------------------------------------------------------
# Phase 2 steps 4/5: real 65816 codegen + algo-tagged blob directory
# ---------------------------------------------------------------------------

from romiigs.core.rom_packer import (
    ASM_TEMPLATE_DIR,
    ALGO_NONE, ALGO_RLE, ALGO_LZ4,
    COMPRESSION_ALGO_BYTE,
    RAM_BANK_E1_BASE,
    _DISPATCHER_FALLBACK, _DECOMPRESSOR_FALLBACK, _BANK_SWITCH_FALLBACK,
)
from romiigs.core.rom_file import RomFile, ROM5_SIGNATURE


def _build_runner_or_none():
    """A BuildRunner if asmiigs+linkiigs are present, else None (forces the
    deterministic pre-assembled fallback codegen path)."""
    try:
        from romiigs.toolchain.build_runner import BuildRunner
        br = BuildRunner()
        avail = br.check_tools_available()
        return br if avail.get("asmiigs") and avail.get("linkiigs") else None
    except Exception:
        return None


class TestCodegenStructural:
    """Structural invariants for the real codegen (assemble or fallback)."""

    def test_asm_templates_exist(self):
        for name in ("dispatcher", "decompressor", "bankswitch"):
            assert (ASM_TEMPLATE_DIR / f"{name}.s").exists(), name

    def test_dispatcher_fallback_starts_with_signature(self):
        # The captured fallback MUST preserve detection at offset 0.
        assert _DISPATCHER_FALLBACK[:len(ROM5_SIGNATURE)] == ROM5_SIGNATURE

    @pytest.mark.parametrize("force_fallback", [True, False])
    def test_dispatcher_signature_and_size(self, force_fallback):
        br = None if force_fallback else _build_runner_or_none()
        packer = RomPacker(build_runner=br)
        layout = PackedRomLayout(target_size=128 * 1024)
        disp = packer._generate_dispatcher(layout)
        assert len(disp) == layout.dispatcher_size
        assert disp[:len(ROM5_SIGNATURE)] == ROM5_SIGNATURE

    @pytest.mark.parametrize("force_fallback", [True, False])
    def test_decompressor_size_and_real_code(self, force_fallback):
        br = None if force_fallback else _build_runner_or_none()
        packer = RomPacker(build_runner=br)
        dec = packer._generate_decompressor()
        assert len(dec) == RomPacker.DECOMPRESSOR_SIZE
        # Must contain real instruction bytes, not be pure $EA padding.
        assert sum(1 for b in dec if b != 0xEA) > 50

    def test_bank_switch_writes_register(self):
        # The extended bank switch must WRITE $C0B0 (STA long = 8F B0 C0),
        # correcting the old stub that READ it (AD B0 C0).
        packer = RomPacker(build_runner=_build_runner_or_none())
        layout = packer.analyze_components(
            [("Tool Locator", 0xFF0000, 1024, bytes(1024))], 512 * 1024
        )
        bs = packer._generate_bank_switch_code(layout)
        assert len(bs) == layout.bank_switch_size
        assert b"\x8f\xb0\xc0" in bytes(bs)      # STA $00C0B0 (write)
        assert b"\xad\xb0\xc0" not in bytes(bs)  # not LDA $C0B0 (old wrong read)

    def test_bank_switch_empty_without_switching(self):
        packer = RomPacker()
        layout = PackedRomLayout(target_size=128 * 1024)  # no bank switching
        assert packer._generate_bank_switch_code(layout) == b""


class TestBlobDirectoryAlgo:
    """The blob directory carries a per-entry compression-algo byte (13B/entry)
    and a real bank-$E1 RAM address; it survives a build -> reparse round-trip."""

    def test_compression_algo_byte_map(self):
        assert COMPRESSION_ALGO_BYTE[CompressionType.NONE] == ALGO_NONE
        assert COMPRESSION_ALGO_BYTE[CompressionType.RLE] == ALGO_RLE
        assert COMPRESSION_ALGO_BYTE[CompressionType.LZ4] == ALGO_LZ4

    def test_directory_entry_is_13_bytes(self):
        packer = RomPacker()
        # One tier-2 component -> count(2) + 1*13 = 15 bytes.
        data = bytes([0xAA] * 8192)
        comps = [("Window Manager", 0xFD0000, len(data), data)]
        layout = packer.analyze_components(comps, 128 * 1024)
        assert len(layout.tier2_components) == 1
        directory = packer._generate_blob_directory(layout, 0)
        assert len(directory) == 2 + 13

    @pytest.mark.parametrize("force_fallback", [True, False])
    def test_build_then_reparse_directory(self, force_fallback):
        br = None if force_fallback else _build_runner_or_none()
        packer = RomPacker(build_runner=br)

        # Two distinct tier-2 blobs so two directory entries appear.
        run_data = bytes([0x55] * 6000)
        varied_data = bytes(range(256)) * 8
        comps = [
            ("Tool Locator", 0xFF0000, 1024, bytes(1024)),  # tier1
            ("Window Manager", 0xFD0000, len(varied_data), varied_data),
            ("Menu Manager", 0xFD2000, len(run_data), run_data),
        ]
        layout = packer.analyze_components(comps, 128 * 1024)
        assert len(layout.tier2_components) == 2

        # What algo did the packer actually pick for each tool? (compress_best
        # may choose either format; the test asserts faithful ROUND-TRIP of
        # whatever was chosen, not a specific algorithm.)
        built_algos = {
            packer._get_tool_number(p.name, p.address):
                COMPRESSION_ALGO_BYTE[p.compression]
            for p in layout.tier2_components
        }

        rom = packer.build_packed_rom(layout, bytes(32768))
        assert len(rom) == 128 * 1024
        assert rom[:len(ROM5_SIGNATURE)] == ROM5_SIGNATURE

        rf = RomFile(data=bytearray(rom))
        rf._detect_type()
        rf._parse_banks()
        rf._parse_rom5_metadata()

        md = rf.rom5_metadata
        assert md is not None
        # Both tier-2 tools round-trip through the directory.
        assert len(md.tool_entries) == 2
        parsed_algos = {e.tool_number: e.compression_algo for e in md.tool_entries}
        # The algo byte written by the packer reparses identically.
        assert parsed_algos == built_algos
        # At least one real compression algo (RLE or LZ4) is in play.
        assert any(a in (ALGO_RLE, ALGO_LZ4) for a in parsed_algos.values())
        # RAM homes come from the bank-$E1 map, not the old hardcoded 0x010000.
        for e in md.tool_entries:
            assert e.target_ram_address >= RAM_BANK_E1_BASE
            assert (e.target_ram_address >> 16) == 0xE1

    def test_ram_addresses_no_longer_hardcoded_bank01(self):
        packer = RomPacker()
        data = bytes([0xAA] * 8192)
        comps = [("Window Manager", 0xFD0000, len(data), data)]
        layout = packer.analyze_components(comps, 128 * 1024)
        directory = packer._generate_blob_directory(layout, 0)
        # First entry's ram_addr is at directory offset 2+8..2+12.
        ram = int.from_bytes(directory[10:14], "little")
        assert ram == RAM_BANK_E1_BASE
        assert ram != 0x010000  # the old bank-$01 placeholder is gone


class TestCompressionFormatParity:
    """The Python compression oracle (which the 65816 decompressor.s mirrors)
    round-trips both forced formats; pins the byte formats the asm depends on."""

    def test_forced_rle_roundtrip(self):
        from romiigs.core.compression import RLECompressor
        orig = bytes([0x55] * 500) + bytes(range(50)) + bytes([0x00] * 200)
        assert RLECompressor.decompress(RLECompressor.compress(orig)) == orig

    def test_forced_lz4_roundtrip(self):
        from romiigs.core.compression import LZ4Compressor
        orig = bytes(range(64)) * 30
        assert LZ4Compressor.decompress(LZ4Compressor.compress(orig)) == orig
