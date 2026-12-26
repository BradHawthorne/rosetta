#!/usr/bin/env python3
"""
Generate comprehensive ROM analysis reports.

Usage:
    Single ROM:
        python generate_rom_report.py <rom_file> [--output <report.md>]

    Batch mode (directory):
        python generate_rom_report.py --batch <directory> [--output-dir <dir>]

    JSON output:
        python generate_rom_report.py <rom_file> --json

    Summary only:
        python generate_rom_report.py --batch <directory> --summary-only
"""

import sys
import json
import hashlib
import argparse
from pathlib import Path
from datetime import datetime
from collections import defaultdict

# Add src to path
sys.path.insert(0, str(Path(__file__).parent.parent / "src"))

from romiigs.core.rom_file import RomFile, KNOWN_BANK_FINGERPRINTS, BankId, ROM_CONTRIBUTION_ISSUES
from romiigs.core.rom_definitions import RomDefinitionLoader


def generate_json_report(rom_path: Path) -> dict:
    """Generate ROM analysis as JSON data structure."""
    rom = RomFile.load(rom_path)
    loader = RomDefinitionLoader()

    bank_info = rom.identify_banks()
    vectors = rom.get_vectors()

    report = {
        "file": rom_path.name,
        "path": str(rom_path),
        "generated": datetime.now().isoformat(),
        "rom_info": {
            "size_bytes": rom.size,
            "size_kb": rom.size_kb,
            "type": rom.rom_type.name,
            "name": rom.rom_name,
            "checksum": rom.checksum,
        },
        "banks": {},
        "vectors": {
            "reset": f"${vectors.emu_reset:04X}",
            "irq": f"${vectors.emu_irq:04X}",
            "nmi": f"${vectors.emu_nmi:04X}",
            "native_irq": f"${vectors.native_irq:04X}",
            "native_nmi": f"${vectors.native_nmi:04X}",
        },
        "issues": [],
        "unknown_banks": [],
    }

    # Bank analysis
    for pos, info in sorted(bank_info.items()):
        report["banks"][pos] = {
            "bank_id": info['bank_id'],
            "rom_version": info['rom_version'],
            "checksum": info['checksum'],
            "identified": info['identified'],
        }

    # Bank order issues
    if rom.bank_order_info and rom.bank_order_info.is_flipped:
        report["issues"].append({
            "type": "bank_order_flipped",
            "details": rom.bank_order_info.issues,
        })

    # Unknown banks
    if rom.has_unknown_banks():
        report["unknown_banks"] = rom.get_unknown_bank_checksums()
        report["issues"].append({
            "type": "unknown_banks",
            "count": len(report["unknown_banks"]),
            "contribution_url": ROM_CONTRIBUTION_ISSUES,
        })

    # Components per bank
    for bank_id in [BankId.FC, BankId.FD, BankId.FE, BankId.FF]:
        if bank_id not in rom.banks:
            continue

        bank = rom.banks[bank_id]
        bank_cs = hashlib.md5(bank.data).hexdigest()[:16]
        bank_key = f"${bank_id.value:02X}"

        # Determine ROM ID for bank definition lookup
        rom_id_for_bank = _get_rom_id_for_checksum(bank_cs)
        bank_def = loader.load_bank(bank_id.name, rom_id_for_bank)

        components = []
        if bank_def and bank_def.components:
            for comp in bank_def.components:
                addr = f"${comp.address:06X}" if isinstance(comp.address, int) else comp.address
                components.append({
                    "id": comp.id,
                    "name": comp.name,
                    "address": addr,
                    "size": comp.size,
                    "description": comp.description,
                })

        if bank_key not in report:
            report[bank_key] = {}
        report[bank_key]["components"] = components

    return report


