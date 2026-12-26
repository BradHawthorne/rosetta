"""Unified command-line entrypoint for romiigs reference workflows."""

from __future__ import annotations

import argparse
import logging
import os
import sys
from pathlib import Path

os.environ.setdefault("ROMIIGS_SUPPRESS_STARTUP_LOG", "1")

from romiigs.core.logging_config import set_level, setup_logging
from romiigs.core.rom_file import RomFile

from .check_signatures import main as check_signatures_main
from .compare_bin import main as compare_bin_main
from .deploy import main as deploy_main
from .slice_rom import hexdump, main as slice_rom_main

__all__ = ["main", "build_parser", "resolve_rom_address", "parse_address"]


def _parse_numeric(text: str) -> int:
    raw = text.strip().replace("_", "")
    if raw.startswith("$"):
        return int(raw[1:], 16)
    if raw.lower().startswith("0x"):
        return int(raw, 16)
    return int(raw, 0)


def parse_address(text: str) -> int:
    """Parse a ROM address.

    Accepted forms:
    - ``$FFFAE0``
    - ``0xFFFAE0``
    - ``FF:FAE0`` / ``00:FAE0``
    """
    raw = text.strip().replace("_", "")
    if ":" in raw:
        bank_text, offset_text = raw.split(":", 1)
        return (int(bank_text, 16) << 16) | int(offset_text, 16)
    return _parse_numeric(raw)


def resolve_rom_address(rom: RomFile, address: int, cpu_mirror: bool) -> tuple[int, str]:
    """Resolve an address to a loaded ROM bank."""
    bank = (address >> 16) & 0xFF
    offset = address & 0xFFFF

    if bank in (0xFC, 0xFD, 0xFE, 0xFF):
        return address, f"${address:06X}"

    if cpu_mirror and bank == 0x00 and 0xC000 <= offset <= 0xFFFF and 0xFF in {item.value for item in rom.banks}:
        resolved = (0xFF << 16) | offset
        return resolved, f"${address:06X} -> ${resolved:06X}"

    if cpu_mirror and bank == 0x01 and 0xC000 <= offset <= 0xFFFF and 0xFE in {item.value for item in rom.banks}:
        resolved = (0xFE << 16) | offset
        return resolved, f"${address:06X} -> ${resolved:06X}"

    raise ValueError(
        f"Address ${address:06X} is not a loaded ROM-bank address. "
        "Use FC:xxxx..FF:xxxx, or add --cpu-mirror for 00/01 bank mirrors."
    )


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        prog="romiigs-cli",
        description="Unified romiigs CLI for ROM inspection, slicing, and comparison",
    )
    subparsers = parser.add_subparsers(dest="command")

    info_parser = subparsers.add_parser(
        "info",
        help="Inspect ROM metadata, bank order, and vectors",
    )
    info_parser.add_argument("rom_file", type=Path, help="ROM file to inspect")
    info_parser.add_argument(
        "--bank-order-report",
        action="store_true",
        help="Show the full bank-order diagnostic report",
    )
    info_parser.add_argument(
        "--components",
        action="store_true",
        help="List detected Bank $FF components",
    )

    peek_parser = subparsers.add_parser(
        "peek",
        help="Hexdump bytes from a ROM address",
    )
    peek_parser.add_argument("rom_file", type=Path, help="ROM file to inspect")
    peek_parser.add_argument(
        "address",
        help="Address to read, for example $FFFAE0 or 00:FAE0",
    )
    peek_parser.add_argument(
        "--length",
        "-n",
        type=_parse_numeric,
        default=0x40,
        help="Number of bytes to dump (default: 0x40)",
    )
    peek_parser.add_argument(
        "--cpu-mirror",
        action="store_true",
        help="Resolve 00:xxxx and 01:xxxx firmware mirrors to FF/FE bank addresses",
    )

    slice_parser = subparsers.add_parser(
        "slice",
        help="Delegate to the existing ROM slicer",
    )
    slice_parser.add_argument("cli_args", nargs=argparse.REMAINDER, help="Arguments for romiigs-slice")

    compare_parser = subparsers.add_parser(
        "compare",
        help="Delegate to the binary comparison helper",
    )
    compare_parser.add_argument("cli_args", nargs=argparse.REMAINDER, help="Arguments for romiigs-compare")

    signatures_parser = subparsers.add_parser(
        "signatures",
        help="Delegate to the Bank $FF signature checker",
    )
    signatures_parser.add_argument("cli_args", nargs=argparse.REMAINDER, help="Arguments for romiigs-signatures")

    deploy_parser = subparsers.add_parser(
        "deploy",
        help="Split a ROM image into per-chip flash binaries with deploy asserts",
    )
    deploy_parser.add_argument("cli_args", nargs=argparse.REMAINDER, help="Arguments for romiigs-deploy")

    return parser


