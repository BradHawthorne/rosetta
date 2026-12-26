#!/usr/bin/env python3
"""Ultima III: Exodus - Monster Bestiary Viewer/Editor

Reads MON* files (256 bytes each, columnar format: 16 monsters x 16 attributes).
Each MON file represents monsters for a terrain/encounter type (A-L, Z).

Usage:
    python u3_bestiary.py view <GAME_DIR>
    python u3_bestiary.py view <GAME_DIR> --file MONA
    python u3_bestiary.py dump <MON_file>
    python u3_bestiary.py edit <MON_file> --monster 0 --hp 50 --attack 30

Part of the Rosetta archaeology toolkit.
"""

import argparse
import glob
import os
import sys

# Columnar layout: each row is one attribute for all 16 monsters
# Row indices (offset = row * 16 + monster_index)
ATTR_TILE1    = 0   # $00-$0F: Tile/sprite byte 1
ATTR_TILE2    = 1   # $10-$1F: Tile/sprite byte 2
ATTR_FLAGS1   = 2   # $20-$2F: Ability/type flags byte 1
ATTR_FLAGS2   = 3   # $30-$3F: Ability/type flags byte 2
ATTR_HP       = 4   # $40-$4F: Hit points
ATTR_ATTACK   = 5   # $50-$5F: Attack/damage value
ATTR_DEFENSE  = 6   # $60-$6F: Defense/armor class
ATTR_SPEED    = 7   # $70-$7F: Speed/initiative
ATTR_ABILITY1 = 8   # $80-$8F: Special ability flags 1
ATTR_ABILITY2 = 9   # $90-$9F: Special ability flags 2
# $A0-$FF: Reserved/unused (always zero)

ATTR_NAMES = [
    'Tile 1', 'Tile 2', 'Flags 1', 'Flags 2',
    'HP', 'Attack', 'Defense', 'Speed',
    'Ability 1', 'Ability 2',
]

# Tile character mapping (approximate - these are Apple II character codes)
TILE_NAMES = {
    0x20: '(empty)',
    0x24: 'Skeleton',
    0x28: 'Demon',
    0x2C: 'Balron',
    0x34: 'Pirate Ship',
    0x38: 'Frigate',
    0x3C: 'Dragon',
    0x40: 'Guard',
    0x44: 'Fighter',
    0x48: 'Orc',
    0x4C: 'Goblin',
    0x50: 'Phantom',
    0x54: 'Thief',
    0x58: 'Troll',
    0x5C: 'Ghoul',
    0x60: 'Wizard',
    0x64: 'Lich',
    0x68: 'Giant',
    0x6C: 'Devil',
    0x70: 'Gargoyle',
    0x74: 'Wraith',
    0x78: 'Daemon',
    0x7C: 'Spider',
    0xFC: 'Floor Trigger',
}

# Flag bit meanings (approximate, from code analysis)
FLAG1_BITS = {
    0x04: 'Undead',
    0x08: 'Ranged',
    0x0C: 'Magic',
    0x80: 'Boss',
    0x84: 'Undead+Boss',
}

MON_FILE_NAMES = {
    'A': 'Grassland/Plains',
    'B': 'Forest/Woods',
    'C': 'Mountains',
    'D': 'Water/Ocean',
    'E': 'Town Guards',
    'F': 'Dungeon Level 1-2',
    'G': 'Dungeon Level 3-4',
    'H': 'Dungeon Level 5-6',
    'I': 'Dungeon Level 7-8',
    'J': 'Castle/Fortress',
    'K': 'Ambrosia',
    'L': 'Special Encounters',
    'Z': 'Bosses/Unique',
}