def _get_rom_id_for_checksum(bank_cs: str) -> str:
    """Determine ROM ID from bank checksum for definition lookup."""
    if bank_cs == "dbe41a805acef4f4" or bank_cs == "528356bdc123a63b":
        return "ROM04"  # Shared banks
    elif bank_cs == "bf5adc093be8562f":
        return "ROM04"
    elif bank_cs == "c75b0c6934d78b31":
        return "ROM04"
    elif bank_cs[:8] == "e39b6fb8":
        return "ROM03"
    elif bank_cs[:8] == "41dfb3c9" or bank_cs[:8] == "0e5f2c07":
        return "ROM03_TENSPEED"
    elif bank_cs[:8] == "22af4142" or bank_cs[:8] == "56269dfe":
        return "ALPHA"
    elif bank_cs[:8] == "fe428384" or bank_cs[:8] == "43ebac05":
        return "BT"
    else:
        return "ROM01"


def generate_report(rom_path: Path, output_path: Path = None) -> str:
    """Generate comprehensive ROM analysis report."""

    rom = RomFile.load(rom_path)
    loader = RomDefinitionLoader()

    lines = []
    lines.append(f"# ROM Analysis Report: {rom_path.name}")
    lines.append(f"\nGenerated: {datetime.now().strftime('%Y-%m-%d %H:%M:%S')}")
    lines.append("")

    # Basic info
    lines.append("## ROM Information")
    lines.append("")
    lines.append(f"| Property | Value |")
    lines.append(f"|----------|-------|")
    lines.append(f"| File | `{rom_path.name}` |")
    lines.append(f"| Size | {rom.size_kb} KB ({rom.size:,} bytes) |")
    lines.append(f"| Type | {rom.rom_type.name} |")
    lines.append(f"| Name | {rom.rom_name} |")
    lines.append(f"| Checksum | `{rom.checksum}` |")
    lines.append("")

    # Bank analysis
    lines.append("## Bank Analysis")
    lines.append("")

    bank_info = rom.identify_banks()

    lines.append("| Position | Bank | ROM Version | Checksum | Status |")
    lines.append("|----------|------|-------------|----------|--------|")

    for pos, info in sorted(bank_info.items()):
        status = "Identified" if info['identified'] else "**UNKNOWN**"
        lines.append(f"| {pos} | {info['bank_id'] or '?'} | {info['rom_version'] or 'Unknown'} | `{info['checksum'][:12]}...` | {status} |")

    lines.append("")

    # Bank order issues
    if rom.bank_order_info:
        if rom.bank_order_info.is_flipped:
            lines.append("### Bank Order Issues")
            lines.append("")
            lines.append("**WARNING: Banks are FLIPPED from expected order!**")
            lines.append("")
            for issue in rom.bank_order_info.issues:
                lines.append(f"- {issue}")
            lines.append("")

    # Vectors
    vectors = rom.get_vectors()
    lines.append("## CPU Vectors")
    lines.append("")
    lines.append("| Vector | Address |")
    lines.append("|--------|---------|")
    lines.append(f"| Reset | `${vectors.emu_reset:04X}` |")
    lines.append(f"| IRQ | `${vectors.emu_irq:04X}` |")
    lines.append(f"| NMI | `${vectors.emu_nmi:04X}` |")
    lines.append(f"| Native IRQ | `${vectors.native_irq:04X}` |")
    lines.append(f"| Native NMI | `${vectors.native_nmi:04X}` |")
    lines.append("")

    # Components from definitions
    lines.append("## Components")
    lines.append("")

    for bank_id in [BankId.FC, BankId.FD, BankId.FE, BankId.FF]:
        if bank_id not in rom.banks:
            continue

        bank = rom.banks[bank_id]
        bank_cs = hashlib.md5(bank.data).hexdigest()[:16]

        lines.append(f"### Bank ${bank_id.value:02X}")
        lines.append("")

        # Look up bank info
        known = KNOWN_BANK_FINGERPRINTS.get(bank_cs)
        if known:
            rom_ver, bid, desc = known
            lines.append(f"**{desc}**")
            lines.append("")

        # Try to load bank definition
        rom_id_for_bank = _get_rom_id_for_checksum(bank_cs)
        bank_def = loader.load_bank(bank_id.name, rom_id_for_bank)

        if bank_def and bank_def.components:
            lines.append("| Component | Address | Size | Description |")
            lines.append("|-----------|---------|------|-------------|")

            for comp in bank_def.components:
                addr = f"${comp.address:06X}" if isinstance(comp.address, int) else comp.address
                size = f"{comp.size:,}" if comp.size else "?"
                desc = comp.description[:50] + "..." if len(comp.description) > 50 else comp.description
                lines.append(f"| {comp.name} | `{addr}` | {size} | {desc} |")

            lines.append("")
        else:
            lines.append("*No component definitions available for this bank variant.*")
            lines.append("")

    # Unknown banks warning
    if rom.has_unknown_banks():
        lines.append("## Unknown Banks Detected")
        lines.append("")
        lines.append("This ROM contains banks not in the fingerprint database:")
        lines.append("")
        for cs in rom.get_unknown_bank_checksums():
            lines.append(f"- `{cs}`")
        lines.append("")
        lines.append("Please consider contributing this ROM's fingerprint metadata to expand coverage.")
        lines.append(
            "Open a GitHub issue with the ROM fingerprint/hash metadata only "
            f"(never send copyrighted ROM images): **{ROM_CONTRIBUTION_ISSUES}**"
        )
        lines.append("")

    report = "\n".join(lines)

    if output_path:
        output_path.write_text(report)
        print(f"Report saved to: {output_path}")

    return report


