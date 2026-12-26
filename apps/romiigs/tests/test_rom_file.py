"""Tests for rom_file.py - ROM file loading and parsing."""

import pytest
from pathlib import Path

from romiigs.core.rom_file import (
    RomFile, RomType, BankId, Bank, BankOrderInfo,
    ROM_128K, ROM_256K, BANK_SIZE
)


class TestBankClass:
    """Tests for the Bank dataclass."""

    def test_bank_creation(self, sample_rom_data):
        """Test creating a bank with valid data."""
        bank_data = sample_rom_data[0x30000:0x40000]  # Bank $FF
        bank = Bank(bank_id=BankId.FF, data=bank_data, offset=0x30000)

        assert bank.bank_id == BankId.FF
        assert len(bank.data) == BANK_SIZE
        assert bank.offset == 0x30000

    def test_bank_address(self):
        """Test bank base address calculation."""
        data = bytes(BANK_SIZE)

        bank_ff = Bank(bank_id=BankId.FF, data=data, offset=0)
        assert bank_ff.address == 0xFF0000

        bank_fc = Bank(bank_id=BankId.FC, data=data, offset=0)
        assert bank_fc.address == 0xFC0000

    def test_bank_read8(self, sample_rom_data):
        """Test reading a single byte."""
        bank_data = sample_rom_data[0x30000:0x40000]
        bank = Bank(bank_id=BankId.FF, data=bank_data, offset=0x30000)

        # First byte should be JMP opcode (0x4C)
        assert bank.read8(0) == 0x4C

    def test_bank_read16(self, sample_rom_data):
        """Test reading a 16-bit word."""
        bank_data = sample_rom_data[0x30000:0x40000]
        bank = Bank(bank_id=BankId.FF, data=bank_data, offset=0x30000)

        # Reset vector at $FFFC
        reset_vec = bank.read16(0xFFFC)
        assert reset_vec == 0xFA00

    def test_bank_read_out_of_range(self, sample_rom_data):
        """Test reading outside valid range raises IndexError."""
        bank_data = sample_rom_data[0x30000:0x40000]
        bank = Bank(bank_id=BankId.FF, data=bank_data, offset=0x30000)

        with pytest.raises(IndexError):
            bank.read8(BANK_SIZE)

        with pytest.raises(IndexError):
            bank.read16(BANK_SIZE - 1)

    def test_bank_invalid_size(self):
        """Test that bank must be exactly 64KB."""
        with pytest.raises(ValueError):
            Bank(bank_id=BankId.FF, data=bytes(1000), offset=0)


class TestRomFileLoading:
    """Tests for RomFile loading and type detection."""

    def test_load_256k_rom(self, temp_rom_file):
        """Test loading a 256KB ROM file."""
        rom = RomFile.load(temp_rom_file)

        assert rom.size == ROM_256K
        assert rom.size_kb == 256
        assert len(rom.banks) == 4  # FC, FD, FE, FF

    def test_load_128k_rom(self, temp_rom_file_128k):
        """Test loading a 128KB ROM file."""
        rom = RomFile.load(temp_rom_file_128k)

        assert rom.size == ROM_128K
        assert rom.size_kb == 128

    def test_load_nonexistent_file(self, tmp_path):
        """Test loading a file that doesn't exist."""
        with pytest.raises(FileNotFoundError):
            RomFile.load(tmp_path / "nonexistent.bin")

    def test_bank_parsing_256k(self, temp_rom_file):
        """Test that 256KB ROM has all 4 banks."""
        rom = RomFile.load(temp_rom_file)

        assert BankId.FC in rom.banks
        assert BankId.FD in rom.banks
        assert BankId.FE in rom.banks
        assert BankId.FF in rom.banks

    def test_rom_checksum(self, temp_rom_file):
        """Test ROM checksum calculation."""
        rom = RomFile.load(temp_rom_file)

        checksum = rom.checksum
        assert len(checksum) == 16  # MD5 prefix
        assert all(c in '0123456789abcdef' for c in checksum)

    def test_rom_path_stored(self, temp_rom_file):
        """Test that ROM path is stored."""
        rom = RomFile.load(temp_rom_file)
        assert rom.path == temp_rom_file


class TestRomFileVectors:
    """Tests for CPU vector reading."""

    def test_get_vectors(self, temp_rom_file):
        """Test reading CPU vectors."""
        rom = RomFile.load(temp_rom_file)
        vectors = rom.get_vectors()

        # Reset vector should be $FA00
        assert vectors.emu_reset == 0xFA00

        # IRQ vector should be $FB00
        assert vectors.emu_irq == 0xFB00


