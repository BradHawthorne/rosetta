#!/usr/bin/env python3
"""Annotation Batch Editor

Batch operations on deasmiigs .dproj annotation files:
- View annotation coverage and statistics
- Rename functions by pattern (regex find/replace)
- Merge annotations from multiple .dproj files
- Export annotation reports (CSV/text)
- Validate annotation consistency

Usage:
    python cidar_annotate.py stats <dproj_file>
    python cidar_annotate.py stats <directory> --recursive
    python cidar_annotate.py rename <dproj_file> --find "sub_" --replace "fn_"
    python cidar_annotate.py rename <dproj_file> --regex --find "routine_(\\w+)" --replace "proc_\\1"
    python cidar_annotate.py merge <output.dproj> <input1.dproj> <input2.dproj>
    python cidar_annotate.py export <dproj_file> --format csv
    python cidar_annotate.py validate <dproj_file>

Part of the Rosetta archaeology toolkit.
"""

import argparse
import glob
import json
import os
import re
import sys
import csv
import io


def load_dproj(path):
    """Load a .dproj JSON file."""
    try:
        with open(path, 'r', encoding='utf-8') as f:
            return json.load(f)
    except json.JSONDecodeError as e:
        print(f"Error: Invalid JSON in {path}: {e}")
        sys.exit(1)
    except FileNotFoundError:
        print(f"Error: File not found: {path}")
        sys.exit(1)


def save_dproj(path, data):
    """Save a .dproj JSON file with consistent formatting."""
    with open(path, 'w', encoding='utf-8') as f:
        json.dump(data, f, indent=2, ensure_ascii=False)
    print(f"Saved: {path}")


def annotation_stats(dproj):
    """Calculate statistics for a .dproj file."""
    annotations = dproj.get('annotations', [])
    files = dproj.get('files', [])

    stats = {
        'total_annotations': len(annotations),
        'files': len(files),
        'functions': 0,
        'labels': 0,
        'data_labels': 0,
        'auto_names': 0,
        'custom_names': 0,
        'with_type_hint': 0,
        'with_comment': 0,
        'address_range': (None, None),
    }

    auto_prefixes = ('sub_', 'loc_', 'data_', 'irq_', 'func_', 'routine_', 'fn_')
    addresses = []

    for ann in annotations:
        addr_str = ann.get('address', '')
        name = ann.get('original_name', '') or ann.get('name', '')
        type_hint = ann.get('type_hint', '')
        comment = ann.get('comment', '')

        # Parse address
        try:
            addr = int(addr_str, 16) if addr_str.startswith('0x') else int(addr_str, 16)
            addresses.append(addr)
        except (ValueError, TypeError):
            pass

        # Classify
        if type_hint == 'function':
            stats['functions'] += 1
        elif name.startswith('data_') or name.startswith('str_') or name.startswith('tbl_'):
            stats['data_labels'] += 1
        else:
            stats['labels'] += 1

        if any(name.startswith(p) for p in auto_prefixes):
            stats['auto_names'] += 1
        elif name:
            stats['custom_names'] += 1

        if type_hint:
            stats['with_type_hint'] += 1
        if comment:
            stats['with_comment'] += 1

    if addresses:
        stats['address_range'] = (min(addresses), max(addresses))

    return stats


