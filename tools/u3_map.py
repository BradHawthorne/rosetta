#!/usr/bin/env python3
"""Ultima III: Exodus - Map Viewer

Renders MAP* files as text-art maps. Supports overworld (64x64, 4096 bytes)
and dungeon (16x16 per level, 2048 bytes = 8 levels) formats.

Usage:
    python u3_map.py view <MAP_file>
    python u3_map.py view <MAP_file> --crop 10,10,30,30
    python u3_map.py overview <GAME_DIR>
    python u3_map.py legend

Part of the Rosetta archaeology toolkit.
"""

import argparse
import glob
import os
import sys

# Tile type mapping for overworld/town maps
# Based on Ultima III Apple II tile indices
TILES = {
    0x00: (' ', 'Deep Water'),
    0x01: (' ', 'Deep Water'),
    0x02: ('~', 'Shallow Water'),
    0x03: ('~', 'Shallow Water'),
    0x04: ('.', 'Grass'),
    0x05: ('.', 'Grass'),
    0x06: ('"', 'Brush'),
    0x07: ('"', 'Brush'),
    0x08: ('T', 'Forest'),
    0x09: ('T', 'Forest'),
    0x0A: ('t', 'Light Forest'),
    0x0B: ('t', 'Light Forest'),
    0x0C: ('^', 'Mountains'),
    0x0D: ('^', 'Mountains'),
    0x0E: ('A', 'High Mountains'),
    0x0F: ('A', 'High Mountains'),
    0x10: ('#', 'Town/Building'),
    0x11: ('#', 'Town/Building'),
    0x12: ('@', 'Castle'),
    0x13: ('@', 'Castle'),
    0x14: ('D', 'Dungeon'),
    0x15: ('D', 'Dungeon'),
    0x16: ('S', 'Sign/Shrine'),
    0x17: ('S', 'Sign/Shrine'),
    0x18: ('=', 'Bridge'),
    0x19: ('=', 'Bridge'),
    0x1A: ('/', 'Path'),
    0x1B: ('/', 'Path'),
    0x1C: ('*', 'Moongate'),
    0x1D: ('*', 'Moongate'),
    0x1E: ('+', 'Special'),
    0x1F: ('+', 'Special'),
}

# Dungeon tile types
DUNGEON_TILES = {
    0x00: ('.', 'Open'),
    0x01: ('#', 'Wall'),
    0x02: ('D', 'Door'),
    0x03: ('>', 'Secret Door'),
    0x04: ('C', 'Chest'),
    0x05: ('V', 'Ladder Down'),
    0x06: ('^', 'Ladder Up'),
    0x07: ('B', 'Ladder Both'),
    0x08: ('T', 'Trap'),
    0x09: ('F', 'Fountain'),
    0x0A: ('M', 'Mark'),
    0x0B: ('W', 'Wind'),
    0x0C: ('G', 'Gremlins'),
    0x0D: ('O', 'Orb'),
    0x0E: ('P', 'Pit'),
    0x0F: ('?', 'Unknown'),
}

MAP_FILE_NAMES = {
    'A': 'Sosaria (Overworld)',
    'B': 'Lord British Castle',
    'C': 'Castle of Death',
    'D': 'Town of Dawn',
    'E': 'Town of Fawn',
    'F': 'Town of Grey',
    'G': 'Town of Moon',
    'H': 'Town of Yew',
    'I': 'Town of Montor East',
    'J': 'Town of Montor West',
    'K': 'Town of Devil Guard',
    'L': 'Ambrosia',
    'M': 'Dungeon of Fire',
    'N': 'Dungeon of Doom',
    'O': 'Dungeon of Snake',
    'P': 'Dungeon of Perinian',
    'Q': 'Dungeon of Time',
    'R': 'Dungeon of Mine',
    'S': 'Dungeon of Darkling',
    'Z': 'Exodus Castle Interior',
}


def tile_char(byte_val, is_dungeon=False):
    """Get the display character for a tile byte."""
    if is_dungeon:
        entry = DUNGEON_TILES.get(byte_val & 0x0F)
        return entry[0] if entry else '?'
    else:
        entry = TILES.get(byte_val)
        if entry:
            return entry[0]
        # Try masking lower bits
        entry = TILES.get(byte_val & 0xFE)
        if entry:
            return entry[0]
        # Generic fallback
        if byte_val >= 0x40:
            return 'X'  # NPC/monster/object
        return '?'


def render_map(data, width, height, is_dungeon=False, crop=None):
    """Render a tile map as text art."""
    lines = []
    y_start, y_end = 0, height
    x_start, x_end = 0, width

    if crop:
        x_start, y_start, x_end, y_end = crop
        x_start = max(0, min(x_start, width))
        y_start = max(0, min(y_start, height))
        x_end = max(x_start, min(x_end, width))
        y_end = max(y_start, min(y_end, height))

    # Column header
    header = '     '
    for x in range(x_start, x_end, 10):
        header += f'{x:<10d}'
    lines.append(header)

    for y in range(y_start, y_end):
        row_chars = []
        for x in range(x_start, x_end):
            offset = y * width + x
            if offset < len(data):
                row_chars.append(tile_char(data[offset], is_dungeon))
            else:
                row_chars.append(' ')
        lines.append(f'  {y:3d} {"".join(row_chars)}')
    return '\n'.join(lines)


