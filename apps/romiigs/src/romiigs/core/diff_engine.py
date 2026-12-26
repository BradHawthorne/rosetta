"""ROM Comparison and Diff Engine.

Provides byte-level comparison of ROM files with component-aware analysis.
Generates diff reports suitable for both UI display and documentation.
"""

from dataclasses import dataclass, field
from enum import Enum, auto
from pathlib import Path
from typing import Optional, Iterator
import hashlib


class DiffType(Enum):
    """Type of difference detected."""
    IDENTICAL = auto()      # No difference
    MODIFIED = auto()       # Bytes changed
    ADDED = auto()          # Present only in ROM2 (larger file)
    REMOVED = auto()        # Present only in ROM1


@dataclass
class DiffByte:
    """A single byte difference."""
    address: int
    rom1_value: Optional[int]  # None if not present
    rom2_value: Optional[int]  # None if not present

    @property
    def diff_type(self) -> DiffType:
        if self.rom1_value == self.rom2_value:
            return DiffType.IDENTICAL
        elif self.rom1_value is None:
            return DiffType.ADDED
        elif self.rom2_value is None:
            return DiffType.REMOVED
        else:
            return DiffType.MODIFIED


@dataclass
class DiffRegion:
    """A contiguous region of differences."""
    start_address: int
    end_address: int  # Exclusive
    rom1_bytes: bytes
    rom2_bytes: bytes
    component: Optional[str] = None
    semantic_note: str = ""

    @property
    def size(self) -> int:
        return self.end_address - self.start_address

    @property
    def diff_type(self) -> DiffType:
        if self.rom1_bytes == self.rom2_bytes:
            return DiffType.IDENTICAL
        elif len(self.rom1_bytes) == 0:
            return DiffType.ADDED
        elif len(self.rom2_bytes) == 0:
            return DiffType.REMOVED
        else:
            return DiffType.MODIFIED

    def to_dict(self) -> dict:
        """Convert to dictionary for JSON serialization."""
        return {
            'start': f"${self.start_address:06X}",
            'end': f"${self.end_address:06X}",
            'size': self.size,
            'type': self.diff_type.name,
            'component': self.component,
            'semantic_note': self.semantic_note,
            'rom1_hex': self.rom1_bytes.hex() if len(self.rom1_bytes) <= 64 else f"{self.rom1_bytes[:32].hex()}...{self.rom1_bytes[-32:].hex()}",
            'rom2_hex': self.rom2_bytes.hex() if len(self.rom2_bytes) <= 64 else f"{self.rom2_bytes[:32].hex()}...{self.rom2_bytes[-32:].hex()}",
        }


@dataclass
class DiffSummary:
    """Summary statistics for a ROM comparison."""
    rom1_name: str
    rom2_name: str
    rom1_size: int
    rom2_size: int
    rom1_checksum: str
    rom2_checksum: str
    total_bytes_compared: int
    identical_bytes: int
    modified_bytes: int
    added_bytes: int
    removed_bytes: int
    regions: list[DiffRegion] = field(default_factory=list)
    component_summary: dict[str, dict] = field(default_factory=dict)

    @property
    def match_percentage(self) -> float:
        if self.total_bytes_compared == 0:
            return 100.0
        return (self.identical_bytes / self.total_bytes_compared) * 100

    @property
    def diff_count(self) -> int:
        return self.modified_bytes + self.added_bytes + self.removed_bytes

    def to_dict(self) -> dict:
        """Convert to dictionary for JSON serialization."""
        return {
            'rom1': {'name': self.rom1_name, 'size': self.rom1_size, 'checksum': self.rom1_checksum},
            'rom2': {'name': self.rom2_name, 'size': self.rom2_size, 'checksum': self.rom2_checksum},
            'stats': {
                'total_compared': self.total_bytes_compared,
                'identical': self.identical_bytes,
                'modified': self.modified_bytes,
                'added': self.added_bytes,
                'removed': self.removed_bytes,
                'match_percent': f"{self.match_percentage:.2f}%",
            },
            'regions': [r.to_dict() for r in self.regions],
            'by_component': self.component_summary,
        }


