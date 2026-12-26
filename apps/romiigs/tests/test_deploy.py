"""Deploy gate + CLI tests (Phase 2, step 2).

Covers the IIgs self-test checksum (faithful carry-threaded algorithm + solver
round-trip), the structural per-chip deploy asserts (length / reset vector /
0xFF-fill), the full deploy round-trip + JSON manifest, the IRQ-vector overlap
guard, and the `romiigs-cli deploy` / `romiigs-deploy` CLI entrypoints.

Synthetic ROMs come from the conftest fixtures (sample_rom_data 256K,
sample_rom_128k) plus a couple of locally-built images.
"""

import json

import pytest

from romiigs.cli.deploy import (
    DEFAULT_CHECKSUM_OFFSET,
    DEFAULT_CHECKSUM_TARGET,
    DeployError,
    assert_chip,
    compute_self_test_checksum,
    deploy_rom,
    insert_self_test_checksum,
    main as deploy_main,
    solve_checksum_word,
    write_deploy,
)
from romiigs.cli.main import main as cli_main
from romiigs.cli.slice_rom import BANK_SIZE, CHIP_SIZE, ROM_128K, ROM_256K, split_to_chips


# --- the self-test checksum -------------------------------------------------

class TestSelfTestChecksum:
    def test_zero_image_is_zero(self):
        assert compute_self_test_checksum(bytes(ROM_256K)) == 0x0000

    def test_sums_a_few_small_words_without_carry(self):
        # A handful of small words on an otherwise-zero image: no per-word ADC
        # overflow ever occurs, so the faithful carry-threaded result equals the
        # plain arithmetic sum of those words. (When words DO overflow, carry
        # threading deliberately diverges from a naive mod-0x10000 sum -- that
        # divergence is the algorithm's whole point and is exercised elsewhere.)
        data = bytearray(ROM_128K)
        data[0x0000:0x0002] = (0x0011).to_bytes(2, "little")
        data[0x0100:0x0102] = (0x0022).to_bytes(2, "little")
        data[0x1FFFE:0x20000] = (0x0033).to_bytes(2, "little")
        assert compute_self_test_checksum(bytes(data)) == 0x0011 + 0x0022 + 0x0033

    def test_carry_threading_diverges_from_naive_mod_sum(self):
        # All-0x0101 words DO overflow the 16-bit ADC repeatedly; the threaded
        # carries make the faithful result differ from the naive mod-0x10000
        # word sum -- a regression guard that we are NOT silently dropping carry.
        data = bytes([0x01]) * ROM_128K
        naive = 0
        for i in range(0, len(data), 2):
            naive = (naive + data[i] + (data[i + 1] << 8)) & 0xFFFF
        assert compute_self_test_checksum(data) != naive

    def test_size_must_be_multiple_of_bank(self):
        with pytest.raises(ValueError):
            compute_self_test_checksum(bytes(100))
        with pytest.raises(ValueError):
            compute_self_test_checksum(b"")

    def test_works_for_128k_and_256k(self, sample_rom_data, sample_rom_128k):
        c256 = compute_self_test_checksum(sample_rom_data)
        c128 = compute_self_test_checksum(sample_rom_128k)
        assert 0 <= c256 <= 0xFFFF
        assert 0 <= c128 <= 0xFFFF


class TestChecksumSolverRoundTrip:
    @pytest.mark.parametrize("offset", [0x00000, 0x20000, 0x3FFF8, 0x3FFFE])
    @pytest.mark.parametrize("target", [0x0000, 0x1234, 0xABCD, 0xFFFF])
    def test_insert_reaches_target(self, sample_rom_data, offset, target):
        # 0x3FFFE is the LAST word processed last and 0x3FFF8 is mid-bank: both
        # must converge despite carry threading.
        patched = insert_self_test_checksum(sample_rom_data, offset, target)
        assert compute_self_test_checksum(patched) == target

    def test_solve_word_is_consistent(self, sample_rom_data):
        word = solve_checksum_word(sample_rom_data, 0x3FFF8, 0x1234)
        out = bytearray(sample_rom_data)
        out[0x3FFF8] = word & 0xFF
        out[0x3FFF9] = (word >> 8) & 0xFF
        assert compute_self_test_checksum(bytes(out)) == 0x1234

    def test_unaligned_offset_rejected(self, sample_rom_data):
        with pytest.raises(ValueError):
            solve_checksum_word(sample_rom_data, 0x3FFF7, 0x1234)

    def test_out_of_range_offset_rejected(self, sample_rom_data):
        with pytest.raises(ValueError):
            solve_checksum_word(sample_rom_data, ROM_256K, 0x1234)

    def test_only_two_bytes_change(self, sample_rom_data):
        patched = insert_self_test_checksum(sample_rom_data, 0x3FFF8, 0x1234)
        diffs = [i for i in range(len(patched)) if patched[i] != sample_rom_data[i]]
        assert set(diffs) <= {0x3FFF8, 0x3FFF9}


