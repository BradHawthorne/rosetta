"""ROM Variant Configuration.

Defines custom ROM configurations with selectable components,
bank layouts, and build options.
"""

import logging
import json
from dataclasses import dataclass, field
from enum import Enum, auto
from pathlib import Path
from typing import List, Dict, Optional, Set
from datetime import datetime
import hashlib

logger = logging.getLogger(__name__)


class VariantType(Enum):
    """Type of ROM variant."""
    STANDARD = auto()    # Standard 256KB ROM
    EXTENDED = auto()    # Extended with extra banks
    MINIMAL = auto()     # Minimal boot ROM
    CUSTOM = auto()      # Fully custom configuration


@dataclass
class ComponentSelection:
    """A component selected for inclusion in the variant."""
    name: str
    source_address: int
    target_address: int
    size: int
    enabled: bool = True
    required: bool = False
    description: str = ""
    source_bank: int = 0xFF
    target_bank: int = 0xFF

    def to_dict(self) -> dict:
        return {
            "name": self.name,
            "source_address": f"${self.source_address:06X}",
            "target_address": f"${self.target_address:06X}",
            "size": self.size,
            "enabled": self.enabled,
            "required": self.required,
            "description": self.description,
            "source_bank": f"${self.source_bank:02X}",
            "target_bank": f"${self.target_bank:02X}",
        }

    @classmethod
    def from_dict(cls, data: dict) -> "ComponentSelection":
        def parse_addr(val):
            if isinstance(val, str) and val.startswith("$"):
                return int(val[1:], 16)
            return int(val)

        return cls(
            name=data["name"],
            source_address=parse_addr(data["source_address"]),
            target_address=parse_addr(data["target_address"]),
            size=data["size"],
            enabled=data.get("enabled", True),
            required=data.get("required", False),
            description=data.get("description", ""),
            source_bank=parse_addr(data.get("source_bank", "0xFF")),
            target_bank=parse_addr(data.get("target_bank", "0xFF")),
        )


@dataclass
class BankConfig:
    """Configuration for a ROM bank."""
    bank_id: int
    size: int = 0x10000  # 64KB default
    base_address: int = 0
    fill_byte: int = 0xFF
    components: List[str] = field(default_factory=list)
    enabled: bool = True

    def __post_init__(self):
        if self.base_address == 0:
            self.base_address = self.bank_id << 16

    def to_dict(self) -> dict:
        return {
            "bank_id": f"${self.bank_id:02X}",
            "size": self.size,
            "base_address": f"${self.base_address:06X}",
            "fill_byte": f"${self.fill_byte:02X}",
            "components": self.components,
            "enabled": self.enabled,
        }

    @classmethod
    def from_dict(cls, data: dict) -> "BankConfig":
        def parse_val(val):
            if isinstance(val, str) and val.startswith("$"):
                return int(val[1:], 16)
            return int(val)

        return cls(
            bank_id=parse_val(data["bank_id"]),
            size=data.get("size", 0x10000),
            base_address=parse_val(data.get("base_address", 0)),
            fill_byte=parse_val(data.get("fill_byte", "0xFF")),
            components=data.get("components", []),
            enabled=data.get("enabled", True),
        )


