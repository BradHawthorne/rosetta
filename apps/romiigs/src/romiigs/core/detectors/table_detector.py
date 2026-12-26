"""Table detector for ROM regions.

Detects jump tables, dispatch tables, and generic data tables
by looking for repeating fixed-size entries with valid addresses.
"""

from ..region_map import Region, RegionMap, RegionType, RegionSource
from .base import BaseDetector


class TableDetector(BaseDetector):
    """Detects table regions in ROM data.

    Identifies:
    - Jump tables: sequences of 16-bit or 24-bit addresses pointing to ROM
    - Dispatch tables: tool dispatch patterns with known structures
    - Data tables: repeating fixed-size entries with consistent patterns
    """

    def __init__(self, min_entries: int = 3):
        self.min_entries = min_entries

    @property
    def name(self) -> str:
        return "table"

    @property
    def priority(self) -> int:
        return 60  # After code detection

    def detect(self, data: bytes, base_address: int,
               region_map: RegionMap, **kwargs) -> list[Region]:
        min_entries = kwargs.get("min_entries", self.min_entries)
        rom_start = kwargs.get("rom_start", 0xFC0000)  # Default IIGS ROM range
        rom_end = kwargs.get("rom_end", 0x1000000)
        regions = []

        if len(data) < 4:
            return regions

        # Detect 16-bit address tables (jump tables)
        regions.extend(self._detect_word_tables(
            data, base_address, region_map, min_entries, rom_start, rom_end))

        # Detect 24-bit address tables (long jump tables)
        regions.extend(self._detect_long_tables(
            data, base_address, region_map, min_entries, rom_start, rom_end))

        return regions

    def _detect_word_tables(self, data: bytes, base_address: int,
                            region_map: RegionMap, min_entries: int,
                            rom_start: int, rom_end: int) -> list[Region]:
        """Detect tables of 16-bit addresses."""
        regions = []
        length = len(data)
        i = 0

        while i < length - 1:
            addr = base_address + i
            # Skip already classified
            if region_map.get_region_at(addr) is not None:
                i += 2
                continue

            # Check for a sequence of 16-bit values that look like addresses
            consecutive_addrs = 0
            seen_values: set[int] = set()
            j = i
            bank = base_address >> 16  # current bank

            while j + 1 < length:
                # Stop at already-classified region boundaries
                if region_map.get_region_at(base_address + j) is not None:
                    break
                if region_map.get_region_at(base_address + j + 1) is not None:
                    break

                word = data[j] | (data[j + 1] << 8)
                full_addr = (bank << 16) | word

                if rom_start <= full_addr < rom_end:
                    consecutive_addrs += 1
                    seen_values.add(word)
                    j += 2
                else:
                    break

            if (consecutive_addrs >= min_entries
                    and len(seen_values) >= 2):
                table_addr = base_address + i
                table_end = base_address + j
                regions.append(Region(
                    start=table_addr,
                    end=table_end,
                    region_type=RegionType.TABLE_JUMP,
                    source=RegionSource.AUTO_DETECTED,
                    metadata={"entry_size": 2,
                              "entry_count": consecutive_addrs},
                ))
                i = j
            else:
                i += 2

        return regions

    def _detect_long_tables(self, data: bytes, base_address: int,
                            region_map: RegionMap, min_entries: int,
                            rom_start: int, rom_end: int) -> list[Region]:
        """Detect tables of 24-bit (long) addresses."""
        regions = []
        length = len(data)
        i = 0

        while i < length - 2:
            addr = base_address + i
            if region_map.get_region_at(addr) is not None:
                i += 3
                continue

            # Check already detected word tables
            already = False
            for r in regions:
                if r.contains(addr):
                    already = True
                    break
            if already:
                i += 3
                continue

            consecutive_addrs = 0
            seen_values: set[int] = set()
            j = i

            while j + 2 < length:
                # Stop at already-classified region boundaries
                if region_map.get_region_at(base_address + j) is not None:
                    break
                if region_map.get_region_at(base_address + j + 1) is not None:
                    break
                if region_map.get_region_at(base_address + j + 2) is not None:
                    break

                long_addr = data[j] | (data[j + 1] << 8) | (data[j + 2] << 16)

                if rom_start <= long_addr < rom_end:
                    consecutive_addrs += 1
                    seen_values.add(long_addr)
                    j += 3
                else:
                    break

            if (consecutive_addrs >= min_entries
                    and len(seen_values) >= 2):
                table_addr = base_address + i
                table_end = base_address + j
                regions.append(Region(
                    start=table_addr,
                    end=table_end,
                    region_type=RegionType.TABLE_JUMP,
                    source=RegionSource.AUTO_DETECTED,
                    metadata={"entry_size": 3,
                              "entry_count": consecutive_addrs},
                ))
                i = j
            else:
                i += 3

        return regions
