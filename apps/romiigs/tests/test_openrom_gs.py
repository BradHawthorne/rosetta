"""Unit tests for OpenROM-GS integration module."""

import json
import pytest
import tempfile
from pathlib import Path
from unittest.mock import patch, MagicMock

from romiigs.core.openrom_gs import (
    ChipType, ChipSetType,
    ChipConfig, ChipSetConfig, OpenRomConfig, ExportResult,
    OpenRomExporter, OpenRomGsProject, find_openrom_gs_project,
)
from romiigs.core.rom_file import RomType, ROM_128K, ROM_256K, ROM_512K, ROM_1M


class TestChipType:
    """Tests for ChipType enum."""

    def test_chip_27c010_size(self):
        """Verify 27C010 is 128KB."""
        assert ChipType.CHIP_27C010.size_bytes == ROM_128K
        assert ChipType.CHIP_27C010.size_bytes == 128 * 1024

    def test_chip_27c020_size(self):
        """Verify 27C020 is 256KB."""
        assert ChipType.CHIP_27C020.size_bytes == ROM_256K
        assert ChipType.CHIP_27C020.size_bytes == 256 * 1024

    def test_chip_27c040_size(self):
        """Verify 27C040 is 512KB."""
        assert ChipType.CHIP_27C040.size_bytes == ROM_512K
        assert ChipType.CHIP_27C040.size_bytes == 512 * 1024

    def test_chip_27c080_size(self):
        """Verify 27C080 is 1MB."""
        assert ChipType.CHIP_27C080.size_bytes == ROM_1M
        assert ChipType.CHIP_27C080.size_bytes == 1024 * 1024

    def test_all_chips_32_pin(self):
        """Verify all chips are 32-pin."""
        for chip in ChipType:
            assert chip.pins == 32

    def test_for_size_small(self):
        """Verify for_size returns 27C010 for small ROMs."""
        assert ChipType.for_size(1024) == ChipType.CHIP_27C010
        assert ChipType.for_size(ROM_128K) == ChipType.CHIP_27C010

    def test_for_size_256k(self):
        """Verify for_size returns 27C020 for 256KB ROMs."""
        assert ChipType.for_size(ROM_128K + 1) == ChipType.CHIP_27C020
        assert ChipType.for_size(ROM_256K) == ChipType.CHIP_27C020

    def test_for_size_512k(self):
        """Verify for_size returns 27C040 for 512KB ROMs."""
        assert ChipType.for_size(ROM_256K + 1) == ChipType.CHIP_27C040
        assert ChipType.for_size(ROM_512K) == ChipType.CHIP_27C040

    def test_for_size_1m(self):
        """Verify for_size returns 27C080 for 1MB ROMs."""
        assert ChipType.for_size(ROM_512K + 1) == ChipType.CHIP_27C080
        assert ChipType.for_size(ROM_1M) == ChipType.CHIP_27C080

    def test_chip_values(self):
        """Verify chip type string values."""
        assert ChipType.CHIP_27C010.value == "27C010"
        assert ChipType.CHIP_27C020.value == "27C020"
        assert ChipType.CHIP_27C040.value == "27C040"
        assert ChipType.CHIP_27C080.value == "27C080"


class TestChipSetType:
    """Tests for ChipSetType enum."""

    def test_values(self):
        """Verify chip set type values."""
        assert ChipSetType.SINGLE.value == "single"
        assert ChipSetType.BANKED.value == "banked"
        assert ChipSetType.MULTI.value == "multi"


class TestChipConfig:
    """Tests for ChipConfig dataclass."""

    def test_basic_to_dict(self):
        """Verify basic ChipConfig serialization."""
        config = ChipConfig(
            chip_type=ChipType.CHIP_27C010,
            file="test.bin",
        )
        result = config.to_dict()

        assert result["type"] == "27C010"
        assert result["file"] == "test.bin"
        assert "description" not in result
        assert "label" not in result

    def test_full_to_dict(self):
        """Verify full ChipConfig serialization."""
        config = ChipConfig(
            chip_type=ChipType.CHIP_27C020,
            file="custom.bin",
            description="Custom ROM image",
            label="Custom",
        )
        result = config.to_dict()

        assert result["type"] == "27C020"
        assert result["file"] == "custom.bin"
        assert result["description"] == "Custom ROM image"
        assert result["label"] == "Custom"