# Component address ranges for Apple IIGS 256KB ROM
# Banks $FC-$FE: Toolbox
# Bank $FF: Firmware
COMPONENT_RANGES = [
    # Bank $FC - Toolbox Dispatch and ROM header
    (0xFC0000, 0xFD0000, "Toolbox_FC"),
    # Bank $FD - Toolbox Code
    (0xFD0000, 0xFE0000, "Toolbox_FD"),
    # Bank $FE - Toolbox Entry and additional code
    (0xFE0000, 0xFF0000, "Toolbox_FE"),
    # Bank $FF - Firmware components
    (0xFF0000, 0xFF0200, "Serial"),
    (0xFF0200, 0xFF1C06, "Serial_Data"),  # Serial driver data/tables
    (0xFF1C06, 0xFF3400, "ATALK"),
    (0xFF3400, 0xFF5600, "AD3.5Driver"),
    (0xFF5600, 0xFF6400, "SmartPort"),
    (0xFF6400, 0xFF7600, "Diagnostics"),
    (0xFF7600, 0xFFC100, "Monitor"),
    (0xFFC100, 0xFFC200, "Slot1_Serial"),
    (0xFFC200, 0xFFC300, "Slot2_Serial"),
    (0xFFC300, 0xFFC400, "Slot3_80col"),
    (0xFFC400, 0xFFC500, "Slot4_Mouse"),
    (0xFFC500, 0xFFC600, "Slot5_SmartPort"),
    (0xFFC600, 0xFFC700, "Slot6_DiskII"),
    (0xFFC700, 0xFFC800, "Slot7_ATALK"),
    (0xFFC800, 0xFFD000, "SlotC8_Shared"),  # Shared slot ROM space
    (0xFFD000, 0xFFF800, "Applesoft"),
    (0xFFF800, 0x1000000, "Autostart"),
]


def get_component_at(address: int) -> Optional[str]:
    """Get the component name for an address in Bank $FF."""
    for start, end, name in COMPONENT_RANGES:
        if start <= address < end:
            return name
    return None


