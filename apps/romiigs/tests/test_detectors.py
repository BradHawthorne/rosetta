"""Tests for ROM region detectors and detection engine."""

import pytest
from romiigs.core.region_map import (
    RegionType, RegionSource, Region, RegionMap,
)
from romiigs.core.detectors.fill_detector import FillDetector
from romiigs.core.detectors.string_detector import StringDetector
from romiigs.core.detectors.code_detector import CodeDetector
from romiigs.core.detectors.table_detector import TableDetector
from romiigs.core.detectors.pointer_detector import PointerDetector
from romiigs.core.detectors.vector_detector import VectorDetector
from romiigs.core.detection_engine import DetectionEngine


# --- Fill Detector Tests ---

class TestFillDetector:
    """Tests for FillDetector."""

    def setup_method(self):
        self.detector = FillDetector(min_length=4)

    def test_detect_zero_fill(self):
        data = bytes(16)  # 16 zero bytes
        rm = RegionMap(16)
        regions = self.detector.detect(data, 0, rm)
        assert len(regions) == 1
        assert regions[0].region_type == RegionType.FILL
        assert regions[0].metadata["fill_byte"] == 0x00
        assert regions[0].size == 16

    def test_detect_ff_fill(self):
        data = b'\xFF' * 12
        rm = RegionMap(12)
        regions = self.detector.detect(data, 0x1000, rm)
        assert len(regions) == 1
        assert regions[0].start == 0x1000
        assert regions[0].end == 0x100C
        assert regions[0].metadata["fill_byte"] == 0xFF

    def test_detect_ea_nop_sled(self):
        data = b'\xEA' * 10  # NOP sled
        rm = RegionMap(10)
        regions = self.detector.detect(data, 0, rm)
        assert len(regions) == 1
        assert regions[0].metadata["fill_byte"] == 0xEA

    def test_below_min_length(self):
        data = b'\x00\x00\x00'  # Only 3 bytes, min is 4
        rm = RegionMap(3)
        regions = self.detector.detect(data, 0, rm)
        assert len(regions) == 0

    def test_mixed_data(self):
        data = b'\x00' * 8 + b'\x12\x34' + b'\xFF' * 6
        rm = RegionMap(len(data))
        regions = self.detector.detect(data, 0, rm)
        assert len(regions) == 2
        assert regions[0].metadata["fill_byte"] == 0x00
        assert regions[1].metadata["fill_byte"] == 0xFF

    def test_skips_already_classified(self):
        data = b'\x00' * 16
        rm = RegionMap(16)
        rm.add_region(Region(start=0, end=16, region_type=RegionType.CODE,
                             source=RegionSource.LISTING_FILE))
        regions = self.detector.detect(data, 0, rm)
        assert len(regions) == 0

    def test_empty_data(self):
        rm = RegionMap(0)
        regions = self.detector.detect(b'', 0, rm)
        assert len(regions) == 0

    def test_custom_min_length(self):
        data = b'\x00' * 20
        rm = RegionMap(20)
        regions = self.detector.detect(data, 0, rm, min_length=25)
        assert len(regions) == 0  # 20 < 25

    def test_multiple_fills_with_gaps(self):
        data = b'\x00' * 8 + b'\x12' + b'\xFF' * 8 + b'\x34' + b'\xAA' * 8
        rm = RegionMap(len(data))
        regions = self.detector.detect(data, 0, rm)
        assert len(regions) == 3


# --- String Detector Tests ---

