#!/usr/bin/env python3
"""Ultima III: Exodus - Character Roster Viewer/Editor

Reads and edits ROST (roster) and party save files from Ultima III Apple II disks.
Supports the standard 64-byte character record format with BCD-encoded fields.

Usage:
    python u3_roster.py view <ROST_file>
    python u3_roster.py view <ROST_file> --slot 0
    python u3_roster.py edit <ROST_file> --slot 0 --str 99 --gold 9999
    python u3_roster.py create <ROST_file> --slot 0 --name "HERO" --race H --class F
    python u3_roster.py party <SOSA_file> <PRTY_file>

Part of the Rosetta archaeology toolkit.
"""

import argparse
import os
import sys
import struct

# --- Constants ---

RECORD_SIZE = 64
MAX_SLOTS = 20

RACES = {
    ord('H'): 'Human',  ord('E'): 'Elf',    ord('D'): 'Dwarf',
    ord('B'): 'Bobbit', ord('F'): 'Fuzzy',
    0: '(none)',
}
RACE_CODES = {v[0].upper(): k for k, v in RACES.items() if k != 0}

CLASSES = {
    ord('F'): 'Fighter',  ord('C'): 'Cleric',   ord('W'): 'Wizard',
    ord('T'): 'Thief',    ord('P'): 'Paladin',  ord('L'): 'Lark',
    ord('I'): 'Illusionist', ord('D'): 'Druid',  ord('A'): 'Alchemist',
    ord('R'): 'Ranger',   ord('B'): 'Barbarian',
    0: '(none)',
}
CLASS_CODES = {v[0].upper(): k for k, v in CLASSES.items() if k != 0}

GENDERS = {ord('M'): 'Male', ord('F'): 'Female', ord('O'): 'Other', 0: '(none)'}

STATUS = {
    ord('G'): 'Good', ord('P'): 'Poisoned', ord('D'): 'Dead',
    ord('A'): 'Ashes', 0: '(none)',
}

WEAPONS = [
    'Hands', 'Dagger', 'Mace', 'Sling', 'Axe', 'Bow', 'Sword',
    '2H Sword', '+2 Axe', '+2 Bow', '+2 Sword', 'Gloves',
    '+4 Axe', '+4 Bow', '+4 Sword', 'Exotic',
]

ARMORS = [
    'Skin', 'Cloth', 'Leather', 'Chain', 'Plate',
    '+2 Chain', '+2 Plate', 'Exotic',
]

MARKS = ['Force', 'Fire', 'Snake', 'Kings']
CARDS = ['Love', 'Sol', 'Moon', 'Death']


def bcd_to_int(b):
    """Convert a BCD byte to integer."""
    return ((b >> 4) & 0x0F) * 10 + (b & 0x0F)

def bcd16_to_int(lo, hi):
    """Convert two BCD bytes (lo, hi) to integer."""
    return bcd_to_int(lo) + bcd_to_int(hi) * 100