class DiffEngine:
    """Engine for comparing ROM files."""

    def __init__(self):
        self.gap_threshold = 8  # Max gap between diffs to merge into one region

    def compare_bytes(self, data1: bytes, data2: bytes,
                      base_address: int = 0) -> Iterator[DiffByte]:
        """Compare two byte sequences, yielding differences.

        Args:
            data1: First ROM data
            data2: Second ROM data
            base_address: Starting address for the data

        Yields:
            DiffByte for each differing position
        """
        max_len = max(len(data1), len(data2))

        for i in range(max_len):
            val1 = data1[i] if i < len(data1) else None
            val2 = data2[i] if i < len(data2) else None

            if val1 != val2:
                yield DiffByte(base_address + i, val1, val2)

    def find_diff_regions(self, data1: bytes, data2: bytes,
                          base_address: int = 0) -> list[DiffRegion]:
        """Find contiguous regions of differences.

        Args:
            data1: First ROM data
            data2: Second ROM data
            base_address: Starting address for the data

        Returns:
            List of DiffRegion objects
        """
        regions = []
        current_start = None
        current_end = None

        max_len = max(len(data1), len(data2))

        for i in range(max_len):
            val1 = data1[i] if i < len(data1) else None
            val2 = data2[i] if i < len(data2) else None

            if val1 != val2:
                addr = base_address + i
                if current_start is None:
                    current_start = addr
                    current_end = addr + 1
                elif addr - current_end <= self.gap_threshold:
                    # Extend current region
                    current_end = addr + 1
                else:
                    # Finish current region, start new one
                    regions.append(self._make_region(
                        current_start, current_end,
                        data1, data2, base_address
                    ))
                    current_start = addr
                    current_end = addr + 1

        # Don't forget the last region
        if current_start is not None:
            regions.append(self._make_region(
                current_start, current_end,
                data1, data2, base_address
            ))

        return regions

    def _make_region(self, start: int, end: int,
                     data1: bytes, data2: bytes,
                     base_address: int) -> DiffRegion:
        """Create a DiffRegion with the appropriate byte slices."""
        offset_start = start - base_address
        offset_end = end - base_address

        rom1_bytes = data1[offset_start:min(offset_end, len(data1))] if offset_start < len(data1) else b""
        rom2_bytes = data2[offset_start:min(offset_end, len(data2))] if offset_start < len(data2) else b""

        component = get_component_at(start)

        return DiffRegion(
            start_address=start,
            end_address=end,
            rom1_bytes=rom1_bytes,
            rom2_bytes=rom2_bytes,
            component=component
        )

    def compare_roms(self, rom1_path: Path, rom2_path: Path,
                     rom1_name: str = None, rom2_name: str = None) -> DiffSummary:
        """Compare two ROM files and generate a full diff summary.

        Args:
            rom1_path: Path to first ROM file
            rom2_path: Path to second ROM file
            rom1_name: Display name for ROM 1 (defaults to filename)
            rom2_name: Display name for ROM 2 (defaults to filename)

        Returns:
            DiffSummary with all comparison results
        """
        data1 = rom1_path.read_bytes()
        data2 = rom2_path.read_bytes()

        # Determine base address based on ROM size
        # 256KB ROM: starts at Bank $FC ($FC0000)
        # 128KB ROM: starts at Bank $FE ($FE0000)
        if len(data1) == 0x40000:  # 256KB
            base_address = 0xFC0000
        elif len(data1) == 0x20000:  # 128KB
            base_address = 0xFE0000
        else:
            base_address = 0

        return self.compare_data(
            data1, data2,
            rom1_name or rom1_path.name,
            rom2_name or rom2_path.name,
            base_address
        )

    def compare_data(self, data1: bytes, data2: bytes,
                     name1: str = "ROM1", name2: str = "ROM2",
                     base_address: int = 0) -> DiffSummary:
        """Compare two ROM data buffers and generate a full diff summary.

        Args:
            data1: First ROM data
            data2: Second ROM data
            name1: Display name for ROM 1
            name2: Display name for ROM 2
            base_address: Starting address for diff regions

        Returns:
            DiffSummary with all comparison results
        """
        # Calculate checksums
        checksum1 = hashlib.md5(data1).hexdigest()[:12]
        checksum2 = hashlib.md5(data2).hexdigest()[:12]

        # Find diff regions
        regions = self.find_diff_regions(data1, data2, base_address)

        # Calculate statistics
        max_len = max(len(data1), len(data2))
        identical = 0
        modified = 0
        added = 0
        removed = 0

        for i in range(max_len):
            val1 = data1[i] if i < len(data1) else None
            val2 = data2[i] if i < len(data2) else None

            if val1 == val2:
                identical += 1
            elif val1 is None:
                added += 1
            elif val2 is None:
                removed += 1
            else:
                modified += 1

        # Summarize by component
        component_summary = {}
        for region in regions:
            comp = region.component or "Unknown"
            if comp not in component_summary:
                component_summary[comp] = {
                    'regions': 0,
                    'bytes_changed': 0,
                    'addresses': []
                }
            component_summary[comp]['regions'] += 1
            component_summary[comp]['bytes_changed'] += region.size
            component_summary[comp]['addresses'].append(
                f"${region.start_address:06X}-${region.end_address:06X}"
            )

        return DiffSummary(
            rom1_name=name1,
            rom2_name=name2,
            rom1_size=len(data1),
            rom2_size=len(data2),
            rom1_checksum=checksum1,
            rom2_checksum=checksum2,
            total_bytes_compared=max_len,
            identical_bytes=identical,
            modified_bytes=modified,
            added_bytes=added,
            removed_bytes=removed,
            regions=regions,
            component_summary=component_summary
        )

    def compare_bank(self, rom1_data: bytes, rom2_data: bytes,
                     bank_id: int, bank_size: int = 0x10000) -> DiffSummary:
        """Compare a specific bank between two ROMs.

        Args:
            rom1_data: Full ROM1 data
            rom2_data: Full ROM2 data
            bank_id: Bank number (e.g., 0xFF)
            bank_size: Size of each bank (default 64KB)

        Returns:
            DiffSummary for the specified bank
        """
        # Calculate bank offset in ROM file
        # For 256KB ROM: Bank $FC=0x00000, $FD=0x10000, $FE=0x20000, $FF=0x30000
        if len(rom1_data) == 0x40000:  # 256KB
            bank_offset = (bank_id - 0xFC) * bank_size
        elif len(rom1_data) == 0x20000:  # 128KB
            bank_offset = (bank_id - 0xFE) * bank_size
        else:
            bank_offset = 0

        # Extract bank data
        bank1 = rom1_data[bank_offset:bank_offset + bank_size]
        bank2 = rom2_data[bank_offset:bank_offset + bank_size]

        base_address = bank_id << 16  # e.g., 0xFF0000 for bank $FF

        return self.compare_data(
            bank1, bank2,
            f"Bank ${bank_id:02X} (ROM1)",
            f"Bank ${bank_id:02X} (ROM2)",
            base_address
        )