# --- structural per-chip asserts --------------------------------------------

def _good_256k():
    """256KB image: each bank tagged with its bank-id byte + a valid reset
    vector ($FA62) at bank $FF $FFFC (image offset 0x3FFFC)."""
    data = bytearray()
    for b in (0xFC, 0xFD, 0xFE, 0xFF):
        data += bytes([b]) * BANK_SIZE
    data[0x3FFFC] = 0x62
    data[0x3FFFD] = 0xFA
    return bytes(data)


class TestAssertChip:
    def test_good_reset_chip_passes(self):
        chip = bytearray(b"\xFF" * CHIP_SIZE)
        chip[0x0FFFC] = 0x62
        chip[0x0FFFD] = 0xFA
        assert_chip(bytes(chip), is_reset_chip=True, reset_offset=0x0FFFC)

    def test_wrong_size_fails(self):
        with pytest.raises(DeployError):
            assert_chip(b"\xFF" * (CHIP_SIZE - 1), is_reset_chip=False, reset_offset=0)

    def test_bad_reset_vector_fails(self):
        chip = bytearray(b"\x00" * CHIP_SIZE)  # reset word = $0000 (invalid)
        with pytest.raises(DeployError):
            assert_chip(bytes(chip), is_reset_chip=True, reset_offset=0x0FFFC)

    def test_non_ff_empty_region_fails(self):
        chip = bytearray(b"\xFF" * CHIP_SIZE)
        chip[0x1000] = 0x00  # pollute a region claimed empty
        with pytest.raises(DeployError):
            assert_chip(bytes(chip), is_reset_chip=False, reset_offset=0,
                        empty_regions=[(0x0000, 0x2000)])

    def test_empty_region_all_ff_passes(self):
        chip = bytearray(b"\x11" * CHIP_SIZE)
        chip[0x1F000:0x20000] = b"\xFF" * 0x1000
        assert_chip(bytes(chip), is_reset_chip=False, reset_offset=0,
                    empty_regions=[(0x1F000, 0x20000)])


# --- top-level deploy -------------------------------------------------------

class TestDeployRom:
    def test_256k_native_two_chips(self):
        chips, manifest, warnings = deploy_rom(_good_256k(), chip_order="native")
        assert len(chips) == 2
        assert all(len(c) == CHIP_SIZE for c in chips)
        assert manifest["chip_count"] == 2
        assert manifest["chip_order"] == "native"
        assert manifest["reset_chip_index"] == 1
        # native chip2 = FF first -> reset at 0x0FFFC
        assert chips[1][0x0FFFC:0x0FFFE] == b"\x62\xFA"
        assert manifest["chips"][1]["banks"] == ["FF", "FE"]
        assert warnings == []

    def test_256k_canonical_reset_high(self):
        chips, manifest, _ = deploy_rom(_good_256k(), chip_order="canonical")
        # canonical chip2 = FE,FF -> reset at 0x1FFFC
        assert chips[1][0x1FFFC:0x1FFFE] == b"\x62\xFA"
        assert manifest["chips"][1]["banks"] == ["FE", "FF"]

    def test_128k_single_chip(self, sample_rom_128k):
        chips, manifest, _ = deploy_rom(sample_rom_128k)
        assert len(chips) == 1
        assert manifest["chip_count"] == 1
        assert manifest["reset_chip_index"] == 0
        # 128KB: FE then FF -> reset at 0x1FFFC
        assert chips[0][0x1FFFC:0x1FFFE] == b"\x00\xFA"

    def test_corrupted_reset_vector_rejected(self):
        bad = bytearray(_good_256k())
        bad[0x3FFFC] = 0x00
        bad[0x3FFFD] = 0x00  # reset $0000 -> invalid
        with pytest.raises(DeployError):
            deploy_rom(bytes(bad), chip_order="native")

    def test_non_deployable_size_rejected(self):
        with pytest.raises(ValueError):
            deploy_rom(bytes(100_000))

    def test_checksum_insert_warns_on_irq_vector(self):
        _, manifest, warnings = deploy_rom(
            _good_256k(), insert_checksum=True, checksum_offset=DEFAULT_CHECKSUM_OFFSET)
        assert any("CPU vector" in w for w in warnings)
        assert manifest["checksum_inserted"]["target"] == f"0x{DEFAULT_CHECKSUM_TARGET:04X}"
        assert manifest["self_test_checksum"] == f"0x{DEFAULT_CHECKSUM_TARGET:04X}"

    def test_checksum_insert_safe_offset_no_warning(self):
        # A reserved padding offset (not a CPU vector) must NOT warn, must still
        # land the self-test checksum on target, and must preserve the reset
        # vector (so the deploy asserts still pass).
        _, manifest, warnings = deploy_rom(
            _good_256k(), insert_checksum=True, checksum_offset=0x3FFF8)
        assert warnings == []
        assert manifest["self_test_checksum"] == f"0x{DEFAULT_CHECKSUM_TARGET:04X}"