def int_to_bcd(val):
    """Convert integer 0-99 to BCD byte."""
    val = max(0, min(99, val))
    return ((val // 10) << 4) | (val % 10)

def int_to_bcd16(val):
    """Convert integer 0-9999 to two BCD bytes (lo, hi)."""
    val = max(0, min(9999, val))
    lo = int_to_bcd(val % 100)
    hi = int_to_bcd(val // 100)
    return lo, hi


class Character:
    """Represents a single Ultima III character record (64 bytes)."""

    def __init__(self, data):
        assert len(data) == RECORD_SIZE
        self.raw = bytearray(data)

    @property
    def is_empty(self):
        return all(b == 0 for b in self.raw)

    @property
    def name(self):
        raw = self.raw[0:10]
        # Strip high bit, null terminator, trailing spaces
        chars = []
        for b in raw:
            if b == 0:
                break
            chars.append(chr(b & 0x7F))
        return ''.join(chars).rstrip()

    @name.setter
    def name(self, val):
        encoded = bytearray(10)
        for i, ch in enumerate(val[:9]):
            encoded[i] = ord(ch.upper()) | 0x80  # High-bit ASCII
        self.raw[0:10] = encoded

    @property
    def marks_cards(self):
        b = self.raw[0x0E]
        result = []
        for i, name in enumerate(MARKS):
            if b & (1 << i):
                result.append(name)
        for i, name in enumerate(CARDS):
            if b & (1 << (4 + i)):
                result.append(name)
        return result

    @property
    def torches(self):
        return bcd_to_int(self.raw[0x0F])

    @property
    def in_party(self):
        return self.raw[0x10] == 0xFF

    @property
    def status(self):
        return STATUS.get(self.raw[0x11], '?')

    @property
    def strength(self):
        return bcd_to_int(self.raw[0x12])

    @strength.setter
    def strength(self, val):
        self.raw[0x12] = int_to_bcd(val)

    @property
    def dexterity(self):
        return bcd_to_int(self.raw[0x13])

    @dexterity.setter
    def dexterity(self, val):
        self.raw[0x13] = int_to_bcd(val)

    @property
    def intelligence(self):
        return bcd_to_int(self.raw[0x14])

    @intelligence.setter
    def intelligence(self, val):
        self.raw[0x14] = int_to_bcd(val)

    @property
    def wisdom(self):
        return bcd_to_int(self.raw[0x15])

    @wisdom.setter
    def wisdom(self, val):
        self.raw[0x15] = int_to_bcd(val)

    @property
    def race(self):
        return RACES.get(self.raw[0x16], '?')

    @race.setter
    def race(self, code):
        if code in RACE_CODES:
            self.raw[0x16] = RACE_CODES[code]

    @property
    def char_class(self):
        return CLASSES.get(self.raw[0x17], '?')

    @char_class.setter
    def char_class(self, code):
        if code in CLASS_CODES:
            self.raw[0x17] = CLASS_CODES[code]

    @property
    def gender(self):
        return GENDERS.get(self.raw[0x18], '?')

    @property
    def mp(self):
        return bcd_to_int(self.raw[0x19])

    @mp.setter
    def mp(self, val):
        self.raw[0x19] = int_to_bcd(val)

    @property
    def hp(self):
        return bcd16_to_int(self.raw[0x1A], self.raw[0x1B])

    @hp.setter
    def hp(self, val):
        lo, hi = int_to_bcd16(val)
        self.raw[0x1A] = lo
        self.raw[0x1B] = hi

    @property
    def max_hp(self):
        return bcd16_to_int(self.raw[0x1C], self.raw[0x1D])

    @max_hp.setter
    def max_hp(self, val):
        lo, hi = int_to_bcd16(val)
        self.raw[0x1C] = lo
        self.raw[0x1D] = hi

    @property
    def exp(self):
        return bcd16_to_int(self.raw[0x1E], self.raw[0x1F])

    @exp.setter
    def exp(self, val):
        lo, hi = int_to_bcd16(val)
        self.raw[0x1E] = lo
        self.raw[0x1F] = hi

    @property
    def food(self):
        return bcd16_to_int(self.raw[0x21], self.raw[0x22])

    @food.setter
    def food(self, val):
        lo, hi = int_to_bcd16(val)
        self.raw[0x21] = lo
        self.raw[0x22] = hi

    @property
    def gold(self):
        return bcd16_to_int(self.raw[0x23], self.raw[0x24])

    @gold.setter
    def gold(self, val):
        lo, hi = int_to_bcd16(val)
        self.raw[0x23] = lo
        self.raw[0x24] = hi

    @property
    def gems(self):
        return bcd_to_int(self.raw[0x25])

    @property
    def keys(self):
        return bcd_to_int(self.raw[0x26])

    @property
    def powders(self):
        return bcd_to_int(self.raw[0x27])

    @property
    def equipped_armor(self):
        idx = self.raw[0x28]
        return ARMORS[idx] if idx < len(ARMORS) else '?'

    @property
    def equipped_weapon(self):
        idx = self.raw[0x30]
        return WEAPONS[idx] if idx < len(WEAPONS) else '?'

    @property
    def armor_inventory(self):
        inv = {}
        for i, name in enumerate(ARMORS[1:], start=1):  # Skip Skin
            count = bcd_to_int(self.raw[0x29 + i - 1])
            if count > 0:
                inv[name] = count
        return inv

    @property
    def weapon_inventory(self):
        inv = {}
        for i, name in enumerate(WEAPONS[1:], start=1):  # Skip Hands
            count = bcd_to_int(self.raw[0x31 + i - 1])
            if count > 0:
                inv[name] = count
        return inv

    def display(self, slot=-1):
        if self.is_empty:
            if slot >= 0:
                print(f"  Slot {slot:2d}: (empty)")
            return

        header = f"  Slot {slot:2d}: " if slot >= 0 else "  "
        party_mark = " [IN PARTY]" if self.in_party else ""
        print(f"{header}{self.name:<12s}  Lv {bcd_to_int(self.raw[0x21]):2d} {self.race} {self.char_class} ({self.gender}){party_mark}")
        print(f"           Status: {self.status}   Marks/Cards: {', '.join(self.marks_cards) if self.marks_cards else 'None'}")
        print(f"           STR {self.strength:2d}  DEX {self.dexterity:2d}  INT {self.intelligence:2d}  WIS {self.wisdom:2d}")
        print(f"           HP {self.hp:4d}/{self.max_hp:4d}  MP {self.mp:2d}  EXP {self.exp:5d}")
        print(f"           Gold {self.gold:5d}  Food {self.food:5d}  Gems {self.gems:2d}  Keys {self.keys:2d}  Powders {self.powders:2d}  Torches {self.torches:2d}")
        print(f"           Weapon: {self.equipped_weapon}  Armor: {self.equipped_armor}")

        weapons = self.weapon_inventory
        if weapons:
            items = ', '.join(f"{name} x{count}" for name, count in weapons.items())
            print(f"           Weapons: {items}")

        armors = self.armor_inventory
        if armors:
            items = ', '.join(f"{name} x{count}" for name, count in armors.items())
            print(f"           Armors:  {items}")
        print()


def load_roster(path):
    """Load a roster file and return list of Character objects."""
    with open(path, 'rb') as f:
        data = f.read()

    if len(data) < RECORD_SIZE:
        print(f"Error: File too small ({len(data)} bytes, need at least {RECORD_SIZE})")
        sys.exit(1)

    num_slots = len(data) // RECORD_SIZE
    chars = []
    for i in range(num_slots):
        offset = i * RECORD_SIZE
        chars.append(Character(data[offset:offset + RECORD_SIZE]))
    return chars, data


def save_roster(path, chars, original_data):
    """Save modified characters back to roster file."""
    data = bytearray(original_data)
    for i, char in enumerate(chars):
        offset = i * RECORD_SIZE
        data[offset:offset + RECORD_SIZE] = char.raw
    with open(path, 'wb') as f:
        f.write(data)
    print(f"Saved to {path}")


def cmd_view(args):
    chars, _ = load_roster(args.file)
    filename = os.path.basename(args.file)
    print(f"\n=== Ultima III Roster: {filename} ({len(chars)} slots) ===\n")

    if args.slot is not None:
        if args.slot < 0 or args.slot >= len(chars):
            print(f"Error: Slot {args.slot} out of range (0-{len(chars)-1})")
            sys.exit(1)
        chars[args.slot].display(args.slot)
    else:
        found = False
        for i, char in enumerate(chars):
            if not char.is_empty:
                char.display(i)
                found = True
        if not found:
            print("  (All slots empty - no characters created yet)")
    print()


def cmd_edit(args):
    chars, original = load_roster(args.file)
    if args.slot < 0 or args.slot >= len(chars):
        print(f"Error: Slot {args.slot} out of range")
        sys.exit(1)

    char = chars[args.slot]
    if char.is_empty:
        print(f"Error: Slot {args.slot} is empty. Use 'create' to make a new character.")
        sys.exit(1)

    modified = False
    if args.name is not None:
        char.name = args.name
        modified = True
    if args.str is not None:
        char.strength = args.str
        modified = True
    if args.dex is not None:
        char.dexterity = args.dex
        modified = True
    if args.int_ is not None:
        char.intelligence = args.int_
        modified = True
    if args.wis is not None:
        char.wisdom = args.wis
        modified = True
    if args.hp is not None:
        char.hp = args.hp
        char.max_hp = max(char.max_hp, args.hp)
        modified = True
    if args.mp is not None:
        char.mp = args.mp
        modified = True
    if args.gold is not None:
        char.gold = args.gold
        modified = True
    if args.exp is not None:
        char.exp = args.exp
        modified = True
    if args.food is not None:
        char.food = args.food
        modified = True

    if modified:
        print(f"Modified slot {args.slot}:")
        char.display(args.slot)
        output = args.output if args.output else args.file
        save_roster(output, chars, original)
    else:
        print("No modifications specified.")


def cmd_create(args):
    chars, original = load_roster(args.file)
    if args.slot < 0 or args.slot >= len(chars):
        print(f"Error: Slot {args.slot} out of range")
        sys.exit(1)

    if not chars[args.slot].is_empty and not args.force:
        print(f"Error: Slot {args.slot} is occupied by {chars[args.slot].name}. Use --force to overwrite.")
        sys.exit(1)

    char = Character(bytearray(RECORD_SIZE))
    char.name = args.name or "HERO"
    char.race = (args.race or 'H').upper()
    char.char_class = (args.class_ or 'F').upper()
    char.raw[0x18] = ord((args.gender or 'M').upper())
    char.raw[0x11] = ord('G')  # Good status
    char.strength = args.str or 15
    char.dexterity = args.dex or 15
    char.intelligence = args.int_ or 15
    char.wisdom = args.wis or 15
    char.hp = 150
    char.max_hp = 150
    char.food = 200
    char.gold = 100

    chars[args.slot] = char
    print(f"Created character in slot {args.slot}:")
    char.display(args.slot)
    output = args.output if args.output else args.file
    save_roster(output, chars, original)


def cmd_party(args):
    """View party save data from SOSA + PRTY files."""
    with open(args.sosa_file, 'rb') as f:
        sosa = f.read()

    print(f"\n=== Ultima III Save Game ===\n")
    print(f"  SOSA file: {os.path.basename(args.sosa_file)} ({len(sosa)} bytes)")

    # SOSA is the overworld save: 4096 bytes = 64x64 map + monster/state data
    # The map is the first 4096 bytes
    if len(sosa) >= 0x1000:
        # Check for monster data after the map
        print(f"  World map: 64x64 tiles ({0x1000} bytes)")
        if len(sosa) > 0x1180:
            print(f"  Monster data: present (offset $1180+)")
            if len(sosa) > 0x1224:
                left_moon = sosa[0x1224]
                right_moon = sosa[0x1225]
                print(f"  Moon phases: left={left_moon}/7  right={right_moon}/7")

    if args.prty_file:
        with open(args.prty_file, 'rb') as f:
            prty = f.read()
        print(f"  PRTY file: {os.path.basename(args.prty_file)} ({len(prty)} bytes)")
        if len(prty) >= 10:
            transport = prty[0]
            transport_name = {0x0A: 'Horse', 0x0B: 'Ship', 0x3F: 'On Foot'}.get(transport, f'${transport:02X}')
            location = prty[2]
            loc_name = {0: 'Sosaria', 1: 'Dungeon', 2: 'Town', 3: 'Castle',
                       4: 'Shrine', 0x80: 'Combat', 0xFF: 'Ambrosia'}.get(location, f'${location:02X}')
            count = prty[7]
            x, y = prty[8], prty[9]
            print(f"  Transport: {transport_name}")
            print(f"  Location: {loc_name} ({x}, {y})")
            print(f"  Party size: {count}")
    print()


def main():
    parser = argparse.ArgumentParser(
        description='Ultima III: Exodus - Character Roster Viewer/Editor',
        epilog='Part of the Rosetta archaeology toolkit.')
    sub = parser.add_subparsers(dest='command')

    # View
    p_view = sub.add_parser('view', help='View roster contents')
    p_view.add_argument('file', help='ROST file path')
    p_view.add_argument('--slot', type=int, help='View specific slot (0-19)')

    # Edit
    p_edit = sub.add_parser('edit', help='Edit a character in the roster')
    p_edit.add_argument('file', help='ROST file path')
    p_edit.add_argument('--slot', type=int, required=True, help='Slot number (0-19)')
    p_edit.add_argument('--output', '-o', help='Output file (default: overwrite input)')
    p_edit.add_argument('--name', help='Character name (max 9 chars)')
    p_edit.add_argument('--str', type=int, help='Strength (5-99)')
    p_edit.add_argument('--dex', type=int, help='Dexterity (5-99)')
    p_edit.add_argument('--int', type=int, dest='int_', help='Intelligence (5-99)')
    p_edit.add_argument('--wis', type=int, help='Wisdom (5-99)')
    p_edit.add_argument('--hp', type=int, help='Hit points (0-9999)')
    p_edit.add_argument('--mp', type=int, help='Magic points (0-99)')
    p_edit.add_argument('--gold', type=int, help='Gold (0-9999)')
    p_edit.add_argument('--exp', type=int, help='Experience (0-9999)')
    p_edit.add_argument('--food', type=int, help='Food (0-9999)')

    # Create
    p_create = sub.add_parser('create', help='Create a new character')
    p_create.add_argument('file', help='ROST file path')
    p_create.add_argument('--slot', type=int, required=True, help='Slot number (0-19)')
    p_create.add_argument('--output', '-o', help='Output file (default: overwrite input)')
    p_create.add_argument('--name', help='Character name (default: HERO)')
    p_create.add_argument('--race', help='Race: H(uman) E(lf) D(warf) B(obbit) F(uzzy)')
    p_create.add_argument('--class', dest='class_', help='Class: F(ighter) C(leric) W(izard) T(hief) etc.')
    p_create.add_argument('--gender', help='Gender: M(ale) F(emale) O(ther)')
    p_create.add_argument('--str', type=int, help='Strength')
    p_create.add_argument('--dex', type=int, help='Dexterity')
    p_create.add_argument('--int', type=int, dest='int_', help='Intelligence')
    p_create.add_argument('--wis', type=int, help='Wisdom')
    p_create.add_argument('--force', action='store_true', help='Overwrite existing character')

    # Party
    p_party = sub.add_parser('party', help='View party/save game data')
    p_party.add_argument('sosa_file', help='SOSA save file path')
    p_party.add_argument('prty_file', nargs='?', help='PRTY party file path')

    args = parser.parse_args()
    if args.command == 'view':
        cmd_view(args)
    elif args.command == 'edit':
        cmd_edit(args)
    elif args.command == 'create':
        cmd_create(args)
    elif args.command == 'party':
        cmd_party(args)
    else:
        parser.print_help()


if __name__ == '__main__':
    main()
