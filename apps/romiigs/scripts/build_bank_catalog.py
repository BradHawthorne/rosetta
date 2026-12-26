#!/usr/bin/env python3
"""
Build comprehensive bank catalog from all available IIGS ROM images.

Extracts each 64KB bank, computes checksums, and builds a catalog that maps:
  checksum -> {rom_version, bank_id, description, identical_to, diff_info}

This allows automatic identification of any bank from any ROM version.
"""

import sys
import json
import hashlib
from pathlib import Path
from dataclasses import dataclass, field, asdict
from typing import Optional
from datetime import datetime

# Bank size
BANK_SIZE = 0x10000  # 64KB

# ROM layouts
LAYOUT_256K = {
    0x00000: "FC",
    0x10000: "FD",
    0x20000: "FE",
    0x30000: "FF",
}

LAYOUT_128K_FULL = {
    0x00000: "FE",
    0x10000: "FF",
}

LAYOUT_128K_CHIP_FCFD = {
    0x00000: "FC",
    0x10000: "FD",
}

LAYOUT_128K_CHIP_FEFF = {
    0x00000: "FE",  # Or FF if flipped
    0x10000: "FF",  # Or FE if flipped
}


@dataclass
class BankInfo:
    """Information about a single bank."""
    checksum: str  # MD5 hex (first 16 chars)
    full_md5: str  # Full MD5
    bank_id: str  # FC, FD, FE, FF
    rom_version: str  # ROM00, ROM01, ROM03, ROM04, etc.
    rom_file: str  # Source filename
    description: str = ""
    identical_to: list[str] = field(default_factory=list)  # Other checksums this matches
    size: int = BANK_SIZE

    # Analysis results (for $FF banks)
    components_identical_to_rom04: list[str] = field(default_factory=list)
    components_different_from_rom04: list[str] = field(default_factory=list)
    similarity_to_rom04: float = 0.0


@dataclass
class BankCatalog:
    """Catalog of all known banks."""
    generated_date: str = ""
    banks: dict[str, BankInfo] = field(default_factory=dict)  # checksum -> BankInfo

    # Cross-reference: which banks are identical
    identical_groups: list[list[str]] = field(default_factory=list)

    # ROM version summary
    rom_versions: dict[str, dict] = field(default_factory=dict)


def extract_banks(rom_data: bytes, filename: str) -> list[tuple[str, bytes, str]]:
    """
    Extract banks from ROM data.

    Returns: list of (bank_id, bank_data, rom_version_hint)
    """
    banks = []
    size = len(rom_data)
    name_lower = filename.lower()

    # Determine layout based on size and filename
    if size == 262144:  # 256KB
        layout = LAYOUT_256K
        if 'rom 4' in name_lower or 'rom04' in name_lower:
            version = "ROM04"
        elif 'tenspeed' in name_lower:
            version = "ROM03_TENSPEED"
        elif 'rom 3' in name_lower or 'rom03' in name_lower or 'gsrom03' in name_lower:
            version = "ROM03"
        else:
            version = "UNKNOWN_256K"

        for offset, bank_id in layout.items():
            bank_data = rom_data[offset:offset + BANK_SIZE]
            banks.append((bank_id, bank_data, version))

    elif size == 131072:  # 128KB
        # Determine type from filename
        if 'fc-fd' in name_lower or '0728' in name_lower or '0737' in name_lower:
            # FC-FD chip dump
            layout = LAYOUT_128K_CHIP_FCFD
            version = "ROM03_CHIP"
        elif 'ff-fe' in name_lower or 'fe-ff' in name_lower or '0748' in name_lower or '0749' in name_lower:
            # FE-FF chip dump (may be flipped)
            layout = LAYOUT_128K_CHIP_FEFF
            version = "ROM03_CHIP"
        elif 'rom 01' in name_lower or 'rom01' in name_lower or 'gsrom01' in name_lower or '0077' in name_lower:
            layout = LAYOUT_128K_FULL
            version = "ROM01"
        elif 'rom 00' in name_lower or 'rom00' in name_lower:
            layout = LAYOUT_128K_FULL
            version = "ROM00"
        elif 'alpha' in name_lower:
            layout = LAYOUT_128K_FULL
            version = "ALPHA"
        elif 'bt rom' in name_lower:
            layout = LAYOUT_128K_FULL
            version = "BT"
        elif 'pvt92' in name_lower:
            layout = LAYOUT_128K_FULL
            version = "PVT92"
        else:
            layout = LAYOUT_128K_FULL
            version = "UNKNOWN_128K"

        for offset, bank_id in layout.items():
            bank_data = rom_data[offset:offset + BANK_SIZE]
            banks.append((bank_id, bank_data, version))

    return banks