@dataclass
class RomVariant:
    """A complete ROM variant configuration."""
    name: str = "Custom ROM"
    description: str = ""
    author: str = ""
    version: str = "1.0"
    created: str = field(default_factory=lambda: datetime.now().isoformat())
    modified: str = ""

    variant_type: VariantType = VariantType.CUSTOM
    base_rom_name: str = ""
    base_rom_checksum: str = ""

    # Bank configuration
    banks: List[BankConfig] = field(default_factory=list)

    # Component selections
    components: List[ComponentSelection] = field(default_factory=list)

    # Build options
    options: Dict[str, any] = field(default_factory=dict)

    def __post_init__(self):
        if not self.banks:
            # Default 4-bank configuration
            self.banks = [
                BankConfig(bank_id=0xFC),
                BankConfig(bank_id=0xFD),
                BankConfig(bank_id=0xFE),
                BankConfig(bank_id=0xFF),
            ]

    @property
    def total_size(self) -> int:
        return sum(b.size for b in self.banks if b.enabled)

    @property
    def enabled_components(self) -> List[ComponentSelection]:
        return [c for c in self.components if c.enabled]

    @property
    def required_components(self) -> List[ComponentSelection]:
        return [c for c in self.components if c.required]

    def add_component(self, comp: ComponentSelection):
        """Add a component to the variant."""
        self.components.append(comp)

    def remove_component(self, name: str):
        """Remove a component by name."""
        self.components = [c for c in self.components if c.name != name]

    def enable_component(self, name: str, enabled: bool = True):
        """Enable or disable a component."""
        for comp in self.components:
            if comp.name == name:
                comp.enabled = enabled
                break

    def get_bank(self, bank_id: int) -> Optional[BankConfig]:
        """Get bank configuration by ID."""
        for bank in self.banks:
            if bank.bank_id == bank_id:
                return bank
        return None

    def validate(self) -> List[str]:
        """Validate the configuration, return list of issues."""
        issues = []

        # Check required components are enabled
        for comp in self.required_components:
            if not comp.enabled:
                issues.append(f"Required component '{comp.name}' is disabled")

        # Check for address overlaps within each bank
        for bank in self.banks:
            if not bank.enabled:
                continue

            bank_comps = [
                c for c in self.enabled_components
                if c.target_bank == bank.bank_id
            ]

            for i, c1 in enumerate(bank_comps):
                for c2 in bank_comps[i+1:]:
                    c1_end = c1.target_address + c1.size
                    c2_end = c2.target_address + c2.size

                    if (c1.target_address < c2_end and c2.target_address < c1_end):
                        issues.append(
                            f"Overlap: {c1.name} (${c1.target_address:06X}-${c1_end:06X}) "
                            f"and {c2.name} (${c2.target_address:06X}-${c2_end:06X})"
                        )

        # Check components fit in banks
        for comp in self.enabled_components:
            bank = self.get_bank(comp.target_bank)
            if bank and bank.enabled:
                bank_end = bank.base_address + bank.size
                comp_end = comp.target_address + comp.size
                if comp_end > bank_end:
                    issues.append(
                        f"Component '{comp.name}' extends past bank ${comp.target_bank:02X} boundary"
                    )

        return issues

    def to_dict(self) -> dict:
        return {
            "name": self.name,
            "description": self.description,
            "author": self.author,
            "version": self.version,
            "created": self.created,
            "modified": self.modified or datetime.now().isoformat(),
            "variant_type": self.variant_type.name,
            "base_rom": {
                "name": self.base_rom_name,
                "checksum": self.base_rom_checksum,
            },
            "banks": [b.to_dict() for b in self.banks],
            "components": [c.to_dict() for c in self.components],
            "options": self.options,
            "statistics": {
                "total_size": self.total_size,
                "enabled_components": len(self.enabled_components),
                "total_components": len(self.components),
            },
        }

    @classmethod
    def from_dict(cls, data: dict) -> "RomVariant":
        variant = cls(
            name=data.get("name", "Custom ROM"),
            description=data.get("description", ""),
            author=data.get("author", ""),
            version=data.get("version", "1.0"),
            created=data.get("created", ""),
            modified=data.get("modified", ""),
        )

        if "variant_type" in data:
            variant.variant_type = VariantType[data["variant_type"]]

        if "base_rom" in data:
            variant.base_rom_name = data["base_rom"].get("name", "")
            variant.base_rom_checksum = data["base_rom"].get("checksum", "")

        if "banks" in data:
            variant.banks = [BankConfig.from_dict(b) for b in data["banks"]]

        if "components" in data:
            variant.components = [ComponentSelection.from_dict(c) for c in data["components"]]

        variant.options = data.get("options", {})

        return variant

    def save(self, path: Path):
        """Save variant to JSON file."""
        with open(path, 'w', encoding='utf-8') as f:
            json.dump(self.to_dict(), f, indent=2)
        logger.info(f"Saved variant '{self.name}' to {path}")

    @classmethod
    def load(cls, path: Path) -> "RomVariant":
        """Load variant from JSON file."""
        with open(path, 'r', encoding='utf-8') as f:
            data = json.load(f)
        variant = cls.from_dict(data)
        logger.info(f"Loaded variant '{variant.name}' from {path}")
        return variant


