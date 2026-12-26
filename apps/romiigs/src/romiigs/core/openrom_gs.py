"""OpenROM-GS Integration for ROM Explorer.

Provides toolchain integration with OpenROM-GS, the open-source ROM replacement
for Apple IIGS computers. Features:

- Export ROM images in formats compatible with OpenROM-GS hardware
- Generate OpenROM-GS configuration JSON files
- Build commands for flashing ROMs
- ROM5 packed ROM support with tiered loading
- Multi-ROM banked configurations

OpenROM-GS Hardware:
- 32-pin ROM sockets (27C010, 27C020, 27C040, 27C080)
- RP2350B microcontroller
- ROM 00/01: Single 128KB socket
- ROM 03: Dual 128KB sockets (256KB total)
"""

import json
from dataclasses import dataclass, field
from enum import Enum, auto
from pathlib import Path
from typing import Optional, Any
import hashlib

from .rom_file import RomType, ROM_128K, ROM_256K, ROM_512K, ROM_1M


class ChipType(Enum):
    """OpenROM-GS supported chip types for Apple IIGS."""
    CHIP_27C010 = "27C010"  # 128KB, 32-pin - ROM 00/01
    CHIP_27C020 = "27C020"  # 256KB, 32-pin - ROM 03
    CHIP_27C040 = "27C040"  # 512KB, 32-pin - Extended
    CHIP_27C080 = "27C080"  # 1MB, 32-pin - Max

    @property
    def size_bytes(self) -> int:
        """Get chip size in bytes."""
        sizes = {
            ChipType.CHIP_27C010: ROM_128K,
            ChipType.CHIP_27C020: ROM_256K,
            ChipType.CHIP_27C040: ROM_512K,
            ChipType.CHIP_27C080: ROM_1M,
        }
        return sizes[self]

    @property
    def pins(self) -> int:
        """Get pin count."""
        return 32  # All IIGS chips are 32-pin

    @classmethod
    def for_size(cls, size: int) -> "ChipType":
        """Get appropriate chip type for ROM size."""
        if size <= ROM_128K:
            return cls.CHIP_27C010
        elif size <= ROM_256K:
            return cls.CHIP_27C020
        elif size <= ROM_512K:
            return cls.CHIP_27C040
        else:
            return cls.CHIP_27C080


class ChipSetType(Enum):
    """OpenROM-GS chip set types."""
    SINGLE = "single"   # Single ROM image
    BANKED = "banked"   # Multiple images selectable via jumpers
    MULTI = "multi"     # Multiple chips selected by CS lines


@dataclass
class ChipConfig:
    """Configuration for a single ROM chip."""
    chip_type: ChipType
    file: str  # Filename for the ROM image
    description: str = ""
    label: Optional[str] = None

    def to_dict(self) -> dict[str, Any]:
        """Convert to OpenROM-GS JSON format."""
        result: dict[str, Any] = {
            "type": self.chip_type.value,
            "file": self.file,
        }
        if self.description:
            result["description"] = self.description
        if self.label:
            result["label"] = self.label
        return result


@dataclass
class ChipSetConfig:
    """Configuration for a chip set (one or more ROM images)."""
    chips: list[ChipConfig] = field(default_factory=list)
    set_type: ChipSetType = ChipSetType.SINGLE
    description: str = ""
    firmware_overrides: Optional[dict[str, Any]] = None

    def to_dict(self) -> dict[str, Any]:
        """Convert to OpenROM-GS JSON format."""
        result: dict[str, Any] = {
            "type": self.set_type.value,
            "chips": [chip.to_dict() for chip in self.chips],
        }
        if self.description:
            result["description"] = self.description
        if self.firmware_overrides:
            result["firmware_overrides"] = self.firmware_overrides
        return result


@dataclass
class OpenRomConfig:
    """Complete OpenROM-GS configuration file."""
    name: str
    description: str
    chip_sets: list[ChipSetConfig] = field(default_factory=list)
    categories: list[str] = field(default_factory=lambda: [
        "computer", "firmware", "apple", "iigs"
    ])
    detail: str = ""
    notes: str = ""
    version: int = 1

    def to_dict(self) -> dict[str, Any]:
        """Convert to OpenROM-GS JSON format."""
        result: dict[str, Any] = {
            "$schema": "schema.json",
            "version": self.version,
            "name": self.name,
            "description": self.description,
            "categories": self.categories,
            "chip_sets": [cs.to_dict() for cs in self.chip_sets],
        }
        if self.detail:
            result["detail"] = self.detail
        if self.notes:
            result["notes"] = self.notes
        return result

    def to_json(self, indent: int = 4) -> str:
        """Export as JSON string."""
        return json.dumps(self.to_dict(), indent=indent)

    def save(self, path: Path) -> None:
        """Save configuration to file."""
        path.write_text(self.to_json())


