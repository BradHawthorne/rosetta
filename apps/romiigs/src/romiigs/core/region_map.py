"""Region classification data model for ROM Explorer.

Provides the core data structures for classifying every byte in a ROM
as code, data, strings, tables, pointers, fill, or structures.
This is the foundation for content-aware ROM exploration and development.
"""

import bisect
from dataclasses import dataclass, field
from enum import Enum, auto
from typing import Optional


class RegionType(Enum):
    """Classification types for ROM regions."""
    UNKNOWN = auto()
    CODE = auto()
    DATA_BYTE = auto()
    DATA_WORD = auto()
    DATA_LONG = auto()
    DATA_DWORD = auto()
    STRING_ASCII = auto()
    STRING_HIGH = auto()
    STRING_PASCAL = auto()
    STRING_C = auto()
    TABLE_JUMP = auto()
    TABLE_DISPATCH = auto()
    TABLE_DATA = auto()
    POINTER = auto()
    POINTER_TABLE = auto()
    STRUCTURE = auto()
    FILL = auto()
    HEADER = auto()
    VECTOR = auto()


class RegionSource(Enum):
    """Source/authority level for a region classification.

    Higher numeric value = higher priority. When regions overlap,
    the higher-priority source wins.
    """
    AUTO_DETECTED = 10
    PLUGIN = 20
    ANNOTATION = 30
    JSON_DEFINITION = 40
    AI_ANNOTATION = 45   # AI-generated annotations (between JSON and listing)
    LISTING_FILE = 50
    USER_OVERRIDE = 60


@dataclass
class Region:
    """A classified region within a ROM.

    Represents a contiguous range of bytes with a known type.
    """
    start: int
    end: int
    region_type: RegionType
    source: RegionSource
    label: str = ""
    metadata: dict = field(default_factory=dict)

    @property
    def size(self) -> int:
        """Size of the region in bytes."""
        return self.end - self.start

    def contains(self, address: int) -> bool:
        """Check if address falls within this region."""
        return self.start <= address < self.end

    def overlaps(self, other: "Region") -> bool:
        """Check if this region overlaps with another."""
        return self.start < other.end and other.start < self.end

    def __repr__(self) -> str:
        return (f"Region(${self.start:06X}-${self.end:06X}, "
                f"{self.region_type.name}, {self.source.name}"
                f"{', ' + self.label if self.label else ''})")


