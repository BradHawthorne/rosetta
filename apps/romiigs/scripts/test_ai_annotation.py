#!/usr/bin/env python3
"""CLI script to test AI annotation on a ROM component.

Usage:
    python scripts/test_ai_annotation.py <rom_file> [--component NAME] [--start ADDR] [--end ADDR]

Examples:
    python scripts/test_ai_annotation.py roms/GSROM03.bin --component "Tool Locator"
    python scripts/test_ai_annotation.py roms/GSROM03.bin --start 0xFC0000 --end 0xFC0100
"""

import argparse
import asyncio
import sys
from pathlib import Path

# Add src to path
sys.path.insert(0, str(Path(__file__).parent.parent / "src"))

from romiigs.core.rom_file import RomFile, RomType
from romiigs.core.disasm import Disassembler
from romiigs.core.ai_annotation import AnnotationEngine, AnnotationProgress


def parse_address(s: str) -> int:
    """Parse address from hex string."""
    s = s.strip().lower()
    if s.startswith("0x") or s.startswith("$"):
        return int(s.replace("$", "0x"), 16)
    return int(s, 16)


def progress_callback(progress: AnnotationProgress):
    """Print progress updates."""
    if progress.total_chunks > 0:
        pct = 100 * progress.completed_chunks / progress.total_chunks
        print(f"\r[{pct:5.1f}%] Chunk {progress.completed_chunks}/{progress.total_chunks} | "
              f"{progress.annotated_instructions} annotations | {progress.status}",
              end="", flush=True)


async def run_annotation(
    rom_path: Path,
    component_name: str = "",
    start_addr: int = 0,
    end_addr: int = 0,
    ollama_host: str = "http://localhost:11434",
    model: str = "glm-4.7:cloud",
):
    """Run AI annotation on a ROM."""
    print(f"Loading ROM: {rom_path}")
    rom = RomFile.load(rom_path)
    print(f"  Type: {rom.rom_type.name if rom.rom_type else 'Unknown'}")
    print(f"  Size: {len(rom.data):,} bytes")
    print(f"  Checksum: {rom.checksum}")

    # Find component if specified
    if component_name and rom.components:
        for comp in rom.components:
            if component_name.lower() in comp.name.lower():
                start_addr = comp.address
                end_addr = comp.address + comp.size
                print(f"\nFound component: {comp.name}")
                print(f"  Address: ${start_addr:06X} - ${end_addr:06X}")
                print(f"  Size: {comp.size:,} bytes")
                break
        else:
            print(f"\nComponent '{component_name}' not found. Available components:")
            for comp in rom.components:
                print(f"  - {comp.name} (${comp.address:06X}, {comp.size:,} bytes)")
            return

    if start_addr == 0 or end_addr == 0:
        print("\nNo address range specified. Use --component or --start/--end")
        if rom.components:
            print("\nAvailable components:")
            for comp in rom.components:
                print(f"  - {comp.name} (${comp.address:06X}, {comp.size:,} bytes)")
        return

    # Find the bank containing this range
    bank_data = None
    base_address = 0
    for bank_id, bank in rom.banks.items():
        if bank.address <= start_addr < bank.address + len(bank.data):
            bank_data = bank.data
            base_address = bank.address
            print(f"\nUsing bank ${bank_id.value:02X} (base ${base_address:06X})")
            break

    if bank_data is None:
        print(f"\nError: Address ${start_addr:06X} not found in any ROM bank")
        return

    # Create disassembler
    disasm = Disassembler()

    # Create annotation engine
    print(f"\nConnecting to Ollama at {ollama_host}")
    print(f"Model: {model}")

    engine = AnnotationEngine(
        ollama_host=ollama_host,
        rom_data=bank_data,
        base_address=base_address,
        disassembler=disasm,
        rom_checksum=rom.checksum,
        model=model,
    )

    # Run annotation
    print(f"\nAnnotating ${start_addr:06X} - ${end_addr:06X}...")
    print("-" * 60)

    results = await engine.annotate_range(
        start_addr,
        end_addr,
        component_name,
        progress_callback,
    )

    print("\n" + "-" * 60)

    # Show results
    total_annotations = sum(len(r.annotations) for r in results)
    print(f"\nGenerated {total_annotations} annotations across {len(results)} chunks\n")

    # Save results FIRST (before display which might fail on Unicode)
    if total_annotations > 0:
        save_path = engine.save_results(results)
        print(f"Saved annotations to: {save_path}\n")

    # Print sample annotations (first 50 only to avoid console overflow)
    printed = 0
    max_to_print = 50
    for result in results:
        if printed >= max_to_print:
            break
        if result.block_summary:
            # Sanitize for console output
            summary = result.block_summary.encode('ascii', 'replace').decode('ascii')
            print(f"--- Block ${result.start_address:06X}-${result.end_address:06X}: {summary[:100]}")

        for addr, comment in sorted(result.annotations.items()):
            if printed >= max_to_print:
                break
            # Sanitize comment for console output
            safe_comment = comment.encode('ascii', 'replace').decode('ascii')
            # Get the disassembly for context
            offset = addr - base_address
            if 0 <= offset < len(bank_data):
                # Disassemble a small range starting at this address
                lines = disasm.disassemble_range(bank_data[offset:offset+4], addr)
                if lines:
                    line = lines[0]
                    print(f"${addr:06X}  {line.mnemonic:6} {line.operand:12} ; {safe_comment}")
                else:
                    print(f"${addr:06X}  {'':19} ; {safe_comment}")
            else:
                print(f"${addr:06X}  {'':19} ; {safe_comment}")
            printed += 1

        if result.annotations and printed < max_to_print:
            print()

    if total_annotations > max_to_print:
        print(f"\n... and {total_annotations - max_to_print} more annotations (see saved JSON file)")


def main():
    parser = argparse.ArgumentParser(
        description="Test AI annotation on a ROM component",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog=__doc__,
    )
    parser.add_argument("rom_file", type=Path, help="Path to ROM file")
    parser.add_argument("--component", "-c", type=str, default="",
                        help="Component name to annotate (partial match)")
    parser.add_argument("--start", "-s", type=str, default="0",
                        help="Start address (hex, e.g., 0xFC0000 or $FC0000)")
    parser.add_argument("--end", "-e", type=str, default="0",
                        help="End address (hex)")
    parser.add_argument("--host", type=str, default="http://localhost:11434",
                        help="Ollama host URL")
    parser.add_argument("--model", type=str, default="glm-4.7:cloud",
                        help="Model name")
    parser.add_argument("--list", "-l", action="store_true",
                        help="List components and exit")

    args = parser.parse_args()

    if not args.rom_file.exists():
        print(f"Error: ROM file not found: {args.rom_file}")
        sys.exit(1)

    if args.list:
        rom = RomFile.load(args.rom_file)
        print(f"ROM: {args.rom_file.name}")
        print(f"Type: {rom.rom_type.name if rom.rom_type else 'Unknown'}")
        if rom.components:
            print(f"\nComponents ({len(rom.components)}):")
            for comp in rom.components:
                print(f"  {comp.name:30} ${comp.address:06X}  {comp.size:6,} bytes")
        else:
            print("\nNo components defined for this ROM")
        sys.exit(0)

    asyncio.run(run_annotation(
        args.rom_file,
        component_name=args.component,
        start_addr=parse_address(args.start),
        end_addr=parse_address(args.end),
        ollama_host=args.host,
        model=args.model,
    ))


if __name__ == "__main__":
    main()