class TestStringDetector:
    """Tests for StringDetector."""

    def setup_method(self):
        self.detector = StringDetector(min_length=4)

    def test_detect_c_string(self):
        data = b'Hello World\x00'
        rm = RegionMap(len(data))
        regions = self.detector.detect(data, 0, rm)
        # Should find a C string
        c_strings = [r for r in regions if r.region_type == RegionType.STRING_C]
        assert len(c_strings) == 1
        assert c_strings[0].metadata["text"] == "Hello World"

    def test_detect_ascii_run(self):
        data = b'ABCDEFGH'  # No null terminator
        rm = RegionMap(len(data))
        regions = self.detector.detect(data, 0, rm)
        ascii_regions = [r for r in regions
                         if r.region_type in (RegionType.STRING_ASCII,
                                              RegionType.STRING_C)]
        assert len(ascii_regions) >= 1

    def test_detect_high_ascii(self):
        # "HELLO" with bit 7 set
        data = bytes([0xC8, 0xC5, 0xCC, 0xCC, 0xCF])
        rm = RegionMap(len(data))
        regions = self.detector.detect(data, 0, rm)
        high = [r for r in regions if r.region_type == RegionType.STRING_HIGH]
        assert len(high) == 1
        assert high[0].metadata["text"] == "HELLO"

    def test_detect_pascal_string(self):
        data = b'\x05Hello'  # Length byte + 5 chars
        rm = RegionMap(len(data))
        regions = self.detector.detect(data, 0, rm)
        pascal = [r for r in regions if r.region_type == RegionType.STRING_PASCAL]
        assert len(pascal) == 1
        assert pascal[0].metadata["text"] == "Hello"

    def test_below_min_length(self):
        data = b'ABC\x00'  # Only 3 chars
        rm = RegionMap(len(data))
        regions = self.detector.detect(data, 0, rm)
        strings = [r for r in regions
                   if r.region_type in (RegionType.STRING_ASCII,
                                        RegionType.STRING_C)]
        assert len(strings) == 0

    def test_empty_data(self):
        rm = RegionMap(0)
        regions = self.detector.detect(b'', 0, rm)
        assert len(regions) == 0

    def test_skips_already_classified(self):
        data = b'Hello World\x00'
        rm = RegionMap(len(data))
        rm.add_region(Region(start=0, end=len(data), region_type=RegionType.CODE,
                             source=RegionSource.LISTING_FILE))
        regions = self.detector.detect(data, 0, rm)
        assert len(regions) == 0

    def test_multiple_strings(self):
        data = b'First\x00' + b'\x00' * 4 + b'Second\x00'
        rm = RegionMap(len(data))
        regions = self.detector.detect(data, 0, rm)
        c_strings = [r for r in regions if r.region_type == RegionType.STRING_C]
        assert len(c_strings) == 2

    def test_string_with_base_address(self):
        data = b'Test string\x00'
        rm = RegionMap(len(data))
        regions = self.detector.detect(data, 0xFF0000, rm)
        assert len(regions) >= 1
        assert regions[0].start >= 0xFF0000


# --- Code Detector Tests ---