def cmd_stats(args):
    """Display annotation statistics."""
    path = args.file

    if os.path.isdir(path):
        # Scan directory for .dproj files
        pattern = os.path.join(path, '**/*.dproj') if args.recursive else os.path.join(path, '*.dproj')
        dproj_files = glob.glob(pattern, recursive=args.recursive)

        if not dproj_files:
            print(f"No .dproj files found in {path}")
            return

        print(f"\n=== Annotation Coverage Report ===")
        print(f"  Directory: {path}")
        print(f"  Files found: {len(dproj_files)}\n")

        total_ann = 0
        total_funcs = 0
        total_custom = 0

        print(f"  {'File':<45s} {'Ann':>5s} {'Func':>5s} {'Custom':>6s} {'Auto':>5s} {'Range'}")
        print(f"  {'----':<45s} {'---':>5s} {'----':>5s} {'------':>6s} {'----':>5s} {'-----'}")

        for dproj_path in sorted(dproj_files):
            dproj = load_dproj(dproj_path)
            stats = annotation_stats(dproj)
            rel_path = os.path.relpath(dproj_path, path)

            addr_range = ''
            if stats['address_range'][0] is not None:
                addr_range = f"${stats['address_range'][0]:04X}-${stats['address_range'][1]:04X}"

            print(f"  {rel_path:<45s} {stats['total_annotations']:5d} {stats['functions']:5d} "
                  f"{stats['custom_names']:6d} {stats['auto_names']:5d} {addr_range}")

            total_ann += stats['total_annotations']
            total_funcs += stats['functions']
            total_custom += stats['custom_names']

        print(f"\n  Totals: {total_ann} annotations, {total_funcs} functions, {total_custom} custom names\n")

    else:
        # Single file
        dproj = load_dproj(path)
        stats = annotation_stats(dproj)

        print(f"\n=== Annotation Stats: {os.path.basename(path)} ===\n")
        print(f"  Total annotations: {stats['total_annotations']}")
        print(f"  Functions:         {stats['functions']}")
        print(f"  Labels:            {stats['labels']}")
        print(f"  Data labels:       {stats['data_labels']}")
        print(f"  Custom names:      {stats['custom_names']}")
        print(f"  Auto names:        {stats['auto_names']}")
        print(f"  With type hints:   {stats['with_type_hint']}")
        print(f"  With comments:     {stats['with_comment']}")

        if stats['address_range'][0] is not None:
            lo, hi = stats['address_range']
            print(f"  Address range:     ${lo:04X} - ${hi:04X}")

        # Name distribution
        annotations = dproj.get('annotations', [])
        prefix_counts = {}
        for ann in annotations:
            name = ann.get('original_name', '') or ann.get('name', '')
            if '_' in name:
                prefix = name[:name.index('_') + 1]
                prefix_counts[prefix] = prefix_counts.get(prefix, 0) + 1

        if prefix_counts:
            print(f"\n  Name prefix distribution:")
            for prefix, count in sorted(prefix_counts.items(), key=lambda x: -x[1]):
                print(f"    {prefix:<15s} {count:4d}")

        print()


def cmd_rename(args):
    """Rename annotations by pattern."""
    dproj = load_dproj(args.file)
    annotations = dproj.get('annotations', [])

    renamed = 0
    dry_run = args.dry_run

    if args.regex:
        pattern = re.compile(args.find)
        for ann in annotations:
            name = ann.get('original_name', '') or ann.get('name', '')
            new_name = pattern.sub(args.replace, name)
            if new_name != name:
                if dry_run:
                    print(f"  Would rename: {name} -> {new_name}")
                else:
                    ann['original_name'] = new_name
                renamed += 1
    else:
        for ann in annotations:
            name = ann.get('original_name', '') or ann.get('name', '')
            if args.find in name:
                new_name = name.replace(args.find, args.replace)
                if dry_run:
                    print(f"  Would rename: {name} -> {new_name}")
                else:
                    ann['original_name'] = new_name
                renamed += 1

    print(f"\n  {'Would rename' if dry_run else 'Renamed'}: {renamed} annotations")

    if not dry_run and renamed > 0:
        output = args.output if args.output else args.file
        save_dproj(output, dproj)


def cmd_merge(args):
    """Merge multiple .dproj files into one."""
    merged_annotations = {}
    merged_files = {}

    for input_path in args.inputs:
        dproj = load_dproj(input_path)
        source = os.path.basename(input_path)

        for ann in dproj.get('annotations', []):
            addr = ann.get('address', '')
            if addr:
                # Later files override earlier ones
                merged_annotations[addr] = ann

        for file_entry in dproj.get('files', []):
            path = file_entry.get('input_path', '')
            if path:
                merged_files[path] = file_entry

    # Build output
    output = {
        'meta': {
            'name': 'deasmiigs',
            'version': '1.0',
            'created': 0,
            'modified': 0,
        },
        'files': list(merged_files.values()),
        'annotations': sorted(merged_annotations.values(), key=lambda a: a.get('address', '')),
    }

    save_dproj(args.output, output)
    print(f"  Merged {len(args.inputs)} files: {len(output['annotations'])} annotations total\n")