class TestChipSetConfig:
    """Tests for ChipSetConfig dataclass."""

    def test_basic_to_dict(self):
        """Verify basic ChipSetConfig serialization."""
        chip = ChipConfig(ChipType.CHIP_27C010, "test.bin")
        config = ChipSetConfig(chips=[chip])
        result = config.to_dict()

        assert result["type"] == "single"
        assert len(result["chips"]) == 1
        assert "description" not in result
        assert "firmware_overrides" not in result

    def test_banked_to_dict(self):
        """Verify banked ChipSetConfig serialization."""
        chips = [
            ChipConfig(ChipType.CHIP_27C010, "rom1.bin"),
            ChipConfig(ChipType.CHIP_27C010, "rom2.bin"),
        ]
        config = ChipSetConfig(
            chips=chips,
            set_type=ChipSetType.BANKED,
            description="Banked ROMs",
        )
        result = config.to_dict()

        assert result["type"] == "banked"
        assert len(result["chips"]) == 2
        assert result["description"] == "Banked ROMs"

    def test_with_firmware_overrides(self):
        """Verify firmware overrides are included."""
        chip = ChipConfig(ChipType.CHIP_27C010, "test.bin")
        config = ChipSetConfig(
            chips=[chip],
            firmware_overrides={"boot_delay": 100},
        )
        result = config.to_dict()

        assert result["firmware_overrides"] == {"boot_delay": 100}


class TestOpenRomConfig:
    """Tests for OpenRomConfig dataclass."""

    def test_basic_to_dict(self):
        """Verify basic OpenRomConfig serialization."""
        chip = ChipConfig(ChipType.CHIP_27C010, "test.bin")
        chip_set = ChipSetConfig(chips=[chip])
        config = OpenRomConfig(
            name="Test ROM",
            description="Test description",
            chip_sets=[chip_set],
        )
        result = config.to_dict()

        assert result["$schema"] == "schema.json"
        assert result["version"] == 1
        assert result["name"] == "Test ROM"
        assert result["description"] == "Test description"
        assert "categories" in result
        assert len(result["chip_sets"]) == 1

    def test_full_to_dict(self):
        """Verify full OpenRomConfig serialization."""
        chip = ChipConfig(ChipType.CHIP_27C020, "custom.bin")
        chip_set = ChipSetConfig(chips=[chip])
        config = OpenRomConfig(
            name="Custom ROM",
            description="Custom description",
            chip_sets=[chip_set],
            categories=["custom", "test"],
            detail="Detailed info",
            notes="Important notes",
            version=2,
        )
        result = config.to_dict()

        assert result["version"] == 2
        assert result["categories"] == ["custom", "test"]
        assert result["detail"] == "Detailed info"
        assert result["notes"] == "Important notes"

    def test_to_json(self):
        """Verify JSON serialization."""
        chip = ChipConfig(ChipType.CHIP_27C010, "test.bin")
        chip_set = ChipSetConfig(chips=[chip])
        config = OpenRomConfig(
            name="Test",
            description="Test",
            chip_sets=[chip_set],
        )
        json_str = config.to_json()

        # Should be valid JSON
        parsed = json.loads(json_str)
        assert parsed["name"] == "Test"

    def test_save(self, tmp_path):
        """Verify config file saving."""
        chip = ChipConfig(ChipType.CHIP_27C010, "test.bin")
        chip_set = ChipSetConfig(chips=[chip])
        config = OpenRomConfig(
            name="Save Test",
            description="Testing save",
            chip_sets=[chip_set],
        )

        config_path = tmp_path / "test.json"
        config.save(config_path)

        assert config_path.exists()
        content = json.loads(config_path.read_text())
        assert content["name"] == "Save Test"

    def test_default_categories(self):
        """Verify default categories."""
        config = OpenRomConfig(name="Test", description="Test")
        assert "computer" in config.categories
        assert "firmware" in config.categories
        assert "apple" in config.categories
        assert "iigs" in config.categories


class TestExportResult:
    """Tests for ExportResult dataclass."""

    def test_success_result(self):
        """Verify successful export result."""
        result = ExportResult(
            success=True,
            rom_path=Path("/test/rom.bin"),
            config_path=Path("/test/config.json"),
            chip_type=ChipType.CHIP_27C010,
            size=ROM_128K,
            checksum="abc123",
        )
        assert result.success is True
        assert result.error == ""

    def test_failure_result(self):
        """Verify failed export result."""
        result = ExportResult(
            success=False,
            rom_path=Path(),
            error="Test error",
        )
        assert result.success is False
        assert result.error == "Test error"


