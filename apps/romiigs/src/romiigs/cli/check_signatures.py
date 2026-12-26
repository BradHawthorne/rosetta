#!/usr/bin/env python3
"""
check_signatures.py - Verify key signatures in ROM Bank $FF

Usage:
    romiigs-signatures <bank_ff.bin>
"""

import argparse
import sys
from pathlib import Path

# Known signatures and their expected values
SIGNATURES = {
    'serial_entry': {
        'offset': 0x0000,
        'desc': 'Serial driver entry (JML to $FE)',
        'check': lambda d: d[0] == 0x5C,  # JML opcode
    },
    'atpatch': {
        'offset': 0x1C06,
        'desc': 'AppleTalk patch (JML $FE000C)',
        'expected': bytes([0x5C, 0x0C, 0x00, 0xFE]),  # JML $FE000C
    },
    'smartport_table': {
        'offset': 0x5600,
        'desc': 'SmartPort lookup table start',
        'check': lambda d: True,  # Just show bytes
    },
    'diag_entry': {
        'offset': 0x6400,
        'desc': 'Diagnostics entry',
        'check': lambda d: True,
    },
    'monitor_entry': {
        'offset': 0x7600,
        'desc': 'Monitor entry',
        'check': lambda d: True,
    },
    'c1xx_id': {
        'offset': 0xC1FB,
        'desc': 'Slot 1 ID bytes',
        'check': lambda d: True,
    },
    'c1xx_version': {
        'offset': 0xC1FE,
        'desc': 'Slot 1 version ($1020 expected)',
        'expected': bytes([0x20, 0x10]),  # Little-endian: $1020
    },
    'c2xx_version': {
        'offset': 0xC2FE,
        'desc': 'Slot 2 version ($1020 expected)',
        'expected': bytes([0x20, 0x10]),  # Little-endian: $1020
    },
    'c5xx_sig': {
        'offset': 0xC5FB,
        'desc': 'Slot 5 SmartPort signature ($C0)',
        'expected': bytes([0xC0]),
    },
    'c7xx_version': {
        'offset': 0xC7FE,
        'desc': 'Slot 7 AppleTalk version ($1020)',
        'expected': bytes([0x20, 0x10]),  # Little-endian: $1020
    },
    'applesoft_entry': {
        'offset': 0xD000,
        'desc': 'Applesoft BASIC entry',
        'check': lambda d: True,
    },
    'reset_vector': {
        'offset': 0xFFFC,
        'desc': 'Reset vector (emulation mode)',
        'check': lambda d: True,
    },
    'irq_vector': {
        'offset': 0xFFFE,
        'desc': 'IRQ/BRK vector (emulation mode)',
        'check': lambda d: True,
    },
}


def check_signature(data, name, sig_info):
    """Check a single signature and return result."""
    offset = sig_info['offset']
    desc = sig_info['desc']

    # Get bytes at offset
    if 'expected' in sig_info:
        expected = sig_info['expected']
        actual = data[offset:offset + len(expected)]
        match = actual == expected
        hex_actual = ' '.join(f'{b:02X}' for b in actual)
        hex_expected = ' '.join(f'{b:02X}' for b in expected)
        return {
            'name': name,
            'offset': offset,
            'desc': desc,
            'match': match,
            'expected': hex_expected,
            'actual': hex_actual,
        }
    else:
        # Just show bytes
        actual = data[offset:offset + 8]
        hex_actual = ' '.join(f'{b:02X}' for b in actual)
        return {
            'name': name,
            'offset': offset,
            'desc': desc,
            'match': None,  # No expected value
            'actual': hex_actual,
        }


def main(argv=None):
    parser = argparse.ArgumentParser(
        prog='romiigs-signatures',
        description='Check ROM Bank $FF signatures'
    )
    parser.add_argument('bank_file', help='Bank $FF binary file (64KB)')

    args = parser.parse_args(argv)

    file_path = Path(args.bank_file)
    if not file_path.exists():
        print(f"Error: File not found: {file_path}", file=sys.stderr)
        return 1

    data = file_path.read_bytes()

    if len(data) != 64 * 1024:
        print(f"Warning: Expected 64KB, got {len(data)} bytes")

    print(f"Checking signatures in: {file_path.name}")
    print(f"File size: {len(data)} bytes")
    print()
    print(f"{'Offset':<8} {'Status':<8} {'Description':<35} {'Bytes'}")
    print("-" * 80)

    all_ok = True
    for name, sig_info in SIGNATURES.items():
        result = check_signature(data, name, sig_info)

        if result['match'] is None:
            status = "INFO"
        elif result['match']:
            status = "OK"
        else:
            status = "FAIL"
            all_ok = False

        print(f"${result['offset']:04X}    {status:<8} {result['desc']:<35} {result['actual']}")

        if result['match'] is False:
            print(f"         Expected: {result['expected']}")

    print()
    if all_ok:
        print("All checked signatures match expected values.")
    else:
        print("WARNING: Some signatures do not match!")

    return 0 if all_ok else 1


if __name__ == '__main__':
    sys.exit(main())