def compute_checksum(data: bytes) -> tuple[str, str]:
    """Compute MD5 checksum, return (short, full)."""
    full = hashlib.md5(data).hexdigest()
    return full[:16], full


def is_all_zeros(data: bytes) -> bool:
    """Check if data is all zeros."""
    return all(b == 0 for b in data)


def is_all_ff(data: bytes) -> bool:
    """Check if data is all 0xFF (erased EPROM)."""
    return all(b == 0xFF for b in data)


def calculate_similarity(data1: bytes, data2: bytes) -> float:
    """Calculate byte-level similarity."""
    if len(data1) != len(data2):
        return 0.0
    matches = sum(1 for a, b in zip(data1, data2) if a == b)
    return matches / len(data1)


def detect_bank_id_by_content(data: bytes) -> Optional[str]:
    """Try to detect bank ID by content signatures.

    NOTE: this heuristic can only ever answer "FF" or None -- it recognises the
    reset vector / serial JMP that live in bank $FF but has no positive test for
    $FE.  It is therefore FF-biased and must NOT be used as the primary bank_id
    decision (that is the majority vote in main()); it is only a last-resort
    tie-breaker when the cross-dump vote is exactly split.
    """
    # Bank $FF: Has reset vector at end, often starts with JMP
    if len(data) >= 0x10000:
        # Check for valid reset vector (points to $FAxx-$FFxx)
        reset_lo = data[0xFFFC]
        reset_hi = data[0xFFFD]
        reset_vec = reset_lo | (reset_hi << 8)
        if 0xFA00 <= reset_vec <= 0xFFFF:
            return "FF"

        # Check for Serial driver signature (JMP $000C at start)
        if data[0:3] == bytes([0x4C, 0x0C, 0x00]):
            return "FF"

    # Bank $FE: Tool Locator at start
    # Typically has dispatch tables

    # Bank $FC/$FD: Toolbox code
    # Hard to distinguish without more analysis

    return None


def analyze_bank_ff(bank_data: bytes, rom04_ff: Optional[bytes]) -> dict:
    """Analyze Bank $FF against ROM 04 reference."""
    result = {
        "components_identical": [],
        "components_similar": [],
        "components_different": [],
        "overall_similarity": 0.0
    }

    if rom04_ff is None:
        return result

    # Component boundaries (from ROM 04 documentation)
    components = {
        "Serial": (0x0000, 0x1C06),
        "AppleTalk": (0x1C06, 0x1C09),
        "AD35": (0x3400, 0x5600),
        "SmartPort": (0x5600, 0x6400),
        "Diagnostics": (0x6400, 0x7600),
        "Monitor": (0x7600, 0xC000),
        "SlotROMs": (0xC000, 0xC800),
        "VideoFW": (0xC800, 0xD000),
        "Applesoft": (0xD000, 0x10000),
    }

    for name, (start, end) in components.items():
        region1 = bank_data[start:end]
        region2 = rom04_ff[start:end]

        if region1 == region2:
            result["components_identical"].append(name)
        else:
            sim = calculate_similarity(region1, region2)
            if sim >= 0.95:
                result["components_similar"].append((name, sim))
            else:
                result["components_different"].append((name, sim))

    result["overall_similarity"] = calculate_similarity(bank_data, rom04_ff)
    return result


