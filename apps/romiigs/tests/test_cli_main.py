"""Tests for the unified romiigs CLI."""

import logging

from romiigs.cli.main import main
from romiigs.cli.compare_bin import main as compare_main


def test_cli_info_reports_rom_metadata(temp_rom_file, capsys):
    result = main(["info", str(temp_rom_file)])

    captured = capsys.readouterr()
    assert result == 0
    assert "ROM File:" in captured.out
    assert "ROM Type:" in captured.out
    assert "Banks: $FC, $FD, $FE, $FF" in captured.out
    assert "Emu Reset Vector: $FA00" in captured.out


def test_cli_peek_reads_bank_address(temp_rom_file, capsys):
    result = main(["peek", str(temp_rom_file), "$FF0000", "--length", "16"])

    captured = capsys.readouterr()
    assert result == 0
    assert "Address: $FF0000" in captured.out
    assert "FF0000: 4C 0C 00" in captured.out


def test_cli_peek_reads_cpu_mirror_address(temp_rom_file, capsys):
    result = main(["peek", str(temp_rom_file), "00:FFFC", "--cpu-mirror", "--length", "4"])

    captured = capsys.readouterr()
    assert result == 0
    assert "Address: $00FFFC -> $FFFFFC" in captured.out
    assert "FFFFFC: 00 FA 00 FB" in captured.out


def test_cli_slice_delegates_to_existing_helper(temp_rom_file, capsys):
    result = main(["slice", str(temp_rom_file), "--info"])

    captured = capsys.readouterr()
    assert result == 0
    assert "Type:" in captured.out


# =============================================================================
# Phase 9 regression tests
# =============================================================================

def test_compare_exit_code_zero_when_identical(tmp_path, capsys):
    """GNU diff convention: exit 0 when files are identical."""
    a = tmp_path / "a.bin"
    b = tmp_path / "b.bin"
    blob = b"\x00" * 64
    a.write_bytes(blob)
    b.write_bytes(blob)
    assert compare_main([str(a), str(b)]) == 0


def test_compare_exit_code_one_when_differ(tmp_path, capsys):
    """GNU diff convention: exit 1 when files differ — NOT an error."""
    a = tmp_path / "a.bin"
    b = tmp_path / "b.bin"
    a.write_bytes(bytes(64))
    b.write_bytes(bytes([1] + [0] * 63))
    assert compare_main([str(a), str(b)]) == 1


def test_compare_exit_code_two_when_file_missing(tmp_path, capsys):
    """Exit 2 is the dedicated 'something broke' code — distinct from
    the 'files differ' signal so shell callers can tell them apart.
    """
    a = tmp_path / "a.bin"
    a.write_bytes(bytes(16))
    missing = tmp_path / "nope.bin"
    assert compare_main([str(a), str(missing)]) == 2


def test_cli_main_restores_logger_propagation(temp_rom_file):
    """The CLI used to permanently flip `romiigs` logger propagation
    off via a module-level setup_logging singleton; any test or
    embedded process that imported the module afterwards lost
    logging output.  Phase 9 scoped this — main() must save and
    restore propagate + level.
    """
    logger = logging.getLogger("romiigs")
    prior_propagate = logger.propagate
    prior_level = logger.level

    # Force a known starting state so the restoration is testable.
    logger.propagate = True
    logger.setLevel(logging.INFO)
    try:
        assert main(["info", str(temp_rom_file)]) == 0
        # main() must have restored our start state, not left it at ERROR.
        assert logger.propagate is True
        assert logger.level == logging.INFO
    finally:
        logger.propagate = prior_propagate
        logger.setLevel(prior_level)