class VariantBuilder:
    """Builds ROM images from variant configurations."""

    def __init__(self, source_rom_data: bytes, base_address: int = 0xFC0000):
        self.source_data = source_rom_data
        self.base_address = base_address

    def build(self, variant: RomVariant) -> bytes:
        """Build ROM image from variant configuration.

        Args:
            variant: ROM variant configuration

        Returns:
            Built ROM binary data
        """
        # Validate first
        issues = variant.validate()
        if issues:
            logger.warning(f"Variant has {len(issues)} validation issues")

        # Create output buffer
        total_size = variant.total_size
        output = bytearray()

        # Build each enabled bank
        for bank in variant.banks:
            if not bank.enabled:
                continue

            # Create bank buffer filled with fill byte
            bank_data = bytearray([bank.fill_byte] * bank.size)

            # Copy components into bank
            for comp in variant.enabled_components:
                if comp.target_bank != bank.bank_id:
                    continue

                # Get source data
                source_offset = comp.source_address - self.base_address
                if source_offset < 0 or source_offset + comp.size > len(self.source_data):
                    logger.warning(
                        f"Component '{comp.name}' source out of range: "
                        f"${comp.source_address:06X}"
                    )
                    continue

                source_bytes = self.source_data[source_offset:source_offset + comp.size]

                # Calculate target offset within bank
                target_offset = comp.target_address - bank.base_address
                if target_offset < 0 or target_offset + comp.size > bank.size:
                    logger.warning(
                        f"Component '{comp.name}' target out of bank range: "
                        f"${comp.target_address:06X}"
                    )
                    continue

                # Copy to bank
                bank_data[target_offset:target_offset + comp.size] = source_bytes
                logger.debug(
                    f"Copied {comp.name}: ${comp.source_address:06X} -> "
                    f"${comp.target_address:06X} ({comp.size} bytes)"
                )

            output.extend(bank_data)

        logger.info(
            f"Built ROM variant '{variant.name}': {len(output):,} bytes, "
            f"{len(variant.enabled_components)} components"
        )

        return bytes(output)

    def build_with_patches(
        self,
        variant: RomVariant,
        patches: List[tuple]  # List of (offset, data) tuples
    ) -> bytes:
        """Build ROM with additional patches applied.

        Args:
            variant: ROM variant configuration
            patches: List of (offset, data) patches to apply

        Returns:
            Built and patched ROM binary data
        """
        rom_data = bytearray(self.build(variant))

        for offset, data in patches:
            if offset + len(data) <= len(rom_data):
                rom_data[offset:offset + len(data)] = data

        return bytes(rom_data)


def create_variant_from_rom(
    rom_data: bytes,
    rom_name: str,
    components: List[dict],
    base_address: int = 0xFC0000,
) -> RomVariant:
    """Create a variant configuration from an existing ROM.

    Args:
        rom_data: Source ROM data
        rom_name: Source ROM name
        components: List of component definitions
        base_address: ROM base address

    Returns:
        RomVariant configuration
    """
    variant = RomVariant(
        name=f"Variant of {rom_name}",
        base_rom_name=rom_name,
        base_rom_checksum=hashlib.md5(rom_data).hexdigest(),
    )

    # Add components
    for comp_data in components:
        comp = ComponentSelection(
            name=comp_data.get("name", "Unknown"),
            source_address=comp_data.get("address", 0),
            target_address=comp_data.get("address", 0),
            size=comp_data.get("size", 0),
            description=comp_data.get("description", ""),
            source_bank=(comp_data.get("address", 0) >> 16) & 0xFF,
            target_bank=(comp_data.get("address", 0) >> 16) & 0xFF,
        )
        variant.add_component(comp)

    return variant


# Predefined variant templates
VARIANT_TEMPLATES = {
    "standard": {
        "name": "Standard 256KB ROM",
        "description": "Standard Apple IIGS ROM layout with all components",
        "variant_type": "STANDARD",
        "banks": [
            {"bank_id": "0xFC", "size": 65536},
            {"bank_id": "0xFD", "size": 65536},
            {"bank_id": "0xFE", "size": 65536},
            {"bank_id": "0xFF", "size": 65536},
        ],
    },
    "minimal": {
        "name": "Minimal Boot ROM",
        "description": "Minimal ROM with only boot-essential components",
        "variant_type": "MINIMAL",
        "banks": [
            {"bank_id": "0xFF", "size": 65536},
        ],
    },
    "extended": {
        "name": "Extended ROM",
        "description": "Extended ROM with additional banks for extra tools",
        "variant_type": "EXTENDED",
        "banks": [
            {"bank_id": "0xF8", "size": 65536},
            {"bank_id": "0xF9", "size": 65536},
            {"bank_id": "0xFA", "size": 65536},
            {"bank_id": "0xFB", "size": 65536},
            {"bank_id": "0xFC", "size": 65536},
            {"bank_id": "0xFD", "size": 65536},
            {"bank_id": "0xFE", "size": 65536},
            {"bank_id": "0xFF", "size": 65536},
        ],
    },
}


def get_template(name: str) -> Optional[RomVariant]:
    """Get a predefined variant template."""
    if name not in VARIANT_TEMPLATES:
        return None

    template = VARIANT_TEMPLATES[name]
    return RomVariant.from_dict(template)