class TestOpenRomExporter:
    """Tests for OpenRomExporter class."""

    @pytest.fixture
    def exporter(self, tmp_path):
        """Create an exporter with temp directory."""
        return OpenRomExporter(output_dir=tmp_path)

    def test_init_creates_directory(self, tmp_path):
        """Verify exporter creates output directory."""
        output_dir = tmp_path / "openrom"
        assert not output_dir.exists()

        exporter = OpenRomExporter(output_dir=output_dir)

        assert output_dir.exists()
        assert exporter.output_dir == output_dir

    def test_init_default_directory(self):
        """Verify default output directory path."""
        exporter = OpenRomExporter()
        assert "openrom-gs" in str(exporter.output_dir)

    def test_export_rom_small(self, exporter, tmp_path):
        """Verify exporting small ROM pads to 128KB."""
        data = bytes([0xAA, 0xBB, 0xCC])
        result = exporter.export_rom(data, "test", generate_config=False)

        assert result.success is True
        assert result.chip_type == ChipType.CHIP_27C010
        assert result.size == ROM_128K

        # Verify file was written and padded
        rom_data = result.rom_path.read_bytes()
        assert len(rom_data) == ROM_128K
        assert rom_data[:3] == bytes([0xAA, 0xBB, 0xCC])
        assert rom_data[3] == 0xFF  # Padding

    def test_export_rom_256k(self, exporter, tmp_path):
        """Verify exporting 256KB ROM uses 27C020."""
        data = bytes(ROM_256K)
        result = exporter.export_rom(data, "test256", generate_config=False)

        assert result.success is True
        assert result.chip_type == ChipType.CHIP_27C020
        assert result.size == ROM_256K

    def test_export_rom_with_config(self, exporter, tmp_path):
        """Verify config generation on export."""
        data = bytes(ROM_128K)
        result = exporter.export_rom(
            data, "with_config",
            description="Test config",
            generate_config=True,
        )

        assert result.success is True
        assert result.config_path is not None
        assert result.config_path.exists()

        # Verify config content
        config = json.loads(result.config_path.read_text())
        assert config["name"] == "with_config"

    def test_export_rom_checksum(self, exporter, tmp_path):
        """Verify checksum is generated."""
        data = bytes([0x12, 0x34, 0x56, 0x78])
        result = exporter.export_rom(data, "checksum", generate_config=False)

        assert result.success is True
        assert len(result.checksum) == 32  # MD5 hex digest

    def test_export_rom_too_large(self, exporter, tmp_path):
        """Verify error for oversized ROM."""
        data = bytes(ROM_1M + 1)  # Just over 1MB
        result = exporter.export_rom(data, "toolarge", generate_config=False)

        assert result.success is False
        assert "exceeds" in result.error.lower()

    def test_create_banked_config(self, exporter):
        """Verify banked ROM configuration creation."""
        roms = [
            ("rom1.bin", "ROM 1", ChipType.CHIP_27C010),
            ("rom2.bin", "ROM 2", ChipType.CHIP_27C010),
        ]
        config = exporter.create_banked_config(
            name="Banked Test",
            roms=roms,
            description="Test banked config",
        )

        assert config.name == "Banked Test"
        assert len(config.chip_sets) == 1
        assert config.chip_sets[0].set_type == ChipSetType.BANKED
        assert len(config.chip_sets[0].chips) == 2
        assert "banked" in config.categories

    def test_get_make_command_without_path(self, exporter):
        """Verify make command without OpenROM-GS path."""
        # Ensure no path is set
        OpenRomExporter._openrom_gs_path = None
        cmd = exporter.get_make_command(Path("/test/config.json"))

        assert "MCU=rp2350b" in cmd
        assert "HW_REV=iigs-32-a" in cmd
        assert "ROM_CONFIG=" in cmd
        assert "make" in cmd

    def test_get_make_command_with_path(self, exporter, tmp_path):
        """Verify make command with OpenROM-GS path."""
        openrom_path = tmp_path / "openrom-gs"
        OpenRomExporter.set_openrom_gs_path(openrom_path)
        cmd = exporter.get_make_command(Path("/test/config.json"))

        assert "cd" in cmd
        assert "make" in cmd

        # Clean up
        OpenRomExporter._openrom_gs_path = None

    def test_get_make_command_custom_params(self, exporter):
        """Verify make command with custom parameters."""
        cmd = exporter.get_make_command(
            Path("/test.json"),
            hw_rev="custom-hw",
            mcu="rp2040",
        )

        assert "MCU=rp2040" in cmd
        assert "HW_REV=custom-hw" in cmd

    def test_set_get_openrom_gs_path(self):
        """Verify path getter/setter."""
        # Ensure clean state
        OpenRomExporter._openrom_gs_path = None
        assert OpenRomExporter.get_openrom_gs_path() is None

        test_path = Path("/test/path")
        OpenRomExporter.set_openrom_gs_path(test_path)
        assert OpenRomExporter.get_openrom_gs_path() == test_path

        # Clean up
        OpenRomExporter._openrom_gs_path = None

    def test_copy_to_openrom_gs_no_path(self, exporter, tmp_path):
        """Verify copy fails without OpenROM-GS path."""
        # Ensure no path is set
        OpenRomExporter._openrom_gs_path = None

        rom_path = tmp_path / "test.bin"
        rom_path.write_bytes(b"test")

        result = exporter.copy_to_openrom_gs(rom_path)
        assert result is False

    def test_copy_to_openrom_gs(self, exporter, tmp_path):
        """Verify copy to OpenROM-GS project."""
        # Set up mock OpenROM-GS directory
        openrom_dir = tmp_path / "openrom-gs"
        OpenRomExporter.set_openrom_gs_path(openrom_dir)

        # Create source files
        rom_path = tmp_path / "test.bin"
        rom_path.write_bytes(b"test rom data")
        config_path = tmp_path / "test.json"
        config_path.write_text('{"test": true}')

        result = exporter.copy_to_openrom_gs(rom_path, config_path)

        assert result is True
        assert (openrom_dir / "images" / "user" / "test.bin").exists()
        assert (openrom_dir / "openrom-config" / "test.json").exists()

        # Clean up
        OpenRomExporter._openrom_gs_path = None