def cmd_view(args):
    with open(args.file, 'rb') as f:
        data = f.read()

    filename = os.path.basename(args.file)
    size = len(data)

    # Determine map type
    is_dungeon = size <= 2048
    crop = None
    if args.crop:
        parts = args.crop.split(',')
        if len(parts) == 4:
            crop = tuple(int(x) for x in parts)

    print(f"\n=== Ultima III Map: {filename} ({size} bytes) ===\n")

    if is_dungeon:
        # Dungeon: 8 levels of 16x16 = 2048 bytes
        num_levels = size // 256
        print(f"  Type: Dungeon ({num_levels} levels, 16x16 each)\n")

        for level in range(num_levels):
            level_data = data[level * 256:(level + 1) * 256]
            print(f"  --- Level {level + 1} ---")
            print(render_map(level_data, 16, 16, is_dungeon=True, crop=crop))
            print()
    else:
        # Overworld/town: 64x64 = 4096 bytes
        width = 64
        height = size // width
        print(f"  Type: {'Overworld' if size == 4096 else 'Town'} ({width}x{height})\n")
        print(render_map(data, width, height, crop=crop))

    print()


def cmd_overview(args):
    """Show summary of all MAP files in a directory."""
    game_dir = args.game_dir

    map_files = []
    for letter in 'ABCDEFGHIJKLMNOPQRSZ':
        pattern = os.path.join(game_dir, f'MAP{letter}#*')
        matches = glob.glob(pattern)
        if matches:
            map_files.append((letter, matches[0]))

    if not map_files:
        print(f"Error: No MAP files found in {game_dir}")
        sys.exit(1)

    print(f"\n=== Ultima III Maps ({len(map_files)} files) ===\n")
    print(f"  {'File':<8s} {'Name':<30s} {'Size':>6s}  {'Type':<20s} {'Dimensions'}")
    print(f"  {'----':<8s} {'----':<30s} {'----':>6s}  {'----':<20s} {'----------'}")

    for letter, path in map_files:
        size = os.path.getsize(path)
        name = MAP_FILE_NAMES.get(letter, 'Unknown')
        if size <= 2048:
            mtype = 'Dungeon'
            dims = f'{size // 256} levels x 16x16'
        else:
            mtype = 'Overworld/Town'
            dims = f'64x{size // 64}'

        print(f"  MAP{letter:<4s} {name:<30s} {size:6d}  {mtype:<20s} {dims}")

    # Show a mini overworld preview if MAPA exists
    mapa = None
    for letter, path in map_files:
        if letter == 'A':
            mapa = path
            break

    if mapa and args.preview:
        with open(mapa, 'rb') as f:
            data = f.read()
        print(f"\n  --- Sosaria Overworld (scaled 4:1) ---\n")
        for y in range(0, 64, 4):
            row = '  '
            for x in range(0, 64, 2):
                offset = y * 64 + x
                row += tile_char(data[offset]) if offset < len(data) else ' '
            print(row)

    print()


def cmd_legend(args):
    """Print tile legend."""
    print("\n=== Tile Legend ===\n")
    print("  Overworld/Town Tiles:")
    seen = set()
    for val, (ch, name) in sorted(TILES.items()):
        if name not in seen:
            print(f"    {ch}  = {name} (${val:02X})")
            seen.add(name)

    print("\n  Dungeon Tiles:")
    for val, (ch, name) in sorted(DUNGEON_TILES.items()):
        print(f"    {ch}  = {name} (${val:02X})")
    print()


def main():
    parser = argparse.ArgumentParser(
        description='Ultima III: Exodus - Map Viewer',
        epilog='Part of the Rosetta archaeology toolkit.')
    sub = parser.add_subparsers(dest='command')

    p_view = sub.add_parser('view', help='View a map file')
    p_view.add_argument('file', help='MAP file path')
    p_view.add_argument('--crop', help='Crop region: x1,y1,x2,y2')

    p_over = sub.add_parser('overview', help='Overview of all maps')
    p_over.add_argument('game_dir', help='GAME directory containing MAP* files')
    p_over.add_argument('--preview', action='store_true', help='Show scaled overworld preview')

    p_legend = sub.add_parser('legend', help='Print tile legend')

    args = parser.parse_args()
    if args.command == 'view':
        cmd_view(args)
    elif args.command == 'overview':
        cmd_overview(args)
    elif args.command == 'legend':
        cmd_legend(args)
    else:
        parser.print_help()


if __name__ == '__main__':
    main()