class TestCodeDetector:
    """Tests for CodeDetector."""

    def setup_method(self):
        self.detector = CodeDetector()

    def test_detect_simple_code(self):
        # NOP NOP RTS
        data = b'\xEA\xEA\x60'
        rm = RegionMap(len(data))
        regions = self.detector.detect(data, 0, rm, entry_points=[0])
        assert len(regions) >= 1
        total_code = sum(r.size for r in regions)
        assert total_code == 3

    def test_detect_branch(self):
        # BRA +2 (skip 2 bytes), NOP, NOP, RTS
        # BRA opcode=$80, offset=2
        data = b'\x80\x02\xEA\xEA\xEA\x60'
        rm = RegionMap(len(data))
        regions = self.detector.detect(data, 0, rm, entry_points=[0])
        code_bytes = set()
        for r in regions:
            for a in range(r.start, r.end):
                code_bytes.add(a)
        # BRA at 0,1; target at 4 (NOP),5 (RTS) — skips bytes 2,3
        assert 0 in code_bytes  # BRA opcode
        assert 1 in code_bytes  # BRA operand
        assert 4 in code_bytes  # NOP (branch target)
        assert 5 in code_bytes  # RTS

    def test_detect_conditional_branch(self):
        # BEQ +2, NOP, RTS, NOP, RTS
        # BEQ opcode=$F0, offset=2
        data = b'\xF0\x02\xEA\x60\xEA\x60'
        rm = RegionMap(len(data))
        regions = self.detector.detect(data, 0, rm, entry_points=[0])
        code_bytes = set()
        for r in regions:
            for a in range(r.start, r.end):
                code_bytes.add(a)
        # Both paths should be followed
        assert 0 in code_bytes  # BEQ
        assert 2 in code_bytes  # NOP (fall through)
        assert 3 in code_bytes  # RTS (fall through)
        assert 4 in code_bytes  # NOP (branch target)
        assert 5 in code_bytes  # RTS (branch target)

    def test_detect_jsr(self):
        # JSR $0005, RTS, NOP, RTS
        data = b'\x20\x05\x00\x60\x00\xEA\x60'
        rm = RegionMap(len(data))
        regions = self.detector.detect(data, 0, rm, entry_points=[0])
        code_bytes = set()
        for r in regions:
            for a in range(r.start, r.end):
                code_bytes.add(a)
        # JSR at 0-2, RTS at 3 (return from call), NOP at 5, RTS at 6
        assert 0 in code_bytes
        assert 3 in code_bytes  # RTS after JSR returns
        assert 5 in code_bytes  # NOP (call target)
        assert 6 in code_bytes  # RTS (in subroutine)

    def test_flag_context_propagates_through_linear_code(self):
        """Flag-tracking sanity: a linear REP → 16-bit LDA → SEP →
        8-bit LDA → RTS sequence must classify every byte as code.

        This exercises the per-branch flag threading added in Phase
        4.1 (the work_queue now carries (addr, m, x, e) tuples so
        REP/SEP/XCE mutations on one path don't corrupt other paths).
        Ground-truth byte count is the only way to confirm operand
        sizes were computed with the correct flag state at each
        step — if any flag is wrong, the instruction-size math
        consumes the wrong number of bytes and the classification
        fragments.
        """
        data = bytes([
            0xC2, 0x30,              # REP #$30  → M=0, X=0
            0xA9, 0xFF, 0xFF,        # LDA #$FFFF (3 bytes because M=0)
            0xE2, 0x30,              # SEP #$30  → M=1, X=1
            0xA9, 0xFF,              # LDA #$FF (2 bytes because M=1)
            0x60,                    # RTS
        ])
        rm = RegionMap(len(data))
        regions = self.detector.detect(data, 0, rm, entry_points=[0])
        code_bytes = set()
        for r in regions:
            for a in range(r.start, r.end):
                code_bytes.add(a)
        assert code_bytes == set(range(len(data))), (
            f"Expected all {len(data)} bytes classified as code after "
            f"REP→LDA→SEP→LDA→RTS; got {sorted(code_bytes)}"
        )

    def test_no_entry_points(self):
        data = b'\xEA\xEA\x60'
        rm = RegionMap(len(data))
        regions = self.detector.detect(data, 0, rm)
        # No entry points and no vectors in range → no code detected
        assert len(regions) == 0

    def test_skips_classified_non_code(self):
        data = b'\xEA\xEA\x60'
        rm = RegionMap(len(data))
        rm.add_region(Region(start=0, end=3, region_type=RegionType.STRING_ASCII,
                             source=RegionSource.AUTO_DETECTED))
        regions = self.detector.detect(data, 0, rm, entry_points=[0])
        assert len(regions) == 0

    def test_empty_data(self):
        rm = RegionMap(0)
        regions = self.detector.detect(b'', 0, rm, entry_points=[0])
        assert len(regions) == 0

    def test_with_base_address(self):
        # NOP, RTS at base $FF0000
        data = b'\xEA\x60'
        rm = RegionMap(len(data))
        regions = self.detector.detect(data, 0xFF0000, rm,
                                       entry_points=[0xFF0000])
        assert len(regions) >= 1
        assert regions[0].start >= 0xFF0000

    def test_rep_sep_flag_tracking(self):
        # REP #$30 (16-bit M and X), LDA #$1234, RTS
        # REP=$C2 $30, LDA_IMM=$A9 $34 $12 (2-byte immediate), RTS=$60
        data = b'\xC2\x30\xA9\x34\x12\x60'
        rm = RegionMap(len(data))
        regions = self.detector.detect(data, 0, rm, entry_points=[0])
        code_bytes = set()
        for r in regions:
            for a in range(r.start, r.end):
                code_bytes.add(a)
        # All 6 bytes should be code
        assert len(code_bytes) == 6

    def test_max_instructions_limit(self):
        # Create a long NOP chain
        data = b'\xEA' * 100 + b'\x60'
        rm = RegionMap(len(data))
        detector = CodeDetector(max_instructions=10)
        regions = detector.detect(data, 0, rm, entry_points=[0])
        code_bytes = set()
        for r in regions:
            for a in range(r.start, r.end):
                code_bytes.add(a)
        # Should stop at 10 instructions (10 NOPs)
        assert len(code_bytes) == 10

    def test_absolute_jsr_carries_bank_at_rom_base(self):
        """Absolute JSR/JMP targets must inherit the program bank so
        intra-bank recursive descent works at a real ROM base.

        Regression for the bug where ABSOLUTE targets dropped the bank
        (returned only the low 16 bits): at base $FF0000 a `JSR $8000`
        computed target $008000, which is below base_address and gets
        discarded, so the subroutine body is never discovered as code.
        With the bank carried, the target is $FF8000 and is reached.
        """
        data = bytearray(0x10000)  # full 64KB bank at $FF0000
        # Entry: JSR $8000 ; RTS
        data[0x0000] = 0x20        # JSR abs
        data[0x0001] = 0x00        # low
        data[0x0002] = 0x80        # high → $8000 (bank carried → $FF8000)
        data[0x0003] = 0x60        # RTS
        # Subroutine body at bank offset $8000: NOP ; RTS
        data[0x8000] = 0xEA        # NOP
        data[0x8001] = 0x60        # RTS
        rm = RegionMap(len(data))
        regions = self.detector.detect(bytes(data), 0xFF0000, rm,
                                       entry_points=[0xFF0000])
        code_bytes = set()
        for r in regions:
            for a in range(r.start, r.end):
                code_bytes.add(a)
        # The JSR target body must be discovered as code.
        assert 0xFF8000 in code_bytes, (
            "JSR target subroutine not discovered — absolute target "
            "dropped the program bank at ROM base $FF0000"
        )
        assert 0xFF8001 in code_bytes  # RTS in the subroutine

    def test_reset_vector_seeded_at_rom_base(self):
        """The reset/interrupt vectors live at the top of the program
        bank ($FFFFFC at base $FF0000), not at $00FFFC.  They must be
        seeded there and their targets placed into the same bank so the
        code they point at is discovered even with no explicit entry
        points.
        """
        data = bytearray(0x10000)  # full 64KB bank at $FF0000
        # RESET vector at bank offset $FFFC → $9000 (bank carried → $FF9000)
        data[0xFFFC] = 0x00
        data[0xFFFD] = 0x90
        # Reset handler at bank offset $9000: NOP ; RTS
        data[0x9000] = 0xEA        # NOP
        data[0x9001] = 0x60        # RTS
        rm = RegionMap(len(data))
        # No explicit entry points — discovery must come from the vector.
        regions = self.detector.detect(bytes(data), 0xFF0000, rm)
        code_bytes = set()
        for r in regions:
            for a in range(r.start, r.end):
                code_bytes.add(a)
        assert 0xFF9000 in code_bytes, (
            "RESET handler not discovered — vector not seeded at the "
            "program-bank base ($FFFFFC) for a ROM at $FF0000"
        )
        assert 0xFF9001 in code_bytes  # RTS in the reset handler

    def test_no_vector_seed_for_non_ff_bank(self):
        """CPU vectors physically exist ONLY in bank $FF (the top bank of
        the ROM image).  romiigs analyzes ROMs one bank at a time, so a
        non-$FF single-bank analysis (e.g. base $FE0000) must NOT seed
        vectors from its own top page ($FEFFFC): those bytes are ordinary
        ROM, not CPU vectors, and treating them as vector pointers injects
        false code sources.

        Regression for `bank_base = base_address & 0xFF0000`, which seeded
        every analyzed bank's top page as a vector table.  With that bug a
        bogus pointer at $FEFFFC → $FE9000 would be followed and the byte
        there misclassified as code.  With the fix (seed only when the top
        bank of the image is $FF) nothing is discovered.
        """
        data = bytearray(0x10000)  # full 64KB bank at $FE0000 (NOT bank $FF)
        # A pointer that LOOKS like a RESET vector at this bank's top page.
        # $FEFFFC → $9000 (would be carried to $FE9000 by the buggy seeder).
        data[0xFFFC] = 0x00
        data[0xFFFD] = 0x90
        # Plausible-looking code at bank offset $9000: NOP ; RTS.  It must
        # stay UNDISCOVERED because no real vector or entry point reaches it.
        data[0x9000] = 0xEA        # NOP
        data[0x9001] = 0x60        # RTS
        rm = RegionMap(len(data))
        # No explicit entry points — the only possible source is the
        # (bogus) top-page pointer, which the fix must ignore.
        regions = self.detector.detect(bytes(data), 0xFE0000, rm)
        code_bytes = set()
        for r in regions:
            for a in range(r.start, r.end):
                code_bytes.add(a)
        assert 0xFE9000 not in code_bytes, (
            "Bogus vector seeded for bank $FE — CPU vectors must only be "
            "seeded when the image top bank is $FF"
        )
        assert 0xFEFFFC not in code_bytes  # the fake vector page itself
        assert regions == [], (
            "A non-$FF single-bank analysis with no entry points must "
            f"discover no code; got {regions}"
        )