class TestOpenRomGsProject:
    """Tests for OpenRomGsProject class."""

    def test_detect_not_directory(self, tmp_path):
        """Verify detect returns None for non-directory."""
        file_path = tmp_path / "file.txt"
        file_path.write_text("test")

        assert OpenRomGsProject.detect(file_path) is None

    def test_detect_no_makefile(self, tmp_path):
        """Verify detect returns None without Makefile."""
        project_dir = tmp_path / "project"
        project_dir.mkdir()

        assert OpenRomGsProject.detect(project_dir) is None

    def test_detect_wrong_project(self, tmp_path):
        """Verify detect returns None for non-OpenROM-GS project."""
        project_dir = tmp_path / "other"
        project_dir.mkdir()
        (project_dir / "Makefile").write_text("all: test")

        assert OpenRomGsProject.detect(project_dir) is None

    def test_detect_valid_project(self, tmp_path):
        """Verify detect finds valid OpenROM-GS project."""
        project_dir = tmp_path / "openrom-gs"
        project_dir.mkdir()
        (project_dir / "Makefile").write_text("# OpenROM-GS\nall: build")

        project = OpenRomGsProject.detect(project_dir)

        assert project is not None
        assert project.path == project_dir
        assert project.has_rust_toolchain is False

    def test_detect_with_rust(self, tmp_path):
        """Verify detect finds Rust toolchain."""
        project_dir = tmp_path / "openrom-gs"
        project_dir.mkdir()
        (project_dir / "Makefile").write_text("# OpenROM-GS\n")

        rust_dir = project_dir / "rust"
        rust_dir.mkdir()
        (rust_dir / "Cargo.toml").write_text("[package]")

        project = OpenRomGsProject.detect(project_dir)

        assert project is not None
        assert project.has_rust_toolchain is True

    def test_detect_with_32pin_support(self, tmp_path):
        """Verify detect finds 32-pin support."""
        project_dir = tmp_path / "openrom-gs"
        project_dir.mkdir()
        (project_dir / "Makefile").write_text("# OpenROM-GS\n")

        rust_dir = project_dir / "rust"
        rust_dir.mkdir()
        (rust_dir / "Cargo.toml").write_text("[package]")

        config_dir = rust_dir / "config" / "json" / "user"
        config_dir.mkdir(parents=True)
        (config_dir / "iigs-32-a.json").write_text("{}")

        project = OpenRomGsProject.detect(project_dir)

        assert project is not None
        assert project.has_32pin_support is True


