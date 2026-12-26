"""String detector for ROM regions.

Detects ASCII, high-ASCII, Pascal, and C-style strings in ROM data.
"""

from ..region_map import Region, RegionMap, RegionType, RegionSource
from .base import BaseDetector


class StringDetector(BaseDetector):
    """Detects string regions in ROM data.

    Supports four string types:
    - ASCII: printable characters $20-$7E
    - High-ASCII: Apple II style with bit 7 set ($A0-$FE)
    - Pascal: length-prefixed (first byte = string length)
    - C-style: null-terminated
    """

    def __init__(self, min_length: int = 4):
        self.min_length = min_length

    @property
    def name(self) -> str:
        return "string"

    @property
    def priority(self) -> int:
        return 30  # After fill, before code

    def detect(self, data: bytes, base_address: int,
               region_map: RegionMap, **kwargs) -> list[Region]:
        min_len = kwargs.get("min_length", self.min_length)
        regions = []

        if not data:
            return regions

        # Detect C strings (null-terminated ASCII)
        regions.extend(self._detect_c_strings(data, base_address, region_map, min_len))

        # Detect Pascal strings (length-prefixed)
        regions.extend(self._detect_pascal_strings(data, base_address, region_map, min_len))

        # Detect high-ASCII strings
        regions.extend(self._detect_high_ascii(data, base_address, region_map, min_len))

        # Detect plain ASCII runs (not already captured)
        regions.extend(self._detect_ascii_runs(data, base_address, region_map, min_len, regions))

        return regions

    def _is_printable_ascii(self, b: int) -> bool:
        """Check if byte is printable ASCII ($20-$7E)."""
        return 0x20 <= b <= 0x7E

    def _is_high_ascii(self, b: int) -> bool:
        """Check if byte is high-ASCII ($A0-$FE)."""
        return 0xA0 <= b <= 0xFE

    def _is_already_covered(self, addr: int, region_map: RegionMap,
                            new_regions: list[Region] = None) -> bool:
        """Check if address is already classified."""
        if region_map.get_region_at(addr) is not None:
            return True
        if new_regions:
            for r in new_regions:
                if r.contains(addr):
                    return True
        return False

    def _detect_c_strings(self, data: bytes, base_address: int,
                          region_map: RegionMap, min_len: int) -> list[Region]:
        """Detect null-terminated ASCII strings."""
        regions = []
        i = 0
        length = len(data)

        while i < length:
            addr = base_address + i
            if self._is_already_covered(addr, region_map):
                i += 1
                continue

            # Look for a run of printable ASCII followed by $00
            if not self._is_printable_ascii(data[i]):
                i += 1
                continue

            j = i
            while j < length and self._is_printable_ascii(data[j]):
                j += 1

            str_len = j - i

            # Check for null terminator
            if str_len >= min_len and j < length and data[j] == 0x00:
                regions.append(Region(
                    start=addr,
                    end=base_address + j + 1,  # include null terminator
                    region_type=RegionType.STRING_C,
                    source=RegionSource.AUTO_DETECTED,
                    metadata={"encoding": "ascii",
                              "text": data[i:j].decode("ascii", errors="replace")},
                ))
                i = j + 1
            else:
                i = j if j > i else i + 1

        return regions

    def _detect_pascal_strings(self, data: bytes, base_address: int,
                               region_map: RegionMap, min_len: int) -> list[Region]:
        """Detect length-prefixed Pascal strings."""
        regions = []
        i = 0
        length = len(data)

        while i < length - 1:
            addr = base_address + i
            if self._is_already_covered(addr, region_map):
                i += 1
                continue

            str_len_byte = data[i]
            if str_len_byte < min_len or str_len_byte > 255:
                i += 1
                continue

            # Check if the remaining bytes are all printable ASCII
            if i + 1 + str_len_byte > length:
                i += 1
                continue

            all_printable = all(
                self._is_printable_ascii(data[i + 1 + k])
                for k in range(str_len_byte)
            )

            if all_printable:
                total_size = 1 + str_len_byte  # length byte + string
                regions.append(Region(
                    start=addr,
                    end=addr + total_size,
                    region_type=RegionType.STRING_PASCAL,
                    source=RegionSource.AUTO_DETECTED,
                    metadata={"encoding": "ascii",
                              "text": data[i + 1:i + 1 + str_len_byte].decode(
                                  "ascii", errors="replace")},
                ))
                i += total_size
            else:
                i += 1

        return regions

    def _detect_high_ascii(self, data: bytes, base_address: int,
                           region_map: RegionMap, min_len: int) -> list[Region]:
        """Detect high-ASCII strings (bit 7 set, Apple II convention)."""
        regions = []
        i = 0
        length = len(data)

        while i < length:
            addr = base_address + i
            if self._is_already_covered(addr, region_map):
                i += 1
                continue

            if not self._is_high_ascii(data[i]):
                i += 1
                continue

            j = i
            while j < length and self._is_high_ascii(data[j]):
                j += 1

            run_len = j - i
            if run_len >= min_len:
                # Convert to normal ASCII for display
                text = bytes(b & 0x7F for b in data[i:j]).decode("ascii", errors="replace")
                regions.append(Region(
                    start=addr,
                    end=base_address + j,
                    region_type=RegionType.STRING_HIGH,
                    source=RegionSource.AUTO_DETECTED,
                    metadata={"encoding": "high_ascii", "text": text},
                ))
                i = j
            else:
                i += 1

        return regions

    def _detect_ascii_runs(self, data: bytes, base_address: int,
                           region_map: RegionMap, min_len: int,
                           existing_new: list[Region]) -> list[Region]:
        """Detect plain ASCII runs not already captured by other detectors."""
        regions = []
        i = 0
        length = len(data)

        while i < length:
            addr = base_address + i
            if self._is_already_covered(addr, region_map, existing_new):
                i += 1
                continue

            if not self._is_printable_ascii(data[i]):
                i += 1
                continue

            j = i
            while j < length and self._is_printable_ascii(data[j]):
                j += 1

            run_len = j - i
            if run_len >= min_len:
                text = data[i:j].decode("ascii", errors="replace")
                regions.append(Region(
                    start=addr,
                    end=base_address + j,
                    region_type=RegionType.STRING_ASCII,
                    source=RegionSource.AUTO_DETECTED,
                    metadata={"encoding": "ascii", "text": text},
                ))
                i = j
            else:
                i = j if j > i else i + 1

        return regions