def run_info(args: argparse.Namespace) -> int:
    rom = RomFile.load(args.rom_file)
    vectors = rom.get_vectors()
    bank_labels = ", ".join(f"${bank.value:02X}" for bank in sorted(rom.banks, key=lambda item: item.value))

    print(f"ROM File: {args.rom_file}")
    print(f"ROM Name: {rom.rom_name}")
    print(f"ROM Type: {rom.rom_type.name}")
    print(f"Size: {rom.size} bytes ({rom.size_kb}KB)")
    print(f"Checksum: {rom.checksum}")
    print(f"Banks: {bank_labels or 'none'}")
    if rom.bank_order_info is not None:
        expected = " ".join(rom.bank_order_info.expected_order)
        actual = " ".join(rom.bank_order_info.actual_order)
        print(f"Bank Order: {actual} (expected {expected})")
        if rom.bank_order_info.issues:
            print(f"Bank Order Issues: {len(rom.bank_order_info.issues)}")
    print(f"Emu Reset Vector: ${vectors.emu_reset:04X}")
    print(f"Emu IRQ Vector: ${vectors.emu_irq:04X}")
    print(f"Native IRQ Vector: ${vectors.native_irq:04X}")

    if args.components:
        print()
        print("Detected Components:")
        for component in rom.components:
            print(
                f"  {component.name:<16} "
                f"${component.offset:04X}-${component.offset + component.size - 1:04X}"
            )

    if args.bank_order_report:
        print()
        print(rom.get_bank_order_report())

    return 0


def run_peek(args: argparse.Namespace) -> int:
    rom = RomFile.load(args.rom_file)
    requested = parse_address(args.address)
    resolved, display = resolve_rom_address(rom, requested, args.cpu_mirror)
    data = rom.get_bytes(resolved, args.length)

    print(f"ROM File: {args.rom_file}")
    print(f"Address: {display}")
    print(f"Length: {len(data)} bytes")
    print()
    hexdump(data, start_addr=resolved, length=len(data))
    return 0


def main(argv: list[str] | None = None) -> int:
    # Quiet the CLI's own console output without affecting other
    # consumers of the `romiigs` logger.  We save the prior state and
    # restore it in `finally` so importing this module from a test or
    # embedded context doesn't leave the logging system globally
    # silenced.
    rom_logger = logging.getLogger("romiigs")
    prior_propagate = rom_logger.propagate
    prior_level = rom_logger.level
    rom_logger.propagate = False
    setup_logging(console_level=logging.ERROR, log_to_file=False, announce=False)
    set_level(logging.ERROR, "console")
    try:
        parser = build_parser()
        args = parser.parse_args(argv)
    except SystemExit:
        # argparse exited on --help / bad args — restore logger state
        rom_logger.propagate = prior_propagate
        rom_logger.setLevel(prior_level)
        raise
    # From here we commit to the CLI session; the logger state is
    # restored at function exit no matter which branch returns.
    try:
        if args.command is None:
            parser.print_help()
            return 0

        if args.command == "info":
            return run_info(args)
        if args.command == "peek":
            return run_peek(args)
        if args.command == "slice":
            return slice_rom_main(args.cli_args)
        if args.command == "compare":
            return compare_bin_main(args.cli_args)
        if args.command == "signatures":
            return check_signatures_main(args.cli_args)
        if args.command == "deploy":
            return deploy_main(args.cli_args)

        parser.error(f"Unknown command: {args.command}")
        return 2
    finally:
        rom_logger.propagate = prior_propagate
        rom_logger.setLevel(prior_level)


if __name__ == "__main__":
    sys.exit(main())
