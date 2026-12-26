#!/usr/bin/env python3
"""Mystery House - Game Data Tools

Tools for viewing and editing Mystery House (On-Line Systems 1980) game data:
- Condition/action rule tables (the puzzle engine)
- Message/string database
- Room/object state
- Graphics block directory

Usage:
    python mh_tools.py rules <ADVENTURE_file>
    python mh_tools.py messages <MESSAGES_file>
    python mh_tools.py messages <MESSAGES_file> --edit 5 --text "NEW TEXT"
    python mh_tools.py rooms <ADVENTURE_file>
    python mh_tools.py graphics <BLOCK_DIR_file>

Part of the Rosetta archaeology toolkit.
"""

import argparse
import os
import sys

# --- Constants ---

LOAD_ADDR = 0x0800  # ADVENTURE binary load address

# Condition/action table locations within the binary
TABLE_GLOBAL_OFFSET = 0x4400 - LOAD_ADDR   # Global wildcard rules
TABLE_ROOM_OFFSET   = 0x4500 - LOAD_ADDR   # Room-specific rules

# Action opcode names (from reverse engineering)
ACTION_OPCODES = {
    0x00: 'NOP',
    0x01: 'GET_OBJECT',
    0x02: 'DROP_OBJECT',
    0x03: 'MOVE_TO_ROOM',
    0x04: 'REMOVE_OBJECT',       # Object disappears
    0x05: 'SET_DARK',
    0x06: 'SET_LIGHT',
    0x07: 'SET_FLAG',
    0x08: 'CLEAR_FLAG',
    0x09: 'DIE',                 # Player death
    0x0A: 'MOVE_OBJECT_TO_ROOM',
    0x0B: 'GAME_OVER',
    0x0C: 'DESCRIBE_ROOM',
    0x0D: 'SCORE',
    0x0E: 'INVENTORY',
    0x0F: 'SET_FLAG_0',
    0x10: 'CLEAR_FLAG_0',
    0x11: 'FILL_LAMP',
    0x12: 'CLEAR_SCREEN',
    0x13: 'SAVE_GAME',
    0x14: 'SWAP_OBJECTS',
    0x15: 'CONTINUE',
    0x16: 'TAKE_OBJECT_ALWAYS',
    0x17: 'SET_OBJECT_TO_ROOM',
    0x18: 'DELAY',
    0x19: 'DRAW_PICTURE',
    0x50: 'PRINT_MESSAGE',       # + message number
    0x60: 'PRINT_MESSAGE_CR',    # + message number with CR
}

# Known verb indices (from analysis)
VERBS = {
    0: '(any)', 1: 'GO', 2: 'GET', 3: 'DROP', 4: 'LOOK',
    5: 'OPEN', 6: 'CLOSE', 7: 'USE', 8: 'KILL', 9: 'HELP',
    10: 'CLIMB', 11: 'TURN', 12: 'PUSH', 13: 'PULL',
    14: 'LIGHT', 15: 'READ', 16: 'BREAK', 17: 'THROW',
    0xFE: '(any)',
}

# Known noun indices (partial)
NOUNS = {
    0: '(any)', 1: 'DOOR', 2: 'KEY', 3: 'KNIFE', 4: 'LAMP',
    5: 'CANDLE', 6: 'NOTE', 7: 'STAIRS', 8: 'WINDOW',
    0xFE: '(any)',
}


def decode_action(opcode):
    """Decode an action opcode into human-readable string."""
    if opcode >= 0x50 and opcode < 0x60:
        return f'PRINT_MSG({opcode - 0x50})'
    if opcode >= 0x60 and opcode < 0x70:
        return f'PRINT_MSG_CR({opcode - 0x60})'
    return ACTION_OPCODES.get(opcode, f'ACTION_${opcode:02X}')


def parse_rules_table(data, base_addr, name, max_entries=200):
    """Parse a condition/action rules table from binary data."""
    rules = []
    pos = 0
    entry_num = 0

    while pos < len(data) and entry_num < max_entries:
        if pos + 6 > len(data):
            break

        room = data[pos]
        verb = data[pos + 1]
        noun = data[pos + 2]
        skip = data[pos + 3]  # Bytes to skip after 6-byte header
        act_count = data[pos + 4]
        byte5 = data[pos + 5]

        # End marker
        if room == 0xFF and verb == 0xFF:
            break

        # Extract action bytes
        actions = []
        if act_count > 0 and pos + 6 + skip <= len(data):
            action_data = data[pos + 6:pos + 6 + min(skip, act_count * 2)]
            actions = list(action_data)

        rule = {
            'index': entry_num,
            'addr': base_addr + pos,
            'room': room,
            'verb': verb,
            'noun': noun,
            'skip': skip,
            'act_count': act_count,
            'byte5': byte5,
            'actions': actions,
            'raw': data[pos:pos + 6 + skip],
        }
        rules.append(rule)

        pos += 6 + skip
        entry_num += 1

    return rules


