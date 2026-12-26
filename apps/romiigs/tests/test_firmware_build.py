"""Plain ROM01/03 firmware build (Phase 2, step 7).

Two test layers:

* Pure-Python (always run): RomFile.from_banks bank placement, the 256K
  validation view, and the constraint-validator negative control -- none of
  these touch the C toolchain.
* Real-tool (skip-if-absent): drive the built asmiigs/linkiigs end-to-end --
  assemble asm/firmware_min.s -> place into a RomFile -> validate CPU vectors
  -> split for deploy.  Skips cleanly on a Python-only checkout / CI box.
"""

import pytest

from romiigs.core.rom_file import RomFile, RomType, BankId, BANK_SIZE, ROM_128K, ROM_256K
from romiigs.core.rom_constraints import Severity
from romiigs.core import firmware_build as fb


# --- helpers -----------------------------------------------------------------

def _make_bank_ff(reset=0xFA00, irq=0xFA06, nmi=0xFA07) -> bytes:
    """A synthetic 64KB bank-$FF image with valid CPU vectors (no tools)."""
    b = bytearray(b"\xFF" * BANK_SIZE)
    b[0xFFFA] = nmi & 0xFF;   b[0xFFFB] = (nmi >> 8) & 0xFF
    b[0xFFFC] = reset & 0xFF; b[0xFFFD] = (reset >> 8) & 0xFF
    b[0xFFFE] = irq & 0xFF;   b[0xFFFF] = (irq >> 8) & 0xFF
    return bytes(b)


def _runner_or_skip():
    from romiigs.toolchain.build_runner import BuildRunner
    br = BuildRunner()
    avail = br.check_tools_available()
    if not (avail.get("asmiigs") and avail.get("linkiigs")):
        pytest.skip("asmiigs/linkiigs not built (run cmake --build build)")
    return br


# --- pure-Python: RomFile.from_banks ----------------------------------------

class TestRomFileFromBanks:
    def test_128k_single_ff_bank(self):
        rom = RomFile.from_banks({BankId.FF: _make_bank_ff()})
        assert rom.size == ROM_128K
        assert rom.rom_type == RomType.ROM01
        assert rom.path is None and rom.modified is False
        assert rom.bank_order_info is not None and not rom.bank_order_info.is_flipped
        assert sorted(b.name for b in rom.banks) == ["FE", "FF"]
        assert rom.get_vectors().emu_reset == 0xFA00

    def test_256k_inferred_from_fc_present(self):
        rom = RomFile.from_banks({
            BankId.FC: b"\xFF" * BANK_SIZE,
            BankId.FF: _make_bank_ff(),
        })
        assert rom.size == ROM_256K
        # FC present at 0x00000, FF firmware at 0x30000
        assert rom.get_byte(0xFC0000) == 0xFF
        assert rom.get_vectors().emu_reset == 0xFA00

    def test_explicit_rom_size_overrides_inference(self):
        rom = RomFile.from_banks({BankId.FF: _make_bank_ff()}, rom_size=ROM_256K)
        assert rom.size == ROM_256K

    def test_bank_offset_placement_256k(self):
        ff = _make_bank_ff()
        rom = RomFile.from_banks({
            BankId.FC: bytes([0xC0]) * BANK_SIZE,
            BankId.FD: bytes([0xD0]) * BANK_SIZE,
            BankId.FE: bytes([0xE0]) * BANK_SIZE,
            BankId.FF: ff,
        }, rom_size=ROM_256K)
        assert rom.data[0x00000] == 0xC0
        assert rom.data[0x10000] == 0xD0
        assert rom.data[0x20000] == 0xE0
        assert bytes(rom.data[0x30000:0x40000]) == ff

    def test_round_trips_through_save_load(self, tmp_path):
        rom = RomFile.from_banks({BankId.FF: _make_bank_ff()})
        p = tmp_path / "fw.rom"
        rom.save(p)
        reloaded = RomFile.load(p)
        assert reloaded.size == ROM_128K
        assert reloaded.get_vectors().emu_reset == 0xFA00

    def test_wrong_bank_size_raises(self):
        with pytest.raises(ValueError):
            RomFile.from_banks({BankId.FF: b"\x00" * 100})

    def test_bank_without_slot_raises(self):
        # FC has no slot in a 128K layout
        with pytest.raises(ValueError):
            RomFile.from_banks({BankId.FC: b"\xFF" * BANK_SIZE,
                                BankId.FF: _make_bank_ff()},
                               rom_size=ROM_128K)


# --- pure-Python: validation view + validator -------------------------------

class TestValidationView:
    def test_view_places_ff_at_0x30000(self):
        ff = _make_bank_ff()
        view = fb.make_validation_view(ff)
        assert len(view) == ROM_256K
        assert bytes(view[0x30000:0x40000]) == ff
        # unused banks are erased ($FF)
        assert all(b == 0xFF for b in view[0x00000:0x30000][:0x100])

    def test_view_places_optional_fe(self):
        fe = bytes([0xAB]) * BANK_SIZE
        view = fb.make_validation_view(_make_bank_ff(), fe)
        assert bytes(view[0x20000:0x30000]) == fe

    def test_view_rejects_bad_ff_size(self):
        with pytest.raises(ValueError):
            fb.make_validation_view(b"\x00" * 100)