class TestRomFileSaving:
    """Tests for RomFile saving."""

    def test_save_rom(self, temp_rom_file, tmp_path):
        """Test saving a ROM file."""
        rom = RomFile.load(temp_rom_file)
        save_path = tmp_path / "saved_rom.bin"

        rom.save(save_path)

        # Verify file exists and has correct size
        assert save_path.exists()
        assert save_path.stat().st_size == ROM_256K

        # Verify content matches
        saved_data = save_path.read_bytes()
        assert saved_data == bytes(rom.data)

    def test_save_modified_rom(self, temp_rom_file, tmp_path):
        """Test saving a modified ROM."""
        rom = RomFile.load(temp_rom_file)

        # Modify a byte
        original_byte = rom.get_byte(0xFF0000)
        new_byte = (original_byte + 1) & 0xFF
        rom.set_byte(0xFF0000, new_byte)

        assert rom.modified

        save_path = tmp_path / "modified_rom.bin"
        rom.save(save_path)

        # Reload and verify
        rom2 = RomFile.load(save_path)
        assert rom2.get_byte(0xFF0000) == new_byte


class TestRomFileAddressing:
    """Tests for absolute addressing."""

    def test_get_byte(self, temp_rom_file):
        """Test reading byte at absolute address."""
        rom = RomFile.load(temp_rom_file)

        # Bank $FF offset 0 (JMP opcode)
        byte = rom.get_byte(0xFF0000)
        assert byte == 0x4C

    def test_get_bytes(self, temp_rom_file):
        """Test reading multiple bytes."""
        rom = RomFile.load(temp_rom_file)

        bytes_data = rom.get_bytes(0xFF0000, 3)
        assert len(bytes_data) == 3
        assert bytes_data[0] == 0x4C  # JMP opcode

    def test_set_byte(self, temp_rom_file):
        """Test writing byte at absolute address."""
        rom = RomFile.load(temp_rom_file)

        rom.set_byte(0xFF0100, 0xAB)
        assert rom.get_byte(0xFF0100) == 0xAB
        assert rom.modified

    def test_address_out_of_range(self, temp_rom_file):
        """Test addressing outside loaded banks."""
        rom = RomFile.load(temp_rom_file)

        # Bank $00 is not loaded
        with pytest.raises((IndexError, ValueError)):
            rom.get_byte(0x000000)