@dataclass
class ExportResult:
    """Result of exporting a ROM image."""
    success: bool
    rom_path: Path
    config_path: Optional[Path] = None
    chip_type: Optional[ChipType] = None
    size: int = 0
    checksum: str = ""
    error: str = ""
    # Populated when a 256KB image is split for 2-socket deploy:
    chip_files: list[Path] = field(default_factory=list)   # per-chip 128KB .bin
    multi_config_path: Optional[Path] = None               # MULTI chip-set JSON


class OpenRomExporter:
    """Export ROM images and configurations for OpenROM-GS."""

    # Default output directory
    DEFAULT_OUTPUT_DIR = Path.home() / ".romiigs" / "openrom-gs"

    # OpenROM-GS project path (configurable)
    _openrom_gs_path: Optional[Path] = None

    def __init__(self, output_dir: Optional[Path] = None):
        """Initialize exporter.

        Args:
            output_dir: Directory for exported files. Defaults to ~/.romiigs/openrom-gs/
        """
        self.output_dir = output_dir or self.DEFAULT_OUTPUT_DIR
        self.output_dir.mkdir(parents=True, exist_ok=True)

    @classmethod
    def set_openrom_gs_path(cls, path: Path) -> None:
        """Set the path to OpenROM-GS project for direct integration."""
        cls._openrom_gs_path = path

    @classmethod
    def get_openrom_gs_path(cls) -> Optional[Path]:
        """Get the OpenROM-GS project path if configured."""
        return cls._openrom_gs_path

    def export_rom(
        self,
        data: bytes,
        name: str,
        rom_type: RomType = RomType.CUSTOM,
        description: str = "",
        generate_config: bool = True,
    ) -> ExportResult:
        """Export a ROM image for OpenROM-GS.

        Args:
            data: Raw ROM data bytes.
            name: Base name for the output file (without extension).
            rom_type: Type of ROM being exported.
            description: Description for the configuration.
            generate_config: Whether to generate a config JSON file.

        Returns:
            ExportResult with paths and status.
        """
        # Determine chip type based on size
        chip_type = ChipType.for_size(len(data))

        # Pad data to chip size if needed
        target_size = chip_type.size_bytes
        if len(data) < target_size:
            data = data + (b'\xFF' * (target_size - len(data)))
        elif len(data) > target_size:
            return ExportResult(
                success=False,
                rom_path=Path(),
                error=f"ROM size {len(data)} exceeds chip capacity {target_size}"
            )

        # Generate checksum
        checksum = hashlib.md5(data).hexdigest()

        # Create output paths
        rom_filename = f"{name}.bin"
        rom_path = self.output_dir / rom_filename

        # Write ROM image
        try:
            rom_path.write_bytes(data)
        except Exception as e:
            return ExportResult(
                success=False,
                rom_path=rom_path,
                error=f"Failed to write ROM: {e}"
            )

        result = ExportResult(
            success=True,
            rom_path=rom_path,
            chip_type=chip_type,
            size=len(data),
            checksum=checksum,
        )

        # Generate config if requested
        if generate_config:
            config = self._create_config(
                name=name,
                rom_filename=rom_filename,
                chip_type=chip_type,
                rom_type=rom_type,
                description=description or f"Exported from ROM Explorer",
            )
            config_path = self.output_dir / f"{name}.json"
            try:
                config.save(config_path)
                result.config_path = config_path
            except Exception as e:
                result.error = f"ROM saved but config failed: {e}"

        return result

    def export_rom5(
        self,
        layout: "PackedRomLayout",  # type: ignore
        name: str,
        description: str = "",
        firmware_data: Optional[bytes] = None,
    ) -> ExportResult:
        """Export a ROM5 packed ROM for OpenROM-GS.

        The image is built by the authoritative ``RomPacker.build_packed_rom``
        (real dispatcher/decompressor/directory codegen) rather than the old
        divergent ``_build_rom5_image`` stub -- so the exported bytes match
        what ``RomFile`` parses and what the codegen tests cover.

        For a 256KB ROM5 image the per-chip deploy splitter is also run so the
        caller gets the two 128KB flash images (and a MULTI chip-set config)
        the GW28R8128-class 2-socket board needs; see ``ExportResult`` extra
        fields populated on the returned object.

        Args:
            layout: PackedRomLayout from RomPacker.
            name: Base name for the output file.
            description: Description for the configuration.
            firmware_data: Optional $FF-bank firmware blob; defaults to a
                zero-filled block of RomPacker.FIRMWARE_SIZE.

        Returns:
            ExportResult with paths and status.
        """
        from .rom_packer import RomPacker

        # Determine ROM5 variant from layout
        rom_type = {
            "ROM05_LITE": RomType.ROM05_LITE,
            "ROM05": RomType.ROM05,
            "ROM05_EXTENDED": RomType.ROM05_EXTENDED,
            "ROM05_MAX": RomType.ROM05_MAX,
        }.get(layout.rom5_variant, RomType.ROM05)

        # Build the ROM data via the authoritative packer.
        packer = RomPacker()
        if firmware_data is None:
            firmware_data = bytes(RomPacker.FIRMWARE_SIZE)
        data = packer.build_packed_rom(layout, firmware_data)

        result = self.export_rom(
            data=data,
            name=name,
            rom_type=rom_type,
            description=description or f"ROM5 {layout.rom5_variant} packed ROM",
            generate_config=True,
        )

        # For 256KB images, also emit the per-chip deploy split + MULTI config.
        if result.success and len(data) == ROM_256K:
            self._emit_chip_split(result, data, name, description)

        return result

    def _emit_chip_split(
        self,
        result: ExportResult,
        data: bytes,
        name: str,
        description: str,
    ) -> None:
        """Split a 256KB image into two 128KB chips + a MULTI chip-set config.

        Writes ``<name>_chip1.bin`` / ``<name>_chip2.bin`` next to the main
        image and a ``<name>_multi.json`` OpenROM-GS config describing the
        2-socket (MULTI) layout.  Populates result.chip_files / multi_config.
        Failures are recorded in result.error but never raise.
        """
        try:
            from ..cli.slice_rom import split_to_chips, chip_bank_layout

            chips = split_to_chips(data, chip_order="native")
            layout_banks = chip_bank_layout(len(data), chip_order="native")

            chip_files = []
            chip_configs = []
            for i, chip in enumerate(chips, start=1):
                chip_name = f"{name}_chip{i}.bin"
                chip_path = self.output_dir / chip_name
                chip_path.write_bytes(chip)
                chip_files.append(chip_path)
                banks = layout_banks[i - 1] if layout_banks else []
                chip_configs.append(ChipConfig(
                    chip_type=ChipType.CHIP_27C010,
                    file=chip_name,
                    description=f"Banks {'+'.join(banks)}" if banks else "",
                    label=f"chip{i}",
                ))

            multi_set = ChipSetConfig(
                chips=chip_configs,
                set_type=ChipSetType.MULTI,
                description=description or f"{name} 256K -> 2x128K deploy split",
            )
            multi_config = OpenRomConfig(
                name=f"{name}_multi",
                description=description or f"{name} 2-socket (GW28R8128) deploy",
                chip_sets=[multi_set],
                categories=["computer", "firmware", "apple", "iigs", "multi"],
            )
            multi_path = self.output_dir / f"{name}_multi.json"
            multi_config.save(multi_path)

            result.chip_files = chip_files
            result.multi_config_path = multi_path
        except Exception as e:  # pragma: no cover - defensive
            result.error = (result.error + "; " if result.error else "") + \
                f"chip split failed: {e}"

    def _create_config(
        self,
        name: str,
        rom_filename: str,
        chip_type: ChipType,
        rom_type: RomType,
        description: str,
    ) -> OpenRomConfig:
        """Create OpenROM-GS configuration for a ROM."""
        # Determine categories based on ROM type
        categories = ["computer", "firmware", "apple", "iigs"]
        if rom_type in (RomType.ROM05, RomType.ROM05_LITE, RomType.ROM05_EXTENDED, RomType.ROM05_MAX):
            categories.extend(["custom", "rom5"])

        # Create chip configuration
        chip = ChipConfig(
            chip_type=chip_type,
            file=rom_filename,
            description=description,
        )

        # Create chip set
        chip_set = ChipSetConfig(
            chips=[chip],
            set_type=ChipSetType.SINGLE,
            description=description,
        )

        # Create full config
        return OpenRomConfig(
            name=name,
            description=description,
            chip_sets=[chip_set],
            categories=categories,
            detail=f"Created with ROM Explorer for OpenROM-GS",
            notes=f"Chip type: {chip_type.value}, Size: {chip_type.size_bytes // 1024}KB",
        )

    def create_banked_config(
        self,
        name: str,
        roms: list[tuple[str, str, ChipType]],  # (filename, description, chip_type)
        description: str = "",
    ) -> OpenRomConfig:
        """Create a banked ROM configuration (multiple images selectable via jumpers).

        Args:
            name: Configuration name.
            roms: List of (filename, description, chip_type) tuples.
            description: Overall configuration description.

        Returns:
            OpenRomConfig ready to save.
        """
        chips = [
            ChipConfig(
                chip_type=chip_type,
                file=filename,
                description=desc,
            )
            for filename, desc, chip_type in roms
        ]

        chip_set = ChipSetConfig(
            chips=chips,
            set_type=ChipSetType.BANKED,
            description=description or f"Banked ROM set with {len(roms)} images",
        )

        return OpenRomConfig(
            name=name,
            description=description or f"Multiple ROM images for OpenROM-GS",
            chip_sets=[chip_set],
            categories=["computer", "firmware", "apple", "iigs", "banked"],
        )

    def get_make_command(
        self,
        config_path: Path,
        hw_rev: str = "iigs-32-a",
        mcu: str = "rp2350b",
    ) -> str:
        """Generate the make command for building OpenROM-GS firmware.

        Args:
            config_path: Path to the configuration JSON file.
            hw_rev: Hardware revision (default: iigs-32-a).
            mcu: MCU type (default: rp2350b).

        Returns:
            Make command string.
        """
        openrom_path = self._openrom_gs_path
        if openrom_path:
            return (
                f'cd "{openrom_path}" && '
                f'MCU={mcu} HW_REV={hw_rev} '
                f'ROM_CONFIG="{config_path}" make'
            )
        else:
            return (
                f'MCU={mcu} HW_REV={hw_rev} '
                f'ROM_CONFIG="{config_path}" make'
            )

    def copy_to_openrom_gs(
        self,
        rom_path: Path,
        config_path: Optional[Path] = None,
    ) -> bool:
        """Copy exported files to OpenROM-GS project directory.

        Args:
            rom_path: Path to ROM image file.
            config_path: Optional path to config JSON file.

        Returns:
            True if successful.
        """
        if not self._openrom_gs_path:
            return False

        try:
            # Copy ROM to images/user/
            images_dir = self._openrom_gs_path / "images" / "user"
            images_dir.mkdir(parents=True, exist_ok=True)
            dest_rom = images_dir / rom_path.name
            dest_rom.write_bytes(rom_path.read_bytes())

            # Copy config to openrom-config/
            if config_path and config_path.exists():
                config_dir = self._openrom_gs_path / "openrom-config"
                config_dir.mkdir(parents=True, exist_ok=True)
                dest_config = config_dir / config_path.name
                dest_config.write_text(config_path.read_text())

            return True
        except Exception:
            return False


