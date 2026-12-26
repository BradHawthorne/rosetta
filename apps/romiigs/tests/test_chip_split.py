"""Per-chip deploy splitter (Phase 2, step 1).

split_to_chips() cuts a contiguous IIgs ROM image (FC/FD/FE/FF byte order) into
per-chip 128KB flash images for a socketable modern ROM replacement (GW28R8128
class, one 39SF010 = 0x20000 per chip). The "native" chip2 order reproduces the
historical Asimov ROM 3 dumps (341-0728 FC-FD + 341-0748 FF-FE) byte-for-byte;
"canonical" is a flat contiguous cut.
"""

import pytest
from pathlib import Path

from romiigs.cli.slice_rom import (
    split_to_chips, chip_bank_layout, CHIP_SIZE, ROM_128K, ROM_256K, BANK_SIZE,
)


def _synth_256k() -> bytes:
    """256KB image: each 64KB bank filled with its bank-id byte, plus a valid
    reset vector ($FA62) at bank $FF's $FFFC (image offset 0x3FFFC)."""
    data = bytearray()
    for b in (0xFC, 0xFD, 0xFE, 0xFF):
        data += bytes([b]) * BANK_SIZE
    data[0x3FFFC] = 0x62
    data[0x3FFFD] = 0xFA
    return bytes(data)


class TestSplitToChips:
    def test_128k_single_chip(self):
        img = bytes([0xFE]) * BANK_SIZE + bytes([0xFF]) * BANK_SIZE
        chips = split_to_chips(img)
        assert len(chips) == 1
        assert chips[0] == img

    def test_256k_native_chip_order(self):
        chips = split_to_chips(_synth_256k(), "native")
        assert len(chips) == 2
        assert all(len(c) == CHIP_SIZE for c in chips)
        # chip1 = FC, FD
        assert chips[0][0] == 0xFC and chips[0][0x10000] == 0xFD
        # chip2 = FF (first half) then FE -> reset vector lands at 0x0FFFC
        assert chips[1][0] == 0xFF and chips[1][0x10000] == 0xFE
        assert chips[1][0x0FFFC:0x0FFFE] == b"\x62\xFA"

    def test_256k_canonical_flat_cut(self):
        chips = split_to_chips(_synth_256k(), "canonical")
        assert chips[0][0] == 0xFC and chips[0][0x10000] == 0xFD
        # chip2 = FE, FF -> reset vector at 0x1FFFC
        assert chips[1][0] == 0xFE and chips[1][0x10000] == 0xFF
        assert chips[1][0x1FFFC:0x1FFFE] == b"\x62\xFA"

    def test_native_and_canonical_differ(self):
        img = _synth_256k()
        assert split_to_chips(img, "native")[1] != split_to_chips(img, "canonical")[1]

    def test_round_trip_native(self):
        img = _synth_256k()
        c1, c2 = split_to_chips(img, "native")
        # reassemble FC/FD/FE/FF: chip1 + chip2's FE half + chip2's FF half
        assert c1 + c2[0x10000:] + c2[:0x10000] == img

    def test_512k_flat_chips(self):
        chips = split_to_chips(bytes(4 * CHIP_SIZE))
        assert len(chips) == 4 and all(len(c) == CHIP_SIZE for c in chips)

    def test_bad_size_raises(self):
        with pytest.raises(ValueError):
            split_to_chips(bytes(100_000))

    def test_bad_order_raises(self):
        with pytest.raises(ValueError):
            split_to_chips(_synth_256k(), "sideways")

    def test_chip_bank_layout(self):
        assert chip_bank_layout(ROM_128K) == [["FE", "FF"]]
        assert chip_bank_layout(ROM_256K, "native") == [["FC", "FD"], ["FF", "FE"]]
        assert chip_bank_layout(ROM_256K, "canonical") == [["FC", "FD"], ["FE", "FF"]]


# Opt-in: when the real Asimov ROM 3 chip dumps are on disk, prove the "native"
# split reproduces them byte-for-byte. Skips cleanly when they are absent.
# Anchored on this file's location (not the CWD) so the fixture resolves the same
# way regardless of where pytest is invoked from.
_ROMPROJ = Path(__file__).resolve().parent / "fixtures" / "romproj"
_C1 = _ROMPROJ / "Apple IIGS ROM 3 Banks FC-FD - 341-0728.bin"
_C2 = _ROMPROJ / "Apple IIGS ROM 3 Banks FF-FE - 341-0748.bin"


@pytest.mark.skipif(not (_C1.exists() and _C2.exists()),
                    reason="real Asimov ROM 3 chip dumps not present")
def test_native_split_matches_real_asimov_dumps():
    c1, c2 = _C1.read_bytes(), _C2.read_bytes()
    FC, FD = c1[:0x10000], c1[0x10000:]
    FF, FE = c2[:0x10000], c2[0x10000:]   # 341-0748 is FF-first (empirically verified)
    contiguous = FC + FD + FE + FF
    chips = split_to_chips(contiguous, "native")
    assert chips[0] == c1   # 341-0728 FC-FD
    assert chips[1] == c2   # 341-0748 FF-FE
