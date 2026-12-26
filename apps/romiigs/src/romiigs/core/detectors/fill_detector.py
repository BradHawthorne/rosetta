"""Fill pattern detector for ROM regions.

Detects runs of identical bytes (padding, unused space, NOP sleds).
"""

from ..region_map import Region, RegionMap, RegionType, RegionSource
from .base import BaseDetector


class FillDetector(BaseDetector):
    """Detects fill/padding regions in ROM data.

    Scans for runs of identical bytes exceeding a minimum length.
    Common patterns: $00 (zero fill), $FF (erased EPROM), $EA (NOP sled).
    """

    def __init__(self, min_length: int = 8):
        self.min_length = min_length

    @property
    def name(self) -> str:
        return "fill"

    @property
    def priority(self) -> int:
        return 20  # Run early — fill is easy and authoritative

    def detect(self, data: bytes, base_address: int,
               region_map: RegionMap, **kwargs) -> list[Region]:
        min_len = kwargs.get("min_length", self.min_length)
        regions = []

        if not data:
            return regions

        i = 0
        length = len(data)

        while i < length:
            # Check if this byte starts a run
            fill_byte = data[i]
            run_start = i
            j = i + 1

            while j < length and data[j] == fill_byte:
                j += 1

            run_length = j - run_start

            if run_length >= min_len:
                # Skip if already classified by a higher-priority source
                addr = base_address + run_start
                existing = region_map.get_region_at(addr)
                if existing is None:
                    regions.append(Region(
                        start=addr,
                        end=addr + run_length,
                        region_type=RegionType.FILL,
                        source=RegionSource.AUTO_DETECTED,
                        metadata={"fill_byte": fill_byte},
                    ))

            i = j

        return regions
