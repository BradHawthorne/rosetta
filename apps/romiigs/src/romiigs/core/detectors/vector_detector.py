"""CPU vector detector for ROM regions.

Detects the 65816 vector tables at the top of ROM banks.
"""

from ..region_map import Region, RegionMap, RegionType, RegionSource
from .base import BaseDetector


# 65816 native mode vector offsets within a 64KB bank ($xxFFE0-$xxFFFF)
NATIVE_VECTOR_OFFSETS = {
    0xFFE4: "COP",
    0xFFE6: "BRK",
    0xFFE8: "ABORT",
    0xFFEA: "NMI",
    0xFFEE: "IRQ",
}

# 65816 emulation mode vector offsets within a 64KB bank ($xxFFF0-$xxFFFF)
EMULATION_VECTOR_OFFSETS = {
    0xFFF4: "COP_EMU",
    0xFFF8: "ABORT_EMU",
    0xFFFA: "NMI_EMU",
    0xFFFC: "RESET",
    0xFFFE: "IRQ_EMU",
}


class VectorDetector(BaseDetector):
    """Detects CPU vector table regions at the top of ROM.

    The 65816 has vector tables at offsets $FFE0-$FFFF within bank $00.
    In the Apple IIGS, bank $FF ROM contains the actual vector data
    which is shadowed to bank $00 by hardware. This detector looks
    for vectors at the end of whichever bank the data covers.
    """

    @property
    def name(self) -> str:
        return "vector"

    @property
    def priority(self) -> int:
        return 10  # Highest priority -- vectors are authoritative

    def detect(self, data: bytes, base_address: int,
               region_map: RegionMap, **kwargs) -> list[Region]:
        regions = []
        data_len = len(data)

        if data_len == 0:
            return regions

        end_address = base_address + data_len

        # Determine the bank base for the data
        # Vectors are at offsets $FFE0-$FFFF within the bank
        bank_base = base_address & 0xFF0000  # e.g., $FF0000

        # Check for native mode vectors
        for bank_offset, vec_name in NATIVE_VECTOR_OFFSETS.items():
            vec_addr = bank_base | bank_offset
            if base_address <= vec_addr < end_address:
                offset = vec_addr - base_address
                if offset + 2 <= data_len:
                    target = data[offset] | (data[offset + 1] << 8)
                    regions.append(Region(
                        start=vec_addr,
                        end=vec_addr + 2,
                        region_type=RegionType.VECTOR,
                        source=RegionSource.AUTO_DETECTED,
                        label=vec_name,
                        metadata={"target": target,
                                  "mode": "native"},
                    ))

        # Check for emulation mode vectors
        for bank_offset, vec_name in EMULATION_VECTOR_OFFSETS.items():
            vec_addr = bank_base | bank_offset
            if base_address <= vec_addr < end_address:
                offset = vec_addr - base_address
                if offset + 2 <= data_len:
                    target = data[offset] | (data[offset + 1] << 8)
                    regions.append(Region(
                        start=vec_addr,
                        end=vec_addr + 2,
                        region_type=RegionType.VECTOR,
                        source=RegionSource.AUTO_DETECTED,
                        label=vec_name,
                        metadata={"target": target,
                                  "mode": "emulation"},
                    ))

        return regions
