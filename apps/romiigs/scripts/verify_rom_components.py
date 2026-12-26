"""Verify ROM component addresses and sizes against actual ROM binaries."""

import json
from pathlib import Path

# Paths (repo-relative)
PROJECT_ROOT = Path(__file__).resolve().parents[2]
definitions_path = PROJECT_ROOT / "romiigs" / "resources" / "rom_definitions"
rom4_path = PROJECT_ROOT / "romiigs" / "test_data" / "rom4"
components_path = rom4_path / "components"

# Component ID to binary file mapping
COMPONENT_FILES = {
    "SERIAL": "serial.bin",
    "AD35": "ad35driver.bin",
    "SMARTPORT": "smartport.bin",
    "DIAG": "diag.bin",
    "MONITOR": "monitor.bin",
    "APPLESOFT": "applesoft.bin",
    "SLOT_C1": "c1xx.bin",
    "SLOT_C2": "c2xx.bin",
    "SLOT_C3": "c3xx.bin",
    "SLOT_C4": "c4xx.bin",
    "SLOT_C5": "c5xx.bin",
    "SLOT_C6": "c6xx.bin",
    "SLOT_C7": "c7xx.bin",
}


def load_rom_definition():
    """Load the ROM04 definition."""
    def_file = definitions_path / "rom04.json"
    with open(def_file) as f:
        return json.load(f)


def verify_sizes():
    """Verify component sizes match binary files."""
    rom_def = load_rom_definition()

    print("Component Size Verification")
    print("=" * 70)
    print(f"{'Component':<20} {'Defined':<12} {'Actual':<12} {'Status'}")
    print("-" * 70)

    all_match = True
    for comp in rom_def.get("components", []):
        comp_id = comp.get("id")
        defined_size = comp.get("size", 0)

        bin_file = COMPONENT_FILES.get(comp_id)
        if bin_file:
            bin_path = components_path / bin_file
            if bin_path.exists():
                actual_size = bin_path.stat().st_size
                if defined_size == actual_size:
                    status = "OK"
                else:
                    status = f"MISMATCH (diff: {actual_size - defined_size:+d})"
                    all_match = False
                print(f"{comp_id:<20} {defined_size:<12} {actual_size:<12} {status}")
            else:
                print(f"{comp_id:<20} {defined_size:<12} {'N/A':<12} (file not found)")
        else:
            print(f"{comp_id:<20} {defined_size:<12} {'N/A':<12} (no binary)")

    print("-" * 70)
    if all_match:
        print("All component sizes match!")
    else:
        print("Some size mismatches found.")
    print()
    return all_match


def verify_addresses():
    """Verify component addresses by checking first bytes against ROM bank."""
    rom_def = load_rom_definition()
    bank_ff_path = rom4_path / "bank_FF.bin"

    if not bank_ff_path.exists():
        print("Bank FF binary not found!")
        return False

    bank_data = bank_ff_path.read_bytes()

    print("Component Address Verification (Bank $FF)")
    print("=" * 70)
    print(f"{'Component':<20} {'Address':<12} {'First Bytes':<20} {'Status'}")
    print("-" * 70)

    all_match = True
    for comp in rom_def.get("components", []):
        comp_id = comp.get("id")
        address_str = comp.get("address", "0")
        address = int(address_str, 16)

        # Calculate offset within Bank $FF (addresses $FF0000-$FFFFFF)
        if address >= 0xFF0000 and address <= 0xFFFFFF:
            offset = address - 0xFF0000

            # Get first 4 bytes from ROM
            if offset + 4 <= len(bank_data):
                rom_bytes = bank_data[offset:offset + 4]
                rom_hex = " ".join(f"{b:02X}" for b in rom_bytes)

                # Get first 4 bytes from component binary if available
                bin_file = COMPONENT_FILES.get(comp_id)
                if bin_file:
                    bin_path = components_path / bin_file
                    if bin_path.exists():
                        comp_data = bin_path.read_bytes()[:4]
                        comp_hex = " ".join(f"{b:02X}" for b in comp_data)

                        if rom_bytes == comp_data:
                            status = "OK"
                        else:
                            status = f"MISMATCH (comp: {comp_hex})"
                            all_match = False
                    else:
                        status = "(no binary)"
                else:
                    status = "(no binary)"

                print(f"{comp_id:<20} ${address:06X}    {rom_hex:<20} {status}")
            else:
                print(f"{comp_id:<20} ${address:06X}    {'OUT OF RANGE':<20}")
        else:
            print(f"{comp_id:<20} ${address:06X}    {'NOT IN BANK FF':<20}")

    print("-" * 70)
    if all_match:
        print("All component addresses verified!")
    else:
        print("Some address mismatches found.")
    print()
    return all_match


def main():
    """Run all verifications."""
    print("ROM04 Component Verification")
    print("=" * 70)
    print()

    sizes_ok = verify_sizes()
    addresses_ok = verify_addresses()

    print("=" * 70)
    if sizes_ok and addresses_ok:
        print("All verifications passed!")
    else:
        print("Some verifications failed - review definitions.")


if __name__ == "__main__":
    main()