def generate_batch_summary(reports: list[dict]) -> str:
    """Generate summary report from batch processing results."""
    lines = []
    lines.append("# ROM Collection Summary Report")
    lines.append(f"\nGenerated: {datetime.now().strftime('%Y-%m-%d %H:%M:%S')}")
    lines.append(f"\n**Total ROMs analyzed:** {len(reports)}")
    lines.append("")

    # Categorize by ROM type
    by_type = defaultdict(list)
    for r in reports:
        by_type[r["rom_info"]["type"]].append(r)

    lines.append("## ROMs by Type")
    lines.append("")
    lines.append("| Type | Count | Files |")
    lines.append("|------|-------|-------|")
    for rom_type, roms in sorted(by_type.items()):
        files = ", ".join(r["file"] for r in roms[:3])
        if len(roms) > 3:
            files += f" (+{len(roms)-3} more)"
        lines.append(f"| {rom_type} | {len(roms)} | {files} |")
    lines.append("")

    # Unique bank fingerprints found
    all_banks = set()
    unknown_banks = set()
    for r in reports:
        for pos, bank in r["banks"].items():
            all_banks.add(bank["checksum"][:16])
            if not bank["identified"]:
                unknown_banks.add(bank["checksum"][:16])

    lines.append("## Bank Coverage")
    lines.append("")
    lines.append(f"- **Unique banks found:** {len(all_banks)}")
    lines.append(f"- **Identified banks:** {len(all_banks) - len(unknown_banks)}")
    lines.append(f"- **Unknown banks:** {len(unknown_banks)}")
    lines.append("")

    # Issues summary
    issues_count = sum(1 for r in reports if r.get("issues"))
    flipped_count = sum(1 for r in reports
                       for issue in r.get("issues", [])
                       if issue["type"] == "bank_order_flipped")

    if issues_count > 0:
        lines.append("## Issues Found")
        lines.append("")
        lines.append(f"- **ROMs with issues:** {issues_count}")
        lines.append(f"- **Flipped bank order:** {flipped_count}")
        lines.append("")

        # List flipped ROMs
        if flipped_count > 0:
            lines.append("### Flipped Bank Order")
            lines.append("")
            for r in reports:
                for issue in r.get("issues", []):
                    if issue["type"] == "bank_order_flipped":
                        lines.append(f"- `{r['file']}`")
            lines.append("")

    # Unknown banks needing contribution
    if unknown_banks:
        lines.append("## Unknown Banks (Contribution Needed)")
        lines.append("")
        lines.append("The following bank checksums are not in the database:")
        lines.append("")
        for cs in sorted(unknown_banks):
            lines.append(f"- `{cs}`")
        lines.append("")
        lines.append(
            "Open a GitHub issue with the unknown bank fingerprint/hash metadata only "
            f"(never send copyrighted ROM images): **{ROM_CONTRIBUTION_ISSUES}**"
        )
        lines.append("")

    # Detailed list
    lines.append("## All ROMs Analyzed")
    lines.append("")
    lines.append("| File | Type | Size | Banks | Status |")
    lines.append("|------|------|------|-------|--------|")
    for r in sorted(reports, key=lambda x: x["file"]):
        banks = len(r["banks"])
        status = "OK" if not r.get("issues") else "Issues"
        lines.append(f"| {r['file']} | {r['rom_info']['type']} | {r['rom_info']['size_kb']}KB | {banks} | {status} |")

    return "\n".join(lines)