class RegionMap:
    """Master map of classified regions for a ROM.

    Maintains a sorted list of non-overlapping regions. When adding
    a region that overlaps existing ones, priority is determined by
    RegionSource values (higher value = higher priority).
    """

    def __init__(self, rom_size: int):
        self._regions: list[Region] = []
        self._rom_size = rom_size
        self._starts: list[int] = []  # parallel sorted list for bisect

    @property
    def rom_size(self) -> int:
        return self._rom_size

    @property
    def region_count(self) -> int:
        return len(self._regions)

    def add_region(self, region: Region, allow_overlap: bool = False) -> bool:
        """Add a region to the map.

        Args:
            region: The region to add.
            allow_overlap: If True, higher-priority regions replace
                lower-priority overlapping regions. If False, overlapping
                regions are rejected.

        Returns:
            True if the region was added (possibly after splitting
            existing regions), False if rejected due to overlap.
        """
        if region.start >= region.end:
            return False
        if region.start < 0:
            return False

        # Find overlapping regions
        overlapping = self._find_overlapping(region)

        if not overlapping:
            self._insert_region(region)
            return True

        if not allow_overlap:
            return False

        # Handle overlaps based on priority
        new_priority = region.source.value

        # Collect regions to remove and fragments to add back
        to_remove = []
        fragments = []

        for existing in overlapping:
            existing_priority = existing.source.value

            if new_priority >= existing_priority:
                # New region wins — split or remove existing
                to_remove.append(existing)

                # Keep portion before overlap
                if existing.start < region.start:
                    fragments.append(Region(
                        start=existing.start,
                        end=region.start,
                        region_type=existing.region_type,
                        source=existing.source,
                        label=existing.label,
                        metadata=dict(existing.metadata),
                    ))

                # Keep portion after overlap
                if existing.end > region.end:
                    fragments.append(Region(
                        start=region.end,
                        end=existing.end,
                        region_type=existing.region_type,
                        source=existing.source,
                        label=existing.label,
                        metadata=dict(existing.metadata),
                    ))
            else:
                # Existing region wins — trim the new region
                if region.start < existing.start:
                    # Keep the portion of new region before existing
                    fragments.append(Region(
                        start=region.start,
                        end=existing.start,
                        region_type=region.region_type,
                        source=region.source,
                        label=region.label,
                        metadata=dict(region.metadata),
                    ))

                if region.end > existing.end:
                    # Recurse for the remaining portion after existing
                    remainder = Region(
                        start=existing.end,
                        end=region.end,
                        region_type=region.region_type,
                        source=region.source,
                        label=region.label,
                        metadata=dict(region.metadata),
                    )
                    fragments.append(remainder)

                # The overlapping portion is lost to the higher-priority existing
                region = None
                break

        # Remove displaced regions
        for r in to_remove:
            self._remove_region(r)

        # Add the new region if it wasn't fully blocked
        if region is not None:
            # Check if region was fully consumed by higher-priority existings
            # Only add if there's still space
            remaining_overlaps = self._find_overlapping(region)
            if not remaining_overlaps:
                self._insert_region(region)

        # Add fragments
        for frag in fragments:
            if frag.size > 0:
                # Fragments should not overlap anything at this point
                remaining_overlaps = self._find_overlapping(frag)
                if not remaining_overlaps:
                    self._insert_region(frag)

        return True

    def get_region_at(self, address: int) -> Optional[Region]:
        """Get the region containing the given address.

        Returns None if the address is not within any classified region.
        """
        if not self._regions:
            return None

        # Binary search for the region
        idx = bisect.bisect_right(self._starts, address) - 1
        if idx >= 0 and idx < len(self._regions):
            region = self._regions[idx]
            if region.contains(address):
                return region

        return None

    def get_regions_in_range(self, start: int, end: int) -> list[Region]:
        """Get all regions that overlap the given address range.

        Args:
            start: Start address (inclusive).
            end: End address (exclusive).

        Returns:
            List of regions overlapping [start, end).
        """
        result = []
        # Find first region that could overlap
        idx = bisect.bisect_right(self._starts, start) - 1
        if idx < 0:
            idx = 0

        while idx < len(self._regions):
            region = self._regions[idx]
            if region.start >= end:
                break
            if region.end > start:
                result.append(region)
            idx += 1

        return result

    def get_type_at(self, address: int) -> RegionType:
        """Get the region type at an address.

        Returns RegionType.UNKNOWN if the address is not classified.
        """
        region = self.get_region_at(address)
        if region:
            return region.region_type
        return RegionType.UNKNOWN

    def merge_adjacent(self, same_type_only: bool = True) -> int:
        """Merge adjacent regions with the same type and source.

        Args:
            same_type_only: If True, only merge regions with identical
                type, source, and metadata. If False, merge any adjacent
                regions with the same type regardless of source.

        Returns:
            Number of merges performed.
        """
        if len(self._regions) < 2:
            return 0

        merged_count = 0
        i = 0
        while i < len(self._regions) - 1:
            current = self._regions[i]
            next_region = self._regions[i + 1]

            can_merge = (
                current.end == next_region.start
                and current.region_type == next_region.region_type
            )

            if same_type_only:
                can_merge = can_merge and (
                    current.source == next_region.source
                    and current.metadata == next_region.metadata
                )

            if can_merge:
                # Extend current to cover next
                current.end = next_region.end
                # Keep the label from whichever has one
                if not current.label and next_region.label:
                    current.label = next_region.label
                # Remove next
                self._regions.pop(i + 1)
                self._starts.pop(i + 1)
                merged_count += 1
                # Don't increment i — check if we can merge more
            else:
                i += 1

        return merged_count

    def get_coverage_stats(self) -> dict[RegionType, int]:
        """Get byte counts by region type.

        Returns a dict mapping RegionType to the total number
        of bytes classified as that type.
        """
        stats: dict[RegionType, int] = {}
        for region in self._regions:
            rt = region.region_type
            stats[rt] = stats.get(rt, 0) + region.size
        return stats

    def get_total_classified(self) -> int:
        """Get total number of classified bytes (non-UNKNOWN)."""
        return sum(
            r.size for r in self._regions
            if r.region_type != RegionType.UNKNOWN
        )

    def get_coverage_percentage(self) -> float:
        """Get percentage of ROM that is classified."""
        if self._rom_size == 0:
            return 0.0
        classified = self.get_total_classified()
        return (classified / self._rom_size) * 100.0

    def get_unclassified_ranges(self) -> list[tuple[int, int]]:
        """Get address ranges that have no region classification.

        Returns:
            List of (start, end) tuples for unclassified ranges.
        """
        gaps = []
        prev_end = 0

        for region in self._regions:
            if region.start > prev_end:
                gaps.append((prev_end, region.start))
            prev_end = max(prev_end, region.end)

        if prev_end < self._rom_size:
            gaps.append((prev_end, self._rom_size))

        return gaps

    def clear_source(self, source: RegionSource) -> int:
        """Remove all regions from a specific source.

        Args:
            source: The source to remove.

        Returns:
            Number of regions removed.
        """
        original_count = len(self._regions)
        self._regions = [r for r in self._regions if r.source != source]
        self._starts = [r.start for r in self._regions]
        return original_count - len(self._regions)

    def clear_all(self) -> None:
        """Remove all regions."""
        self._regions.clear()
        self._starts.clear()

    def remove_region(self, region: Region) -> bool:
        """Remove a specific region from the map.

        Args:
            region: The region to remove.

        Returns:
            True if the region was found and removed, False otherwise.
        """
        try:
            idx = self._regions.index(region)
            self._regions.pop(idx)
            self._starts.pop(idx)
            return True
        except ValueError:
            return False

    def all_regions(self) -> list[Region]:
        """Return a copy of all regions."""
        return list(self._regions)

    def to_dict(self) -> dict:
        """Serialize the region map to a dictionary."""
        return {
            "rom_size": self._rom_size,
            "regions": [
                {
                    "start": region.start,
                    "end": region.end,
                    "type": region.region_type.name,
                    "source": region.source.name,
                    "label": region.label,
                    "metadata": region.metadata,
                }
                for region in self._regions
            ],
        }

    @classmethod
    def from_dict(cls, data: dict) -> "RegionMap":
        """Deserialize a region map from a dictionary."""
        rom_size = data.get("rom_size", 0)
        rmap = cls(rom_size)

        for r_data in data.get("regions", []):
            try:
                region = Region(
                    start=r_data["start"],
                    end=r_data["end"],
                    region_type=RegionType[r_data["type"]],
                    source=RegionSource[r_data["source"]],
                    label=r_data.get("label", ""),
                    metadata=r_data.get("metadata", {}),
                )
                rmap._insert_region(region)
            except (KeyError, ValueError):
                continue  # skip malformed entries

        return rmap

    # --- Internal methods ---

    def _insert_region(self, region: Region) -> None:
        """Insert a region maintaining sorted order by start address."""
        idx = bisect.bisect_left(self._starts, region.start)
        self._regions.insert(idx, region)
        self._starts.insert(idx, region.start)

    def _remove_region(self, region: Region) -> None:
        """Remove a specific region from the map."""
        try:
            idx = self._regions.index(region)
            self._regions.pop(idx)
            self._starts.pop(idx)
        except ValueError:
            pass

    def _find_overlapping(self, region: Region) -> list[Region]:
        """Find all existing regions that overlap with the given region."""
        result = []
        # Start searching from regions that could overlap
        idx = bisect.bisect_right(self._starts, region.start) - 1
        if idx < 0:
            idx = 0

        while idx < len(self._regions):
            existing = self._regions[idx]
            if existing.start >= region.end:
                break
            if existing.overlaps(region):
                result.append(existing)
            idx += 1

        return result