# --- Table Detector Tests ---

class TestTableDetector:
    """Tests for TableDetector."""

    def setup_method(self):
        self.detector = TableDetector(min_entries=3)

    def test_detect_word_table(self):
        # 4 entries of 16-bit addresses in ROM range
        # Addresses: $FC00, $FC10, $FC20, $FC30 (within bank $FC)
        data = b'\x00\xFC\x10\xFC\x20\xFC\x30\xFC'
        rm = RegionMap(len(data))
        regions = self.detector.detect(data, 0xFC0000, rm,
                                       rom_start=0xFC0000, rom_end=0xFD0000)
        jump_tables = [r for r in regions if r.region_type == RegionType.TABLE_JUMP]
        assert len(jump_tables) >= 1
        assert jump_tables[0].metadata["entry_size"] == 2

    def test_detect_long_table(self):
        # 3 entries of 24-bit addresses
        data = (b'\x00\x00\xFC'  # $FC0000
                b'\x00\x10\xFC'  # $FC1000
                b'\x00\x20\xFC')  # $FC2000
        rm = RegionMap(len(data))
        regions = self.detector.detect(data, 0, rm,
                                       rom_start=0xFC0000, rom_end=0xFD0000)
        long_tables = [r for r in regions
                       if r.region_type == RegionType.TABLE_JUMP
                       and r.metadata.get("entry_size") == 3]
        assert len(long_tables) >= 1

    def test_below_min_entries(self):
        # Only 2 entries
        data = b'\x00\xFC\x10\xFC'
        rm = RegionMap(len(data))
        regions = self.detector.detect(data, 0xFC0000, rm,
                                       rom_start=0xFC0000, rom_end=0xFD0000)
        assert len(regions) == 0

    def test_non_rom_addresses(self):
        # Addresses outside ROM range
        data = b'\x00\x00\x00\x00\x00\x00'
        rm = RegionMap(len(data))
        regions = self.detector.detect(data, 0, rm,
                                       rom_start=0xFC0000, rom_end=0xFD0000)
        jump_tables = [r for r in regions if r.region_type == RegionType.TABLE_JUMP]
        assert len(jump_tables) == 0

    def test_empty_data(self):
        rm = RegionMap(0)
        regions = self.detector.detect(b'', 0, rm)
        assert len(regions) == 0

    def test_skips_already_classified(self):
        data = b'\x00\xFC\x10\xFC\x20\xFC\x30\xFC'
        rm = RegionMap(len(data))
        rm.add_region(Region(start=0xFC0000, end=0xFC0008,
                             region_type=RegionType.CODE,
                             source=RegionSource.LISTING_FILE))
        regions = self.detector.detect(data, 0xFC0000, rm,
                                       rom_start=0xFC0000, rom_end=0xFD0000)
        assert len(regions) == 0