def format_rule(rule):
    """Format a rule as a human-readable string."""
    room_str = f'Room {rule["room"]:2d}' if rule['room'] != 0xFE else 'Any room'
    verb_str = VERBS.get(rule['verb'], f'Verb_{rule["verb"]:02X}')
    noun_str = NOUNS.get(rule['noun'], f'Noun_{rule["noun"]:02X}')

    actions_str = ', '.join(decode_action(a) for a in rule['actions'][:rule['act_count']])

    return f'[{rule["index"]:3d}] ${rule["addr"]:04X}  IF {room_str} AND {verb_str} AND {noun_str} THEN {actions_str}'


def cmd_rules(args):
    """Display the condition/action rule tables."""
    with open(args.file, 'rb') as f:
        data = f.read()

    print(f"\n=== Mystery House Rule Tables ===")
    print(f"  File: {os.path.basename(args.file)} ({len(data)} bytes)\n")

    # Parse global rules
    if TABLE_GLOBAL_OFFSET < len(data):
        global_data = data[TABLE_GLOBAL_OFFSET:TABLE_GLOBAL_OFFSET + 256]
        global_rules = parse_rules_table(global_data, 0x4400, 'Global')

        print(f"  --- Global Rules (any room) --- ({len(global_rules)} entries)\n")
        for rule in global_rules:
            print(f"    {format_rule(rule)}")
        print()

    # Parse room-specific rules
    if TABLE_ROOM_OFFSET < len(data):
        room_data = data[TABLE_ROOM_OFFSET:TABLE_ROOM_OFFSET + 2048]
        room_rules = parse_rules_table(room_data, 0x4500, 'Room-Specific')

        print(f"  --- Room-Specific Rules --- ({len(room_rules)} entries)\n")
        for rule in room_rules:
            print(f"    {format_rule(rule)}")
        print()

    total = len(global_rules) + len(room_rules) if TABLE_GLOBAL_OFFSET < len(data) else 0
    print(f"  Total rules: {total}\n")


def cmd_messages(args):
    """View or edit the message/string database."""
    with open(args.file, 'rb') as f:
        data = bytearray(f.read())

    print(f"\n=== Mystery House Messages ===")
    print(f"  File: {os.path.basename(args.file)} ({len(data)} bytes)\n")

    # Parse messages - high-ASCII strings delimited by $8D (carriage return)
    # Mystery House uses $8D as message separator, not $00
    messages = []
    pos = 0
    while pos < len(data):
        start = pos
        chars = []
        while pos < len(data) and data[pos] != 0x8D and data[pos] != 0x00:
            ch = data[pos] & 0x7F  # Strip high bit
            if 0x20 <= ch < 0x7F:
                chars.append(chr(ch))
            else:
                chars.append(f'\\x{data[pos]:02X}')
            pos += 1
        if chars:
            messages.append({
                'index': len(messages),
                'offset': start,
                'text': ''.join(chars),
                'raw_len': pos - start,
            })
        pos += 1  # Skip delimiter ($8D or $00)

    if args.edit is not None and args.text is not None:
        # Edit a specific message
        if args.edit < 0 or args.edit >= len(messages):
            print(f"Error: Message index {args.edit} out of range (0-{len(messages)-1})")
            sys.exit(1)

        msg = messages[args.edit]
        old_len = msg['raw_len']
        new_text = args.text.upper()
        new_encoded = bytearray(ord(c) | 0x80 for c in new_text)

        if len(new_encoded) > old_len:
            print(f"Warning: New text ({len(new_encoded)} bytes) longer than original ({old_len} bytes)")
            print(f"  This may corrupt subsequent messages. Use --force to proceed.")
            if not args.force:
                sys.exit(1)

        # Replace in-place (pad with spaces if shorter)
        offset = msg['offset']
        for i in range(old_len):
            if i < len(new_encoded):
                data[offset + i] = new_encoded[i]
            else:
                data[offset + i] = 0xA0  # High-ASCII space

        output = args.output if args.output else args.file
        with open(output, 'wb') as f:
            f.write(data)
        print(f"  Updated message #{args.edit}: \"{new_text}\"")
        print(f"  Saved to {output}\n")
        return

    # Display all messages
    print(f"  {'#':>4s}  {'Offset':>6s}  {'Len':>3s}  Text")
    print(f"  {'---':>4s}  {'------':>6s}  {'---':>3s}  ----")
    for msg in messages:
        print(f"  {msg['index']:4d}  ${msg['offset']:04X}  {msg['raw_len']:3d}  {msg['text']}")

    print(f"\n  Total: {len(messages)} messages, {len(data)} bytes\n")