def process_batch(input_dir: Path, output_dir: Path = None, summary_only: bool = False) -> list[dict]:
    """Process all ROM files in a directory."""
    rom_extensions = {".bin", ".rom"}
    rom_files = [f for f in input_dir.iterdir()
                 if f.is_file() and f.suffix.lower() in rom_extensions]

    print(f"Found {len(rom_files)} ROM files in {input_dir}")

    reports = []
    for rom_path in sorted(rom_files):
        try:
            print(f"Processing: {rom_path.name}...")
            report = generate_json_report(rom_path)
            reports.append(report)

            if output_dir and not summary_only:
                # Save individual report
                out_file = output_dir / f"{rom_path.stem}_report.md"
                md_report = generate_report(rom_path)
                out_file.write_text(md_report)

                # Also save JSON
                json_file = output_dir / f"{rom_path.stem}_report.json"
                json_file.write_text(json.dumps(report, indent=2))

        except Exception as e:
            print(f"  Error: {e}")

    # Generate and save summary
    if reports:
        summary = generate_batch_summary(reports)
        print(f"\n{summary}")

        if output_dir:
            summary_file = output_dir / "_SUMMARY.md"
            summary_file.write_text(summary)
            print(f"\nSummary saved to: {summary_file}")

            # Save all reports as single JSON
            all_reports_file = output_dir / "_all_reports.json"
            all_reports_file.write_text(json.dumps(reports, indent=2))
            print(f"All reports saved to: {all_reports_file}")

    return reports


def main():
    parser = argparse.ArgumentParser(
        description="Generate ROM analysis reports",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog="""
Examples:
  Single ROM:
    python generate_rom_report.py rom.bin
    python generate_rom_report.py rom.bin --output report.md

  Batch mode:
    python generate_rom_report.py --batch ./roms/
    python generate_rom_report.py --batch ./roms/ --output-dir ./reports/

  JSON output:
    python generate_rom_report.py rom.bin --json
        """
    )
    parser.add_argument("rom_file", type=Path, nargs="?", help="ROM file to analyze")
    parser.add_argument("--output", "-o", type=Path, help="Output file (default: stdout)")
    parser.add_argument("--json", "-j", action="store_true", help="Output as JSON")
    parser.add_argument("--batch", "-b", type=Path, help="Batch process directory")
    parser.add_argument("--output-dir", type=Path, help="Output directory for batch mode")
    parser.add_argument("--summary-only", action="store_true", help="Only generate summary in batch mode")
    args = parser.parse_args()

    if args.batch:
        if not args.batch.is_dir():
            print(f"Error: Not a directory: {args.batch}")
            sys.exit(1)

        if args.output_dir:
            args.output_dir.mkdir(parents=True, exist_ok=True)

        process_batch(args.batch, args.output_dir, args.summary_only)

    elif args.rom_file:
        if not args.rom_file.exists():
            print(f"Error: ROM file not found: {args.rom_file}")
            sys.exit(1)

        if args.json:
            report = generate_json_report(args.rom_file)
            output = json.dumps(report, indent=2)
            if args.output:
                args.output.write_text(output)
                print(f"JSON report saved to: {args.output}")
            else:
                print(output)
        else:
            report = generate_report(args.rom_file, args.output)
            if not args.output:
                print(report)
    else:
        parser.print_help()
        sys.exit(1)


if __name__ == "__main__":
    main()