class TestValidateFirmwareRom:
    def test_valid_bank_has_no_errors(self):
        viols = fb.validate_firmware_rom(_make_bank_ff())
        assert not any(v.severity == Severity.ERROR for v in viols)

    def test_bad_reset_vector_is_error(self):
        # Reset vector $FFFF (sentinel the validator rejects)
        b = bytearray(_make_bank_ff())
        b[0xFFFC] = 0xFF; b[0xFFFD] = 0xFF
        viols = fb.validate_firmware_rom(bytes(b))
        assert any(v.severity == Severity.ERROR for v in viols)

    def test_zero_reset_vector_is_error(self):
        b = bytearray(_make_bank_ff())
        b[0xFFFC] = 0x00; b[0xFFFD] = 0x00
        viols = fb.validate_firmware_rom(bytes(b))
        assert any(v.severity == Severity.ERROR for v in viols)


class TestFirmwareBuildResult:
    def test_has_errors_reflects_violations(self):
        from romiigs.core.rom_constraints import ConstraintViolation, BANK_FF_REGIONS
        r = fb.FirmwareBuildResult()
        assert not r.has_errors
        r.violations = [ConstraintViolation(
            region=BANK_FF_REGIONS[1], severity=Severity.ERROR,
            message="x", address=0xFFFC)]
        assert r.has_errors


def test_default_firmware_source_ships_with_package():
    """The bank-$FF template must be present for the default build path."""
    assert fb.DEFAULT_FIRMWARE_SRC.exists(), fb.DEFAULT_FIRMWARE_SRC
    assert fb.DEFAULT_FIRMWARE_SRC.name == "firmware_min.s"


def test_assemble_firmware_rejects_bad_rom_size():
    """A non-128/256K size fails gracefully (no exception, ok=False)."""
    res = fb.assemble_firmware_rom(rom_size=0x12345)
    assert res.ok is False and "unsupported rom_size" in res.error


# --- real-tool: full build -> place -> validate -> split --------------------

class TestFirmwareBuildRealTools:
    """End-to-end through the built asmiigs/linkiigs.  Skips if tools absent."""

    def test_build_bank_image_is_64k_with_valid_vectors(self):
        _runner_or_skip()
        img = fb.build_bank_image(fb.DEFAULT_FIRMWARE_SRC)
        assert len(img) == BANK_SIZE
        # default template: reset $FA00, irq $FA06, nmi $FA07
        assert img[0xFFFC] | (img[0xFFFD] << 8) == 0xFA00
        assert img[0xFFFE] | (img[0xFFFF] << 8) == 0xFA06
        assert img[0xFFFA] | (img[0xFFFB] << 8) == 0xFA07
        # cold-start stub present at $FA00 (SEI CLC XCE = 78 18 FB)
        assert img[0xFA00:0xFA03] == b"\x78\x18\xFB"
        # overwhelmingly fill ($FF): a minimal stub touches very few bytes
        assert sum(1 for b in img if b != 0xFF) < 256

    def test_build_bank_image_honors_defines(self):
        _runner_or_skip()
        img = fb.build_bank_image(
            fb.DEFAULT_FIRMWARE_SRC,
            defines={"RESET_TARGET": "0xFB00", "IRQ_TARGET": "0xFB06",
                     "NMI_TARGET": "0xFB08"})
        assert img[0xFFFC] | (img[0xFFFD] << 8) == 0xFB00
        assert img[0xFFFE] | (img[0xFFFF] << 8) == 0xFB06
        assert img[0xFFFA] | (img[0xFFFB] << 8) == 0xFB08

    def test_assemble_256k_firmware_rom(self):
        _runner_or_skip()
        res = fb.assemble_firmware_rom(rom_size=ROM_256K, chip_order="native")
        assert res.ok, res.error
        assert res.rom is not None and res.rom.size == ROM_256K
        v = res.rom.get_vectors()
        assert v.emu_reset == 0xFA00 and v.emu_irq == 0xFA06 and v.emu_nmi == 0xFA07
        assert not res.has_errors
        # ROM03 deploys as two 128KB chips; native chip2 has reset at 0x0FFFC.
        assert len(res.chips) == 2 and all(len(c) == 0x20000 for c in res.chips)
        c2 = res.chips[1]
        assert c2[0x0FFFC] | (c2[0x0FFFD] << 8) == 0xFA00

    def test_assemble_128k_firmware_rom(self):
        _runner_or_skip()
        res = fb.assemble_firmware_rom(rom_size=ROM_128K)
        assert res.ok, res.error
        assert res.rom.rom_type == RomType.ROM01
        assert res.rom.get_vectors().emu_reset == 0xFA00
        # 128K ROM01 -> a single chip, reset vector at chip 0x1FFFC.
        assert len(res.chips) == 1 and len(res.chips[0]) == 0x20000
        c = res.chips[0]
        assert c[0x1FFFC] | (c[0x1FFFD] << 8) == 0xFA00

    def test_assemble_canonical_chip_order(self):
        _runner_or_skip()
        res = fb.assemble_firmware_rom(rom_size=ROM_256K, chip_order="canonical")
        assert res.ok, res.error
        # canonical chip2 = flat FE+FF -> reset at 0x1FFFC.
        c2 = res.chips[1]
        assert c2[0x1FFFC] | (c2[0x1FFFD] << 8) == 0xFA00

    def test_assemble_with_vector_override(self):
        _runner_or_skip()
        res = fb.assemble_firmware_rom(
            rom_size=ROM_256K, defines={"RESET_TARGET": "0xFB00"})
        assert res.ok, res.error
        assert res.rom.get_vectors().emu_reset == 0xFB00

    def test_built_rom_round_trips_to_disk(self, tmp_path):
        _runner_or_skip()
        res = fb.assemble_firmware_rom(rom_size=ROM_256K)
        assert res.ok, res.error
        p = tmp_path / "built.rom"
        res.rom.save(p)
        reloaded = RomFile.load(p)
        assert reloaded.size == ROM_256K
        assert reloaded.get_vectors().emu_reset == 0xFA00
        assert not reloaded.bank_order_info.is_flipped