def main():
    project_root = Path(__file__).resolve().parents[2]
    roms_dir = project_root / "roms"
    output_dir = project_root / "romiigs" / "resources" / "rom_definitions"

    print("=" * 70)
    print("IIGS ROM Bank Catalog Builder")
    print("=" * 70)

    # Find all IIGS ROM files
    rom_files = []
    for f in roms_dir.iterdir():
        if not f.is_file():
            continue
        name = f.name
        size = f.stat().st_size
        # Filter to IIGS ROMs
        if ('IIGS' in name or 'GSROM' in name) and size in (131072, 262144):
            if not name.endswith('.pdf'):
                rom_files.append(f)

    print(f"\nFound {len(rom_files)} IIGS ROM files")

    # Load ROM 04 as reference
    rom04_path = roms_dir / "Apple IIGS ROM 4.bin"
    rom04_data = rom04_path.read_bytes() if rom04_path.exists() else None
    rom04_ff = rom04_data[0x30000:0x40000] if rom04_data else None

    # Extract and catalog all banks
    catalog = BankCatalog(generated_date=datetime.now().isoformat()[:10])
    all_banks = []  # (checksum, bank_id, version, filename, data)

    print("\nExtracting banks...")
    for rom_path in sorted(rom_files):
        rom_data = rom_path.read_bytes()
        banks = extract_banks(rom_data, rom_path.name)

        for bank_id, bank_data, version in banks:
            if is_all_zeros(bank_data):
                print(f"  SKIP: {rom_path.name} bank ${bank_id} - all zeros")
                continue
            if is_all_ff(bank_data):
                print(f"  SKIP: {rom_path.name} bank ${bank_id} - all 0xFF (erased)")
                continue

            short_md5, full_md5 = compute_checksum(bank_data)
            all_banks.append((short_md5, bank_id, version, rom_path.name, bank_data))

    print(f"\nExtracted {len(all_banks)} valid banks")

    # Build catalog, merging duplicates
    print("\nBuilding catalog...")
    checksum_to_banks = {}  # checksum -> list of (bank_id, version, filename)
    checksum_to_data = {}   # checksum -> bank_data

    for short_md5, bank_id, version, filename, data in all_banks:
        if short_md5 not in checksum_to_banks:
            checksum_to_banks[short_md5] = []
            checksum_to_data[short_md5] = data
        checksum_to_banks[short_md5].append((bank_id, version, filename))

    print(f"Found {len(checksum_to_banks)} unique bank checksums")

    # Create BankInfo for each unique bank
    for checksum, occurrences in checksum_to_banks.items():
        # Use first occurrence as primary
        bank_id, version, filename = occurrences[0]

        # Build description from all occurrences
        versions = set(v for _, v, _ in occurrences)
        files = [f for _, _, f in occurrences]

        if len(versions) > 1:
            version_str = "/".join(sorted(versions))
        else:
            version_str = version

        # Determine canonical bank_id.  Chip dumps can flip FE<->FF (banks
        # stored in the "wrong" socket order), so a single checksum may be
        # tagged with more than one bank_id across dumps.  Resolve by MAJORITY
        # VOTE across all occurrences -- the flipped dumps are the minority, so
        # the true socket the bank belongs in wins.  (The old code trusted
        # occurrences[0] and a content sniff that could ONLY ever answer "FF",
        # which mislabelled the ROM01/PVT92 $FE bank as $FF.)  Content-based
        # detection is used only to break an exact tie.
        bank_id_votes = [b for b, _, _ in occurrences]
        if len(set(bank_id_votes)) > 1:
            from collections import Counter
            ranked = Counter(bank_id_votes).most_common()
            if len(ranked) >= 2 and ranked[0][1] == ranked[1][1]:
                # Exact tie -> fall back to content sniff, else first occurrence
                detected = detect_bank_id_by_content(checksum_to_data[checksum])
                bank_id = detected if detected else ranked[0][0]
            else:
                bank_id = ranked[0][0]

        info = BankInfo(
            checksum=checksum,
            full_md5=hashlib.md5(checksum_to_data[checksum]).hexdigest(),
            bank_id=bank_id,
            rom_version=version_str,
            rom_file=files[0] if len(files) == 1 else f"{len(files)} files",
            description=f"Bank ${bank_id} from {version_str}",
        )

        # Track which other banks this is identical to
        if len(occurrences) > 1:
            info.identical_to = [f"{v}:{b}" for b, v, _ in occurrences[1:]]

        # For Bank $FF, analyze against ROM 04
        if bank_id == "FF" and rom04_ff and version != "ROM04":
            analysis = analyze_bank_ff(checksum_to_data[checksum], rom04_ff)
            info.components_identical_to_rom04 = analysis["components_identical"]
            info.components_different_from_rom04 = [
                f"{name}:{sim:.1%}" for name, sim in analysis["components_different"]
            ]
            info.similarity_to_rom04 = analysis["overall_similarity"]

        catalog.banks[checksum] = info

    # Find identical groups (banks shared across ROM versions)
    print("\nFinding identical bank groups...")
    identical_groups = []
    for checksum, occurrences in checksum_to_banks.items():
        if len(occurrences) > 1:
            group = [f"{v}:${b}" for b, v, _ in occurrences]
            identical_groups.append(group)
            print(f"  {checksum}: {', '.join(group)}")

    catalog.identical_groups = identical_groups

    # Build ROM version summary
    print("\nBuilding ROM version summary...")
    rom_versions = {}
    # For each (rom_version, bank_id) keep the MOST-SPECIFIC checksum: a bank
    # whose rom_version names only this ROM (e.g. "ROM01") beats one shared
    # across several ROMs (e.g. "PVT92/ROM01"), so a ROM's own dedicated bank
    # wins over one that is merely byte-identical in some other dump.  This
    # makes the summary deterministic instead of "whichever was iterated last".
    _bank_specificity = {}  # (ver, bank_id) -> version-count of chosen checksum
    for checksum, info in catalog.banks.items():
        n_versions = len(info.rom_version.split("/"))
        for ver in info.rom_version.split("/"):
            rv = rom_versions.setdefault(ver, {"banks": {}, "files": set()})
            key = (ver, info.bank_id)
            if info.bank_id not in rv["banks"] or n_versions < _bank_specificity.get(key, 1 << 30):
                rv["banks"][info.bank_id] = checksum
                _bank_specificity[key] = n_versions

    # Convert sets to lists for JSON
    for ver in rom_versions:
        rom_versions[ver]["files"] = list(rom_versions[ver].get("files", []))
    catalog.rom_versions = rom_versions

    # Print summary
    print("\n" + "=" * 70)
    print("BANK CATALOG SUMMARY")
    print("=" * 70)

    print("\nBy Bank ID:")
    for bank_id in ["FC", "FD", "FE", "FF"]:
        banks = [(cs, info) for cs, info in catalog.banks.items() if info.bank_id == bank_id]
        print(f"\n  Bank ${bank_id}: {len(banks)} unique variants")
        for cs, info in banks:
            sim_str = ""
            if info.similarity_to_rom04 > 0:
                sim_str = f" ({info.similarity_to_rom04*100:.1f}% similar to ROM04)"
            print(f"    {cs}: {info.rom_version}{sim_str}")

    print("\n\nShared Banks (identical across ROM versions):")
    for group in identical_groups:
        print(f"  {group}")

    # Save catalog as JSON
    catalog_path = output_dir / "bank_catalog.json"

    # Convert to dict for JSON serialization
    catalog_dict = {
        "generated_date": catalog.generated_date,
        "description": "IIGS ROM Bank Catalog - maps checksums to bank definitions",
        "usage": "Look up a bank by its MD5 checksum (first 16 hex chars) to identify ROM version and get documentation",
        "banks": {cs: asdict(info) for cs, info in catalog.banks.items()},
        "identical_groups": catalog.identical_groups,
        "rom_versions": catalog.rom_versions,
    }

    with open(catalog_path, 'w') as f:
        json.dump(catalog_dict, f, indent=2)

    print(f"\n\nCatalog saved to: {catalog_path}")

    # Also generate a quick-reference fingerprint file
    fingerprint_path = output_dir / "bank_fingerprints.py"
    with open(fingerprint_path, 'w') as f:
        f.write('"""Auto-generated bank fingerprint database."""\n\n')
        f.write('# Generated: ' + catalog.generated_date + '\n\n')
        f.write('BANK_FINGERPRINTS = {\n')
        for cs, info in sorted(catalog.banks.items()):
            f.write(f'    "{cs}": ("{info.rom_version}", "${info.bank_id}", "{info.description}"),\n')
        f.write('}\n')

    print(f"Fingerprints saved to: {fingerprint_path}")


if __name__ == "__main__":
    main()