class Monster:
    """Represents a single monster extracted from columnar MON data."""

    def __init__(self, data, index, mon_data):
        self.index = index
        self.mon_data = mon_data  # Reference to full 256-byte file
        self.tile1 = data[0]
        self.tile2 = data[1]
        self.flags1 = data[2]
        self.flags2 = data[3]
        self.hp = data[4]
        self.attack = data[5]
        self.defense = data[6]
        self.speed = data[7]
        self.ability1 = data[8]
        self.ability2 = data[9]

    @property
    def is_empty(self):
        return self.tile1 == 0 and self.hp == 0

    @property
    def tile_name(self):
        # First check tile1, then try tile1*4 as some formats use /4
        name = TILE_NAMES.get(self.tile1)
        if not name:
            name = TILE_NAMES.get(self.tile1 & 0xFC)
        return name or f'Creature ${self.tile1:02X}'

    @property
    def flag_desc(self):
        desc = []
        f1 = self.flags1
        if f1 & 0x04:
            desc.append('Undead')
        if f1 & 0x08:
            desc.append('Ranged')
        if f1 & 0x0C == 0x0C:
            desc = [d for d in desc if d not in ('Undead', 'Ranged')]
            desc.append('Magic User')
        if f1 & 0x80:
            desc.append('Boss')
        return ', '.join(desc) if desc else '-'

    @property
    def ability_desc(self):
        desc = []
        a1 = self.ability1
        if a1 & 0x01:
            desc.append('Poison')
        if a1 & 0x02:
            desc.append('Sleep')
        if a1 & 0x04:
            desc.append('Negate')
        if a1 & 0x40:
            desc.append('Teleport')
        if a1 & 0x80:
            desc.append('Divide')
        a2 = self.ability2
        if a2 & 0xC0:
            desc.append('Resistant')
        return ', '.join(desc) if desc else '-'

    def display(self, compact=False):
        if self.is_empty:
            return
        if compact:
            print(f"    [{self.index:2d}] {self.tile_name:<20s}  HP:{self.hp:3d}  ATK:{self.attack:3d}  DEF:{self.defense:3d}  SPD:{self.speed:3d}  {self.flag_desc}")
        else:
            print(f"    Monster #{self.index}")
            print(f"      Type:     {self.tile_name} (tile ${self.tile1:02X}/${self.tile2:02X})")
            print(f"      HP:       {self.hp}")
            print(f"      Attack:   {self.attack}")
            print(f"      Defense:  {self.defense}")
            print(f"      Speed:    {self.speed}")
            print(f"      Flags:    {self.flag_desc} (${self.flags1:02X}/${self.flags2:02X})")
            print(f"      Ability:  {self.ability_desc} (${self.ability1:02X}/${self.ability2:02X})")
            print()


def load_mon_file(path):
    """Load a MON file and extract 16 monsters from columnar format."""
    with open(path, 'rb') as f:
        data = f.read()

    if len(data) < 160:  # Need at least 10 rows of 16
        print(f"Warning: MON file too small ({len(data)} bytes)")
        return []

    monsters = []
    for i in range(16):
        attrs = []
        for row in range(10):
            offset = row * 16 + i
            attrs.append(data[offset] if offset < len(data) else 0)
        monsters.append(Monster(attrs, i, data))
    return monsters


def cmd_view(args):
    game_dir = args.game_dir

    # Find MON files
    mon_files = []
    for letter in 'ABCDEFGHIJKLZ':
        pattern = os.path.join(game_dir, f'MON{letter}#*')
        matches = glob.glob(pattern)
        if not matches:
            # Try without hash suffix
            pattern = os.path.join(game_dir, f'MON{letter}')
            matches = glob.glob(pattern)
        if matches:
            mon_files.append((letter, matches[0]))

    if not mon_files:
        print(f"Error: No MON files found in {game_dir}")
        sys.exit(1)

    print(f"\n=== Ultima III Bestiary ({len(mon_files)} encounter files) ===\n")

    total_monsters = 0
    for letter, path in mon_files:
        terrain = MON_FILE_NAMES.get(letter, 'Unknown')
        if args.file and args.file.upper() != f'MON{letter}':
            continue

        monsters = load_mon_file(path)
        active = [m for m in monsters if not m.is_empty]
        total_monsters += len(active)

        print(f"  MON{letter} - {terrain} ({len(active)} monsters)")
        print(f"  {'':4s}{'#':>4s} {'Type':<20s}  {'HP':>3s}  {'ATK':>3s}  {'DEF':>3s}  {'SPD':>3s}  Flags")
        print(f"  {'':4s}{'---':>4s} {'----':<20s}  {'---':>3s}  {'---':>3s}  {'---':>3s}  {'---':>3s}  -----")

        for m in monsters:
            if not m.is_empty:
                m.display(compact=True)
        print()

    if not args.file:
        print(f"  Total: {total_monsters} monsters across {len(mon_files)} encounter types\n")