# --- Pointer Detector Tests ---

class TestPointerDetector:
    """Tests for PointerDetector."""

    def setup_method(self):
        self.detector = PointerDetector()

    def test_detect_pointer_to_known_region(self):
        # 24-bit pointer: $FC0000 (little-endian: 00 00 FC)
        data = b'\x00\x00\xFC'
        rm = RegionMap(0x40000)
        # Add a known region at the target
        rm.add_region(Region(start=0xFC0000, end=0xFC1000,
                             region_type=RegionType.CODE,
                             source=RegionSource.AUTO_DETECTED))
        regions = self.detector.detect(data, 0, rm,
                                       rom_start=0xFC0000, rom_end=0x1000000)
        ptrs = [r for r in regions if r.region_type == RegionType.POINTER]
        assert len(ptrs) == 1
        assert ptrs[0].metadata["target"] == 0xFC0000

    def test_no_detect_without_known_target(self):
        data = b'\x00\x00\xFC'
        rm = RegionMap(3)
        # No known regions at target
        regions = self.detector.detect(data, 0, rm,
                                       rom_start=0xFC0000, rom_end=0x1000000)
        assert len(regions) == 0

    def test_detect_pointer_to_known_target(self):
        data = b'\x00\x10\xFE'
        rm = RegionMap(3)
        regions = self.detector.detect(data, 0, rm,
                                       rom_start=0xFC0000, rom_end=0x1000000,
                                       known_targets={0xFE1000})
        ptrs = [r for r in regions if r.region_type == RegionType.POINTER]
        assert len(ptrs) == 1

    def test_empty_data(self):
        rm = RegionMap(0)
        regions = self.detector.detect(b'', 0, rm)
        assert len(regions) == 0

    def test_skips_already_classified(self):
        data = b'\x00\x00\xFC'
        rm = RegionMap(3)
        rm.add_region(Region(start=0, end=3, region_type=RegionType.CODE,
                             source=RegionSource.LISTING_FILE))
        rm.add_region(Region(start=0xFC0000, end=0xFC1000,
                             region_type=RegionType.CODE,
                             source=RegionSource.AUTO_DETECTED))
        regions = self.detector.detect(data, 0, rm,
                                       rom_start=0xFC0000, rom_end=0x1000000)
        assert len(regions) == 0


