#!/usr/bin/env python3
"""
compare_bin.py - Compare binary files and show differences

Usage:
    romiigs-compare <file1> <file2>
    romiigs-compare <file1> <file2> --context 3
    romiigs-compare <file1> <file2> --base-addr 0xFF5600
"""

import argparse
import sys
from pathlib import Path


def compare_files(data1, data2, base_addr=0, context=1, max_diffs=50):
    """Compare two binary files and yield differences."""
    len1, len2 = len(data1), len(data2)
    max_len = max(len1, len2)

    diff_count = 0
    diff_regions = []
    in_diff = False
    diff_start = 0

    for i in range(max_len):
        b1 = data1[i] if i < len1 else None
        b2 = data2[i] if i < len2 else None

        if b1 != b2:
            if not in_diff:
                in_diff = True
                diff_start = i
            diff_count += 1
        else:
            if in_diff:
                diff_regions.append((diff_start, i))
                in_diff = False

    if in_diff:
        diff_regions.append((diff_start, max_len))

    return diff_count, diff_regions, len1, len2


def hexdump_diff(data1, data2, start, end, base_addr, context):
    """Show hexdump of differing region with context."""
    ctx_start = max(0, start - context * 16)
    ctx_end = min(max(len(data1), len(data2)), end + context * 16)

    # Align to 16-byte boundary
    ctx_start = (ctx_start // 16) * 16

    lines = []
    for i in range(ctx_start, ctx_end, 16):
        addr = base_addr + i

        # Build hex strings for both files
        hex1 = []
        hex2 = []
        diff_markers = []

        for j in range(16):
            idx = i + j
            b1 = data1[idx] if idx < len(data1) else None
            b2 = data2[idx] if idx < len(data2) else None

            if b1 is None:
                hex1.append('--')
            else:
                hex1.append(f'{b1:02X}')

            if b2 is None:
                hex2.append('--')
            else:
                hex2.append(f'{b2:02X}')

            if b1 != b2 and start <= idx < end:
                diff_markers.append('^^')
            else:
                diff_markers.append('  ')

        # Only show lines that contain differences or are context
        has_diff = any(m == '^^' for m in diff_markers)
        is_context = ctx_start <= i < start or end <= i < ctx_end

        if has_diff or (context > 0 and is_context):
            prefix = '>>>' if has_diff else '   '
            lines.append(f"{prefix} {addr:06X}: {' '.join(hex1)}")
            lines.append(f"    {addr:06X}: {' '.join(hex2)}")
            if has_diff:
                lines.append(f"           {' '.join(diff_markers)}")
            lines.append('')

    return '\n'.join(lines)


def main(argv=None):
    parser = argparse.ArgumentParser(
        prog='romiigs-compare',
        description=(
            'Compare binary files.  Exit codes follow GNU diff convention: '
            '0 = identical, 1 = differ, 2 = error (missing file, bad args).'
        ),
    )
    parser.add_argument('file1', help='First binary file (reference)')
    parser.add_argument('file2', help='Second binary file (test)')
    parser.add_argument('--base-addr', '-b', default='0', help='Base address for display (hex)')
    parser.add_argument('--context', '-c', type=int, default=1, help='Context lines around diffs')
    parser.add_argument('--summary', '-s', action='store_true', help='Summary only, no hexdump')
    parser.add_argument('--max-diffs', '-m', type=int, default=10, help='Max diff regions to show')

    args = parser.parse_args(argv)

    file1 = Path(args.file1)
    file2 = Path(args.file2)

    if not file1.exists():
        print(f"Error: File not found: {file1}", file=sys.stderr)
        return 2  # Error — distinct from "files differ" (exit 1)
    if not file2.exists():
        print(f"Error: File not found: {file2}", file=sys.stderr)
        return 2

    data1 = file1.read_bytes()
    data2 = file2.read_bytes()

    # Parse base address (handles 0x, $ prefix, or plain decimal)
    base_str = args.base_addr
    if base_str.startswith('0x') or base_str.startswith('0X'):
        base_addr = int(base_str, 16)
    elif base_str.startswith('$'):
        base_addr = int(base_str[1:], 16)
    else:
        base_addr = int(base_str, 0)

    diff_count, diff_regions, len1, len2 = compare_files(data1, data2)

    print(f"Comparing:")
    print(f"  Reference: {file1.name} ({len1} bytes)")
    print(f"  Test:      {file2.name} ({len2} bytes)")
    print()

    if len1 != len2:
        print(f"WARNING: Size mismatch! Reference={len1}, Test={len2}")
        print()

    if diff_count == 0:
        print("MATCH: Files are identical")
        return 0

    print(f"DIFFER: {diff_count} bytes differ in {len(diff_regions)} region(s)")
    print()

    if args.summary:
        for i, (start, end) in enumerate(diff_regions):
            size = end - start
            print(f"  Region {i+1}: ${base_addr + start:06X}-${base_addr + end - 1:06X} ({size} bytes)")
        return 1

    # Show detailed diffs
    for i, (start, end) in enumerate(diff_regions[:args.max_diffs]):
        size = end - start
        print(f"=== Diff Region {i+1}: ${base_addr + start:06X}-${base_addr + end - 1:06X} ({size} bytes) ===")
        print(hexdump_diff(data1, data2, start, end, base_addr, args.context))

    if len(diff_regions) > args.max_diffs:
        print(f"... and {len(diff_regions) - args.max_diffs} more regions (use --max-diffs to show more)")

    return 1


if __name__ == '__main__':
    sys.exit(main())