def generate_diff_markdown(summary: DiffSummary) -> str:
    """Generate a markdown report from a diff summary.

    Args:
        summary: DiffSummary from comparison

    Returns:
        Markdown-formatted diff report
    """
    lines = [
        f"# ROM Comparison: {summary.rom1_name} vs {summary.rom2_name}",
        "",
        "## Summary",
        "",
        "| Property | ROM1 | ROM2 |",
        "|----------|------|------|",
        f"| Name | {summary.rom1_name} | {summary.rom2_name} |",
        f"| Size | {summary.rom1_size:,} bytes | {summary.rom2_size:,} bytes |",
        f"| MD5 (12 char) | {summary.rom1_checksum} | {summary.rom2_checksum} |",
        "",
        "## Statistics",
        "",
        f"- **Total bytes compared**: {summary.total_bytes_compared:,}",
        f"- **Identical bytes**: {summary.identical_bytes:,} ({summary.match_percentage:.2f}%)",
        f"- **Modified bytes**: {summary.modified_bytes:,}",
        f"- **Added bytes**: {summary.added_bytes:,}",
        f"- **Removed bytes**: {summary.removed_bytes:,}",
        f"- **Diff regions**: {len(summary.regions)}",
        "",
    ]

    # Component summary
    if summary.component_summary:
        lines.extend([
            "## Changes by Component",
            "",
            "| Component | Regions | Bytes Changed | Match % |",
            "|-----------|---------|---------------|---------|",
        ])

        for comp, stats in sorted(summary.component_summary.items()):
            # Calculate match percentage for this component
            for start, end, name in COMPONENT_RANGES:
                if name == comp:
                    comp_size = end - start
                    match_pct = 100 * (1 - stats['bytes_changed'] / comp_size)
                    break
            else:
                match_pct = 0

            lines.append(
                f"| {comp} | {stats['regions']} | {stats['bytes_changed']:,} | {match_pct:.1f}% |"
            )

        lines.append("")

    # Diff regions detail
    if summary.regions:
        lines.extend([
            "## Diff Regions",
            "",
            "| # | Address Range | Size | Component | Type |",
            "|---|---------------|------|-----------|------|",
        ])

        for i, region in enumerate(summary.regions, 1):
            lines.append(
                f"| {i} | ${region.start_address:06X}-${region.end_address:06X} | "
                f"{region.size} | {region.component or 'Unknown'} | {region.diff_type.name} |"
            )

        lines.append("")

        # Detailed byte dumps for small regions
        lines.extend([
            "## Region Details",
            "",
        ])

        for i, region in enumerate(summary.regions, 1):
            if region.size <= 64:
                lines.extend([
                    f"### Region {i}: ${region.start_address:06X} ({region.component or 'Unknown'})",
                    "",
                    "```",
                    f"ROM1: {region.rom1_bytes.hex()}",
                    f"ROM2: {region.rom2_bytes.hex()}",
                    "```",
                    "",
                ])
            else:
                lines.extend([
                    f"### Region {i}: ${region.start_address:06X} ({region.component or 'Unknown'})",
                    "",
                    f"*{region.size} bytes changed (too large to display inline)*",
                    "",
                ])

    lines.extend([
        "---",
        f"*Generated by ROM Explorer Diff Engine*",
    ])

    return "\n".join(lines)