def cmd_graphics(args):
    """View the graphics block directory."""
    with open(args.file, 'rb') as f:
        data = f.read()

    print(f"\n=== Mystery House Graphics Block Directory ===")
    print(f"  File: {os.path.basename(args.file)} ({len(data)} bytes)\n")

    if len(data) < 3:
        print("  Error: File too small")
        return

    header = data[:3]
    print(f"  Header: {' '.join(f'{b:02X}' for b in header)}\n")
    print(f"  {'Pic#':>4s}  {'Block':>5s}  {'Offset':>6s}")
    print(f"  {'----':>4s}  {'-----':>5s}  {'------':>6s}")

    entries = 0
    for i in range(100):
        off = 3 + i * 3
        if off + 2 >= len(data):
            break
        block = data[off]
        offset = data[off + 1] | (data[off + 2] << 8)
        if block == 0 and offset == 0:
            continue
        print(f"  {i:4d}  {block:5d}  ${offset:04X}")
        entries += 1

    print(f"\n  Total: {entries} picture entries\n")


def cmd_rooms(args):
    """View room descriptions and connections (from embedded data)."""
    with open(args.file, 'rb') as f:
        data = f.read()

    print(f"\n=== Mystery House Room Data ===")
    print(f"  File: {os.path.basename(args.file)} ({len(data)} bytes)\n")

    # Room table at $5300 in memory = offset $4B00 in file
    room_table_offset = 0x5300 - LOAD_ADDR
    if room_table_offset + 256 > len(data):
        print("  Error: Room table not found at expected offset")
        return

    print(f"  Room table at memory $5300 (file offset ${room_table_offset:04X}):\n")
    print(f"  Hex dump of room table ($5300-$53FF):\n")

    for row in range(16):
        off = room_table_offset + row * 16
        hex_str = ' '.join(f'{data[off + j]:02X}' for j in range(16))
        ascii_str = ''.join(
            chr(data[off + j] & 0x7F) if 32 <= (data[off + j] & 0x7F) < 127 else '.'
            for j in range(16)
        )
        print(f"    ${0x5300 + row * 16:04X}: {hex_str}  |{ascii_str}|")

    # Count embedded strings
    string_count = 0
    pos = 0
    while pos < len(data):
        # Look for printable high-ASCII sequences
        if data[pos] & 0x80 and (data[pos] & 0x7F) >= 0x20:
            run = 0
            while pos + run < len(data) and data[pos + run] & 0x80 and (data[pos + run] & 0x7F) >= 0x20:
                run += 1
            if run >= 4:
                string_count += 1
            pos += max(run, 1)
        else:
            pos += 1

    print(f"\n  Embedded strings found: {string_count}")

    # Scan for action dispatch table
    dispatch_offset = 0x6535 - LOAD_ADDR
    if dispatch_offset + 50 < len(data):
        print(f"\n  Action dispatch table at $6535:")
        print(f"  {'Opcode':>6s}  {'Handler':>7s}")
        print(f"  {'------':>6s}  {'-------':>7s}")
        for i in range(25):
            off = dispatch_offset + i * 2
            addr = data[off] | (data[off + 1] << 8)
            name = ACTION_OPCODES.get(i, f'OP_{i:02X}')
            print(f"  {i:6d}  ${addr:04X}  {name}")

    print()


def main():
    parser = argparse.ArgumentParser(
        description='Mystery House - Game Data Tools',
        epilog='Part of the Rosetta archaeology toolkit.')
    sub = parser.add_subparsers(dest='command')

    p_rules = sub.add_parser('rules', help='View condition/action rule tables')
    p_rules.add_argument('file', help='ADVENTURE binary file')

    p_msg = sub.add_parser('messages', help='View/edit message strings')
    p_msg.add_argument('file', help='MESSAGES file')
    p_msg.add_argument('--edit', type=int, help='Message index to edit')
    p_msg.add_argument('--text', help='New text for message')
    p_msg.add_argument('--output', '-o', help='Output file')
    p_msg.add_argument('--force', action='store_true', help='Allow oversized edits')

    p_rooms = sub.add_parser('rooms', help='View room data')
    p_rooms.add_argument('file', help='ADVENTURE binary file')

    p_gfx = sub.add_parser('graphics', help='View graphics block directory')
    p_gfx.add_argument('file', help='BLOCK DIRECTORY file')

    args = parser.parse_args()
    if args.command == 'rules':
        cmd_rules(args)
    elif args.command == 'messages':
        cmd_messages(args)
    elif args.command == 'rooms':
        cmd_rooms(args)
    elif args.command == 'graphics':
        cmd_graphics(args)
    else:
        parser.print_help()


if __name__ == '__main__':
    main()