# --- Vector Detector Tests ---

class TestVectorDetector:
    """Tests for VectorDetector."""

    def setup_method(self):
        self.detector = VectorDetector()

    def test_detect_reset_vector(self):
        # Place RESET vector at $FFFC within bank data
        # Data starts at $FF0000, so $FFFC is at offset $FFFC
        data = bytearray(0x10000)  # full 64KB bank
        # RESET vector at $FFFC: points to $FF00
        data[0xFFFC] = 0x00
        data[0xFFFD] = 0xFF
        rm = RegionMap(len(data))
        regions = self.detector.detect(bytes(data), 0xFF0000, rm)
        reset_vecs = [r for r in regions if r.label == "RESET"]
        assert len(reset_vecs) == 1
        assert reset_vecs[0].metadata["target"] == 0xFF00

    def test_detect_nmi_vector(self):
        data = bytearray(0x10000)
        data[0xFFFA] = 0x50
        data[0xFFFB] = 0x80
        rm = RegionMap(len(data))
        regions = self.detector.detect(bytes(data), 0xFF0000, rm)
        nmi_vecs = [r for r in regions if r.label == "NMI_EMU"]
        assert len(nmi_vecs) == 1
        assert nmi_vecs[0].metadata["target"] == 0x8050

    def test_detect_native_irq(self):
        data = bytearray(0x10000)
        data[0xFFEE] = 0x00
        data[0xFFEF] = 0x10
        rm = RegionMap(len(data))
        regions = self.detector.detect(bytes(data), 0xFF0000, rm)
        irq_vecs = [r for r in regions if r.label == "IRQ"]
        assert len(irq_vecs) == 1

    def test_no_vectors_outside_range(self):
        data = b'\x00' * 256  # Small data, no vectors in range
        rm = RegionMap(256)
        regions = self.detector.detect(data, 0, rm)
        assert len(regions) == 0

    def test_vector_region_type(self):
        data = bytearray(0x10000)
        data[0xFFFC] = 0x00
        data[0xFFFD] = 0x80
        rm = RegionMap(len(data))
        regions = self.detector.detect(bytes(data), 0xFF0000, rm)
        for r in regions:
            assert r.region_type == RegionType.VECTOR