@dataclass
class OpenRomGsProject:
    """Represents an OpenROM-GS project for integration."""
    path: Path
    version: str = ""
    has_rust_toolchain: bool = False
    has_32pin_support: bool = False

    @classmethod
    def detect(cls, path: Path) -> Optional["OpenRomGsProject"]:
        """Detect if a path is an OpenROM-GS project.

        Args:
            path: Path to check.

        Returns:
            OpenRomGsProject if valid, None otherwise.
        """
        if not path.is_dir():
            return None

        # Check for key files
        makefile = path / "Makefile"
        rust_dir = path / "rust"
        openrom_config = path / "openrom-config"

        if not makefile.exists():
            return None

        # Check if it's OpenROM-GS by looking at Makefile
        try:
            makefile_text = makefile.read_text()
            if "OpenROM-GS" not in makefile_text and "one-rom" not in makefile_text.lower():
                return None
        except Exception:
            return None

        project = cls(path=path)

        # Check for Rust toolchain
        if rust_dir.exists() and (rust_dir / "Cargo.toml").exists():
            project.has_rust_toolchain = True

        # Check for 32-pin support (iigs-32-a config)
        iigs_config = rust_dir / "config" / "json" / "user" / "iigs-32-a.json"
        if iigs_config.exists():
            project.has_32pin_support = True

        return project


def find_openrom_gs_project() -> Optional[OpenRomGsProject]:
    """Search for OpenROM-GS project in common locations.

    Returns:
        OpenRomGsProject if found, None otherwise.
    """
    # Check configured path first
    configured = OpenRomExporter.get_openrom_gs_path()
    if configured:
        project = OpenRomGsProject.detect(configured)
        if project:
            return project

    # Check common locations. Resolve the repo root via the shared marker-based
    # resolver (CWD-independent); fall back to the parent-count only if unfound.
    from .paths import find_repo_root

    here = Path(__file__).parent
    project_root = find_repo_root() or here.parent.parent.parent.parent
    search_paths = [
        project_root / "reference" / "openrom-gs",  # Project-local reference
        Path.home() / "Projects" / "openrom-gs",
        Path.home() / "openrom-gs",
        Path("/Projects/openrom-gs"),
    ]

    for path in search_paths:
        if path.exists():
            project = OpenRomGsProject.detect(path)
            if project:
                return project

    return None