class TestFindOpenRomGsProject:
    """Tests for find_openrom_gs_project function."""

    def test_find_with_configured_path(self, tmp_path):
        """Verify find uses configured path first."""
        project_dir = tmp_path / "configured"
        project_dir.mkdir()
        (project_dir / "Makefile").write_text("# OpenROM-GS\n")

        OpenRomExporter.set_openrom_gs_path(project_dir)
        project = find_openrom_gs_project()

        assert project is not None
        assert project.path == project_dir

        # Clean up
        OpenRomExporter._openrom_gs_path = None

    def test_find_no_project(self):
        """Verify find returns None when no project found."""
        # Clear any configured path
        OpenRomExporter._openrom_gs_path = None

        # Mock Path.exists to return False for all search paths
        with patch.object(Path, 'exists', return_value=False):
            project = find_openrom_gs_project()
            assert project is None


class TestCreateConfigIntegration:
    """Integration tests for config creation."""

    def test_rom03_config(self, tmp_path):
        """Verify config for standard ROM 03."""
        exporter = OpenRomExporter(output_dir=tmp_path)

        data = bytes(ROM_256K)
        result = exporter.export_rom(
            data,
            name="ROM03",
            rom_type=RomType.ROM03,
            description="Apple IIGS ROM 03",
        )

        assert result.success is True
        assert result.chip_type == ChipType.CHIP_27C020

        config = json.loads(result.config_path.read_text())
        assert config["name"] == "ROM03"
        assert "iigs" in config["categories"]

    def test_rom5_config(self, tmp_path):
        """Verify config for ROM5 variant."""
        exporter = OpenRomExporter(output_dir=tmp_path)

        data = bytes(ROM_256K)
        result = exporter.export_rom(
            data,
            name="ROM5",
            rom_type=RomType.ROM05,
            description="ROM5 packed ROM",
        )

        assert result.success is True

        config = json.loads(result.config_path.read_text())
        assert "rom5" in config["categories"]
        assert "custom" in config["categories"]


class TestExportRom5Reconciled:
    """export_rom5 now builds via RomPacker.build_packed_rom (the authoritative
    codegen) and, for 256KB images, also emits the per-chip deploy split +
    MULTI config (replacing the divergent _build_rom5_image)."""

    def test_export_rom5_uses_packer_and_is_detectable(self, tmp_path):
        from romiigs.core.rom_packer import RomPacker
        from romiigs.core.rom_file import RomFile, ROM5_SIGNATURE

        exporter = OpenRomExporter(output_dir=tmp_path)
        packer = RomPacker()
        comps = [("Tool Locator", 0xFF0000, 1024, bytes(1024))]
        layout = packer.analyze_components(comps, 128 * 1024)

        result = exporter.export_rom5(layout, name="rom5lite")
        assert result.success is True

        rom_bytes = result.rom_path.read_bytes()
        assert len(rom_bytes) == 128 * 1024
        # Built by the real packer -> begins with the ROM5 signature, detects.
        assert rom_bytes[:len(ROM5_SIGNATURE)] == ROM5_SIGNATURE
        rf = RomFile(data=bytearray(rom_bytes))
        rf._detect_type()
        assert rf.is_rom5_packed()

    def test_build_rom5_image_removed(self):
        # The divergent stub is deprecated/removed in favour of build_packed_rom.
        assert not hasattr(OpenRomExporter, "_build_rom5_image")

    def test_export_rom5_256k_emits_chip_split(self, tmp_path):
        from romiigs.core.rom_packer import RomPacker

        exporter = OpenRomExporter(output_dir=tmp_path)
        packer = RomPacker()
        comps = [("Tool Locator", 0xFF0000, 1024, bytes(1024))]
        layout = packer.analyze_components(comps, 256 * 1024)

        result = exporter.export_rom5(layout, name="rom5std")
        assert result.success is True

        # Two 128KB chips + a MULTI chip-set config for the 2-socket board.
        assert len(result.chip_files) == 2
        for cf in result.chip_files:
            assert cf.exists()
            assert cf.stat().st_size == 128 * 1024
        assert result.multi_config_path is not None
        assert result.multi_config_path.exists()
        cfg = json.loads(result.multi_config_path.read_text())
        assert cfg["chip_sets"][0]["type"] == "multi"
        assert len(cfg["chip_sets"][0]["chips"]) == 2

    def test_export_rom5_128k_no_chip_split(self, tmp_path):
        from romiigs.core.rom_packer import RomPacker

        exporter = OpenRomExporter(output_dir=tmp_path)
        packer = RomPacker()
        layout = packer.analyze_components([], 128 * 1024)
        result = exporter.export_rom5(layout, name="rom5lite2")
        assert result.success is True
        # 128KB deploys as a single chip -> no split files.
        assert result.chip_files == []
        assert result.multi_config_path is None