# --- write_deploy artifacts -------------------------------------------------

class TestWriteDeploy:
    def test_writes_chips_and_manifest(self, tmp_path):
        chip_paths, manifest_path, manifest, _ = write_deploy(
            _good_256k(), tmp_path, stem="rom03", chip_order="native")
        assert len(chip_paths) == 2
        assert [p.name for p in chip_paths] == ["rom03.chip1.bin", "rom03.chip2.bin"]
        assert all(p.read_bytes() and len(p.read_bytes()) == CHIP_SIZE for p in chip_paths)
        assert manifest_path.name == "rom03.manifest.json"

        loaded = json.loads(manifest_path.read_text("utf-8"))
        assert loaded["files"] == ["rom03.chip1.bin", "rom03.chip2.bin"]
        assert loaded["chips"][0]["file"] == "rom03.chip1.bin"
        assert loaded["chips"][1]["banks"] == ["FF", "FE"]

    def test_round_trip_native_reassembles(self, tmp_path):
        img = _good_256k()
        chip_paths, _, _, _ = write_deploy(img, tmp_path, stem="rt", chip_order="native")
        c1 = chip_paths[0].read_bytes()
        c2 = chip_paths[1].read_bytes()
        # native: chip1 = FC FD; chip2 = FF FE. Reassemble FC FD FE FF.
        reassembled = c1 + c2[0x10000:] + c2[:0x10000]
        assert reassembled == img
        # and it agrees with the splitter's own inverse
        assert split_to_chips(img, "native") == [c1, c2]

    def test_128k_single_file(self, tmp_path, sample_rom_128k):
        chip_paths, _, manifest, _ = write_deploy(sample_rom_128k, tmp_path, stem="rom01")
        assert [p.name for p in chip_paths] == ["rom01.chip1.bin"]
        assert manifest["chip_count"] == 1


# --- CLI entrypoints --------------------------------------------------------

class TestDeployCli:
    def test_romiigs_deploy_main(self, tmp_path, capsys):
        rom = tmp_path / "rom03.bin"
        rom.write_bytes(_good_256k())
        out = tmp_path / "out"
        rc = deploy_main([str(rom), "-o", str(out), "--chip-order", "native"])
        assert rc == 0
        assert (out / "rom03.chip1.bin").exists()
        assert (out / "rom03.chip2.bin").exists()
        assert (out / "rom03.manifest.json").exists()
        captured = capsys.readouterr().out
        assert "2 chip(s)" in captured

    def test_cli_deploy_subcommand(self, tmp_path):
        rom = tmp_path / "rom01.bin"
        # build a valid 128KB image inline (FE then FF, reset at 0x1FFFC)
        data = bytearray(ROM_128K)
        data[0x10000:0x10003] = bytes([0x4C, 0x0C, 0x00])
        data[0x1FFFC] = 0x00
        data[0x1FFFD] = 0xFA
        rom.write_bytes(bytes(data))
        out = tmp_path / "out128"
        rc = cli_main(["deploy", str(rom), "-o", str(out)])
        assert rc == 0
        assert (out / "rom01.chip1.bin").read_bytes() == bytes(data)

    def test_cli_deploy_missing_file_errors(self, tmp_path):
        rc = cli_main(["deploy", str(tmp_path / "nope.bin")])
        assert rc == 2

    def test_cli_deploy_corrupted_vector_fails(self, tmp_path):
        rom = tmp_path / "bad.bin"
        bad = bytearray(_good_256k())
        bad[0x3FFFC] = 0x00
        bad[0x3FFFD] = 0x00
        rom.write_bytes(bytes(bad))
        rc = cli_main(["deploy", str(rom), "-o", str(tmp_path / "o")])
        assert rc == 1  # deploy self-assert failed (negative control)

    def test_cli_deploy_insert_checksum_flag(self, tmp_path):
        rom = tmp_path / "rom03.bin"
        rom.write_bytes(_good_256k())
        out = tmp_path / "ck"
        rc = deploy_main([str(rom), "-o", str(out), "--insert-checksum",
                          "--checksum-offset", "0x3FFF8", "--checksum-target", "0x1234"])
        assert rc == 0
        man = json.loads((out / "rom03.manifest.json").read_text("utf-8"))
        assert man["self_test_checksum"] == "0x1234"
