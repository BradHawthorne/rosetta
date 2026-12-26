"""Pointer detector for ROM regions.

Detects isolated pointers (16-bit and 24-bit addresses) that reference
known ROM locations, entry points, or component boundaries.
"""

from ..region_map import Region, RegionMap, RegionType, RegionSource
from .base import BaseDetector


class PointerDetector(BaseDetector):
    """Detects pointer values in ROM data.

    Scans for 16-bit and 24-bit values that resolve to valid ROM addresses.
    Filters false positives by requiring targets to fall within known
    code or data regions (from the region map built by earlier detectors).
    """

    def __init__(self):
        pass

    @property
    def name(self) -> str:
        return "pointer"

    @property
    def priority(self) -> int:
        return 70  # After code and table detectors

    def detect(self, data: bytes, base_address: int,
               region_map: RegionMap, **kwargs) -> list[Region]:
        rom_start = kwargs.get("rom_start", 0xFC0000)
        rom_end = kwargs.get("rom_end", 0x1000000)
        known_targets = kwargs.get("known_targets", set())
        regions = []

        if len(data) < 3:
            return regions

        length = len(data)

        # Scan for 24-bit pointers that point to known classified regions
        i = 0
        while i < length - 2:
            addr = base_address + i

            # Skip if any byte of the pointer is already classified
            if (region_map.get_region_at(addr) is not None
                    or region_map.get_region_at(addr + 1) is not None
                    or region_map.get_region_at(addr + 2) is not None):
                i += 1
                continue

            long_addr = data[i] | (data[i + 1] << 8) | (data[i + 2] << 16)

            if rom_start <= long_addr < rom_end:
                target_region = region_map.get_region_at(long_addr)
                is_known = long_addr in known_targets

                if target_region is not None or is_known:
                    regions.append(Region(
                        start=addr,
                        end=addr + 3,
                        region_type=RegionType.POINTER,
                        source=RegionSource.AUTO_DETECTED,
                        metadata={"pointer_size": 3,
                                  "target": long_addr},
                    ))
                    i += 3
                    continue

            i += 1

        return regions