def cmd_export(args):
    """Export annotations to CSV or text format."""
    dproj = load_dproj(args.file)
    annotations = dproj.get('annotations', [])

    if args.format == 'csv':
        output = io.StringIO()
        writer = csv.writer(output)
        writer.writerow(['Address', 'Name', 'Type', 'Comment'])
        for ann in sorted(annotations, key=lambda a: a.get('address', '')):
            writer.writerow([
                ann.get('address', ''),
                ann.get('original_name', '') or ann.get('name', ''),
                ann.get('type_hint', ''),
                ann.get('comment', ''),
            ])
        csv_text = output.getvalue()

        if args.output:
            with open(args.output, 'w', newline='') as f:
                f.write(csv_text)
            print(f"Exported {len(annotations)} annotations to {args.output}")
        else:
            print(csv_text)

    else:
        # Text format - suitable for annotation scripts
        lines = []
        for ann in sorted(annotations, key=lambda a: a.get('address', '')):
            addr = ann.get('address', '')
            name = ann.get('original_name', '') or ann.get('name', '')
            type_hint = ann.get('type_hint', '')
            comment = ann.get('comment', '')
            line = f"{addr}  {name}"
            if type_hint:
                line += f"  [{type_hint}]"
            if comment:
                line += f"  ; {comment}"
            lines.append(line)

        text = '\n'.join(lines)
        if args.output:
            with open(args.output, 'w') as f:
                f.write(text + '\n')
            print(f"Exported {len(annotations)} annotations to {args.output}")
        else:
            print(text)


def cmd_validate(args):
    """Validate annotation consistency."""
    dproj = load_dproj(args.file)
    annotations = dproj.get('annotations', [])

    print(f"\n=== Validating: {os.path.basename(args.file)} ===\n")

    issues = []

    # Check for duplicate addresses
    addr_names = {}
    for ann in annotations:
        addr = ann.get('address', '')
        name = ann.get('original_name', '') or ann.get('name', '')
        if addr in addr_names:
            issues.append(f"  Duplicate address {addr}: '{addr_names[addr]}' and '{name}'")
        addr_names[addr] = name

    # Check for duplicate names
    name_addrs = {}
    for ann in annotations:
        name = ann.get('original_name', '') or ann.get('name', '')
        addr = ann.get('address', '')
        if name in name_addrs and name:
            issues.append(f"  Duplicate name '{name}': at {name_addrs[name]} and {addr}")
        name_addrs[name] = addr

    # Check for invalid addresses
    for ann in annotations:
        addr = ann.get('address', '')
        try:
            val = int(addr, 16)
            if val < 0 or val > 0xFFFFFF:
                issues.append(f"  Invalid address: {addr}")
        except (ValueError, TypeError):
            issues.append(f"  Unparseable address: {addr}")

    # Check for empty names
    for ann in annotations:
        name = ann.get('original_name', '') or ann.get('name', '')
        if not name:
            issues.append(f"  Empty name at {ann.get('address', '?')}")

    if issues:
        print(f"  Found {len(issues)} issues:\n")
        for issue in issues[:50]:
            print(issue)
        if len(issues) > 50:
            print(f"\n  ... and {len(issues) - 50} more")
    else:
        print(f"  No issues found. {len(annotations)} annotations valid.")

    print()


def main():
    parser = argparse.ArgumentParser(
        description='Annotation Batch Editor',
        epilog='Part of the Rosetta archaeology toolkit.')
    sub = parser.add_subparsers(dest='command')

    p_stats = sub.add_parser('stats', help='Show annotation statistics')
    p_stats.add_argument('file', help='.dproj file or directory')
    p_stats.add_argument('--recursive', '-r', action='store_true', help='Scan subdirectories')

    p_rename = sub.add_parser('rename', help='Rename annotations by pattern')
    p_rename.add_argument('file', help='.dproj file')
    p_rename.add_argument('--find', required=True, help='Pattern to find')
    p_rename.add_argument('--replace', required=True, help='Replacement string')
    p_rename.add_argument('--regex', action='store_true', help='Use regex matching')
    p_rename.add_argument('--output', '-o', help='Output file (default: overwrite)')
    p_rename.add_argument('--dry-run', action='store_true', help='Preview changes without saving')

    p_merge = sub.add_parser('merge', help='Merge multiple .dproj files')
    p_merge.add_argument('output', help='Output .dproj file')
    p_merge.add_argument('inputs', nargs='+', help='Input .dproj files')

    p_export = sub.add_parser('export', help='Export annotations')
    p_export.add_argument('file', help='.dproj file')
    p_export.add_argument('--format', choices=['csv', 'text'], default='text', help='Output format')
    p_export.add_argument('--output', '-o', help='Output file (default: stdout)')

    p_validate = sub.add_parser('validate', help='Validate annotation consistency')
    p_validate.add_argument('file', help='.dproj file')

    args = parser.parse_args()
    if args.command == 'stats':
        cmd_stats(args)
    elif args.command == 'rename':
        cmd_rename(args)
    elif args.command == 'merge':
        cmd_merge(args)
    elif args.command == 'export':
        cmd_export(args)
    elif args.command == 'validate':
        cmd_validate(args)
    else:
        parser.print_help()


if __name__ == '__main__':
    main()