def cmd_dump(args):
    """Raw hex dump of a MON file in both columnar and per-monster views."""
    monsters = load_mon_file(args.file)
    filename = os.path.basename(args.file)

    print(f"\n=== MON File Dump: {filename} ===\n")
    print("  Columnar view (rows = attributes, columns = monsters):\n")

    with open(args.file, 'rb') as f:
        data = f.read()

    for row in range(min(10, len(data) // 16)):
        offset = row * 16
        hex_str = ' '.join(f'{data[offset+i]:02X}' for i in range(16))
        print(f"    {ATTR_NAMES[row]:>10s}: {hex_str}")

    print(f"\n  Per-monster view:\n")
    for m in monsters:
        m.display(compact=False)


def cmd_edit(args):
    """Edit a monster's attributes in a MON file."""
    with open(args.file, 'rb') as f:
        data = bytearray(f.read())

    if args.monster < 0 or args.monster >= 16:
        print(f"Error: Monster index must be 0-15")
        sys.exit(1)

    idx = args.monster
    modified = False

    if args.hp is not None:
        data[ATTR_HP * 16 + idx] = max(0, min(255, args.hp))
        modified = True
    if args.attack is not None:
        data[ATTR_ATTACK * 16 + idx] = max(0, min(255, args.attack))
        modified = True
    if args.defense is not None:
        data[ATTR_DEFENSE * 16 + idx] = max(0, min(255, args.defense))
        modified = True
    if args.speed is not None:
        data[ATTR_SPEED * 16 + idx] = max(0, min(255, args.speed))
        modified = True

    if modified:
        output = args.output if args.output else args.file
        with open(output, 'wb') as f:
            f.write(data)
        print(f"Modified monster #{idx} in {os.path.basename(output)}")

        # Show the modified monster
        monsters = load_mon_file(output)
        monsters[idx].display(compact=False)
    else:
        print("No modifications specified.")


def main():
    parser = argparse.ArgumentParser(
        description='Ultima III: Exodus - Monster Bestiary Viewer/Editor',
        epilog='Part of the Rosetta archaeology toolkit.')
    sub = parser.add_subparsers(dest='command')

    p_view = sub.add_parser('view', help='View all monsters')
    p_view.add_argument('game_dir', help='GAME directory containing MON* files')
    p_view.add_argument('--file', help='Show only specific MON file (e.g., MONA)')

    p_dump = sub.add_parser('dump', help='Raw dump of a MON file')
    p_dump.add_argument('file', help='MON file path')

    p_edit = sub.add_parser('edit', help='Edit a monster')
    p_edit.add_argument('file', help='MON file path')
    p_edit.add_argument('--monster', type=int, required=True, help='Monster index (0-15)')
    p_edit.add_argument('--output', '-o', help='Output file (default: overwrite)')
    p_edit.add_argument('--hp', type=int, help='Hit points (0-255)')
    p_edit.add_argument('--attack', type=int, help='Attack value (0-255)')
    p_edit.add_argument('--defense', type=int, help='Defense value (0-255)')
    p_edit.add_argument('--speed', type=int, help='Speed value (0-255)')

    args = parser.parse_args()
    if args.command == 'view':
        cmd_view(args)
    elif args.command == 'dump':
        cmd_dump(args)
    elif args.command == 'edit':
        cmd_edit(args)
    else:
        parser.print_help()


if __name__ == '__main__':
    main()