# --- Detection Engine Tests ---

class TestDetectionEngine:
    """Tests for the DetectionEngine orchestrator."""

    def test_create_engine(self):
        data = b'\x00' * 256
        engine = DetectionEngine(data, base_address=0)
        assert engine.rom_data == data
        assert engine.base_address == 0
        assert len(engine.detectors) == 6

    def test_detector_names(self):
        engine = DetectionEngine(b'\x00', base_address=0)
        names = engine.get_detector_names()
        assert "vector" in names
        assert "fill" in names
        assert "string" in names
        assert "code" in names
        assert "table" in names
        assert "pointer" in names

    def test_detectors_sorted_by_priority(self):
        engine = DetectionEngine(b'\x00', base_address=0)
        priorities = [d.priority for d in engine.detectors]
        assert priorities == sorted(priorities)

    def test_run_all_basic(self):
        # Data with a fill region and a string
        data = b'\x00' * 16 + b'Hello World\x00' + b'\xFF' * 16
        engine = DetectionEngine(data, base_address=0)
        result = engine.run_all()
        assert result.region_count > 0
        # Should have fill and string regions
        stats = result.get_coverage_stats()
        assert RegionType.FILL in stats

    def test_run_all_with_progress(self):
        data = b'\x00' * 16
        engine = DetectionEngine(data, base_address=0)
        progress_log = []
        engine.run_all(progress_callback=lambda name, frac: progress_log.append((name, frac)))
        assert len(progress_log) == 7  # 6 detectors + "complete"
        assert progress_log[-1] == ("complete", 1.0)

    def test_run_single(self):
        data = b'\x00' * 16
        engine = DetectionEngine(data, base_address=0)
        engine.run_single("fill")
        stats = engine.region_map.get_coverage_stats()
        assert RegionType.FILL in stats

    def test_run_single_invalid_name(self):
        engine = DetectionEngine(b'\x00', base_address=0)
        with pytest.raises(ValueError, match="Unknown detector"):
            engine.run_single("nonexistent")

    def test_get_detector(self):
        engine = DetectionEngine(b'\x00', base_address=0)
        d = engine.get_detector("fill")
        assert d is not None
        assert d.name == "fill"

    def test_clear_auto_detected(self):
        data = b'\x00' * 16
        engine = DetectionEngine(data, base_address=0)
        engine.run_all()
        assert engine.region_map.region_count > 0
        removed = engine.clear_auto_detected()
        assert removed > 0
        assert engine.region_map.region_count == 0

    def test_preserves_existing_regions(self):
        data = b'\x00' * 16
        rm = RegionMap(16)
        rm.add_region(Region(start=0, end=4, region_type=RegionType.CODE,
                             source=RegionSource.LISTING_FILE))
        engine = DetectionEngine(data, base_address=0, region_map=rm)
        engine.run_all()
        # The listing file region should still be there
        assert rm.get_type_at(0) == RegionType.CODE