class TestBankOrderDetection:
    """Tests for bank order detection and validation."""

    def test_256k_correct_order(self, temp_rom_file):
        """Test 256KB ROM with correct bank order."""
        rom = RomFile.load(temp_rom_file)

        assert rom.bank_order_info is not None
        assert rom.bank_order_info.is_valid
        assert not rom.bank_order_info.is_flipped
        assert rom.bank_order_info.expected_order == ["$FC", "$FD", "$FE", "$FF"]
        assert rom.bank_order_info.actual_order == ["$FC", "$FD", "$FE", "$FF"]
        assert len(rom.bank_order_info.issues) == 0

    def test_256k_fe_ff_swapped(self, temp_rom_file_256k_fe_ff_swapped):
        """Test 256KB ROM with FE/FF banks swapped."""
        rom = RomFile.load(temp_rom_file_256k_fe_ff_swapped)

        assert rom.bank_order_info is not None
        assert rom.bank_order_info.is_flipped
        assert rom.bank_order_info.actual_order == ["$FC", "$FD", "$FF", "$FE"]
        assert any("swapped" in issue.lower() for issue in rom.bank_order_info.issues)

    def test_256k_incomplete_bank(self, temp_rom_file_256k_incomplete):
        """Test 256KB ROM with incomplete (all zeros) bank."""
        rom = RomFile.load(temp_rom_file_256k_incomplete)

        assert rom.bank_order_info is not None
        assert not rom.bank_order_info.is_valid  # Incomplete = invalid
        assert any("zeros" in issue.lower() for issue in rom.bank_order_info.issues)
        assert any("$FE" in issue for issue in rom.bank_order_info.issues)

    def test_128k_correct_order(self, temp_rom_file_128k):
        """Test 128KB ROM with standard bank order."""
        rom = RomFile.load(temp_rom_file_128k)

        assert rom.bank_order_info is not None
        assert rom.bank_order_info.is_valid
        assert not rom.bank_order_info.is_flipped
        assert rom.bank_order_info.expected_order == ["$FE", "$FF"]
        assert rom.bank_order_info.actual_order == ["$FE", "$FF"]

    def test_128k_flipped_order(self, temp_rom_file_128k_flipped):
        """Test 128KB ROM with flipped banks (like ROM 01 dumps)."""
        rom = RomFile.load(temp_rom_file_128k_flipped)

        assert rom.bank_order_info is not None
        assert rom.bank_order_info.is_flipped
        assert rom.bank_order_info.actual_order == ["$FF", "$FE"]
        assert any("flipped" in issue.lower() for issue in rom.bank_order_info.issues)

    def test_fix_256k_swapped_banks(self, temp_rom_file_256k_fe_ff_swapped):
        """Test fixing 256KB ROM with swapped FE/FF banks."""
        rom = RomFile.load(temp_rom_file_256k_fe_ff_swapped)

        # Verify banks are detected as swapped
        assert rom.bank_order_info.is_flipped

        # Fix the bank order
        result = rom.fix_bank_order()

        assert result  # Should return True (changes made)
        assert rom.modified
        assert not rom.bank_order_info.is_flipped
        assert rom.bank_order_info.actual_order == ["$FC", "$FD", "$FE", "$FF"]

    def test_fix_128k_flipped_banks(self, temp_rom_file_128k_flipped):
        """Test fixing 128KB ROM with flipped banks."""
        rom = RomFile.load(temp_rom_file_128k_flipped)

        # Verify banks are detected as flipped
        assert rom.bank_order_info.is_flipped

        # Fix the bank order
        result = rom.fix_bank_order()

        assert result  # Should return True (changes made)
        assert rom.modified
        assert not rom.bank_order_info.is_flipped
        assert rom.bank_order_info.actual_order == ["$FE", "$FF"]

    def test_fix_bank_order_refreshes_caches(self, temp_rom_file_256k_fe_ff_swapped):
        """fix_bank_order must re-derive self.banks and self.components
        after swapping bytes.

        Phase 4.2 regression: before the fix, fix_bank_order only called
        _detect_bank_order, leaving self.banks[].data and
        self.components[].offset pointing at the *pre-swap* positions.
        A subsequent save via _rebuild_data would write each cached
        Bank.data back at its cached .offset, silently un-swapping the
        fix on disk.
        """
        from romiigs.core.rom_file import BankId

        rom = RomFile.load(temp_rom_file_256k_fe_ff_swapped)
        assert rom.bank_order_info.is_flipped

        # Capture a fingerprint of pre-fix bank bytes so we can prove
        # the post-fix cache reflects the new byte order.
        bank_ff_pre = bytes(rom.banks[BankId.FF].data[:16]) if BankId.FF in rom.banks else b""

        ok = rom.fix_bank_order()
        assert ok

        # After fix, the Bank $FF cache should hold DIFFERENT bytes than
        # before (because physically the FF-bank moved in self.data).
        assert BankId.FF in rom.banks
        bank_ff_post = bytes(rom.banks[BankId.FF].data[:16])
        assert bank_ff_post != bank_ff_pre, (
            "Bank $FF .data cache was not refreshed after bank-order fix; "
            "saving would silently un-swap the file."
        )

        # Components list must have been rebuilt too (not the stale one).
        # At minimum, every component's offset must still resolve to
        # valid bytes within the NEW data layout.
        for comp in rom.components:
            assert 0 <= comp.offset < len(rom.data), (
                f"Component {comp.name} has stale offset {comp.offset:#x} "
                f"after bank-order fix — cache was not refreshed."
            )

    def test_fix_correct_order_no_change(self, temp_rom_file):
        """Test that fix_bank_order returns False when order is correct."""
        rom = RomFile.load(temp_rom_file)

        assert not rom.bank_order_info.is_flipped

        result = rom.fix_bank_order()

        assert not result  # Should return False (no changes needed)
        assert not rom.modified

    def test_bank_order_report_correct(self, temp_rom_file):
        """Test bank order report for correct order."""
        rom = RomFile.load(temp_rom_file)
        report = rom.get_bank_order_report()

        assert "256KB" in report
        assert "$FC" in report
        assert "$FF" in report
        assert "No bank ordering issues" in report

    def test_bank_order_report_flipped(self, temp_rom_file_128k_flipped):
        """Test bank order report for flipped banks."""
        rom = RomFile.load(temp_rom_file_128k_flipped)
        report = rom.get_bank_order_report()

        assert "128KB" in report
        assert "FLIPPED" in report
        assert "Issues detected" in report

    def test_reset_vector_detection(self, temp_rom_file):
        """Test reset vector is detected correctly."""
        rom = RomFile.load(temp_rom_file)

        assert rom.bank_order_info.reset_vector == 0xFA00
        assert rom.bank_order_info.reset_vector_offset == 0x3FFFC
