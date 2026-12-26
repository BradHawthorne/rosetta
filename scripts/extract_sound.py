#!/usr/bin/env python3
"""Speaker toggle frequency analysis from analysis JSON + binary.

Finds functions that access $C030 (SPKR) from the hardware section,
analyzes timing loops around speaker toggles, estimates frequencies
and note durations.

Usage:
    python scripts/extract_sound.py analysis.json binary_file
    python scripts/extract_sound.py analysis.json binary_file --output analysis/sound_analysis.md
"""

import argparse
import json
import os
import sys


# Apple II speaker toggle address
SPKR = 0xC030

# 6502 cycle counts for common instructions
CYCLES = {
    0xA9: 2,   # LDA #imm
    0xA2: 2,   # LDX #imm
    0xA0: 2,   # LDY #imm
    0xCA: 2,   # DEX
    0x88: 2,   # DEY
    0xE8: 2,   # INX
    0xC8: 2,   # INY
    0xD0: 2,   # BNE (taken: 3, not taken: 2, page cross: 4)
    0xF0: 2,   # BEQ
    0x10: 2,   # BPL
    0x30: 2,   # BMI
    0x90: 2,   # BCC
    0xB0: 2,   # BCS
    0x18: 2,   # CLC
    0x38: 2,   # SEC
    0xEA: 2,   # NOP
    0xAD: 4,   # LDA abs
    0x8D: 4,   # STA abs
    0x2C: 4,   # BIT abs
    0xCE: 6,   # DEC abs
    0xEE: 6,   # INC abs
    0xC6: 5,   # DEC zp
    0xE6: 5,   # INC zp
    0x60: 6,   # RTS
    0x20: 6,   # JSR
    0x4C: 3,   # JMP abs
}


def load_binary(path):
    """Load binary file."""
    with open(path, 'rb') as f:
        return f.read()


def find_speaker_functions(data, binary, base_addr):
    """Find functions that access the speaker toggle."""
    equates = data.get('equates', [])
    functions = data.get('functions', [])

    # Find speaker equate references
    spkr_addrs = set()
    for eq in equates:
        addr = int(eq['address'], 16)
        if addr == SPKR:
            spkr_addrs.add(eq['name'])

    # Find functions that access speaker via hardware subsystem
    speaker_funcs = []
    hw = data.get('hardware', {})
    subsys = hw.get('subsystems', {})

    if subsys.get('speaker', 0) == 0:
        return []

    # Scan binary for speaker toggle references
    spkr_lo = SPKR & 0xFF  # 0x30
    spkr_hi = (SPKR >> 8) & 0xFF  # 0xC0

    for func in functions:
        func_addr = int(func['address'], 16)
        end_addr = int(func.get('end_address', '0x000000'), 16)
        if end_addr <= func_addr:
            continue

        start_off = func_addr - base_addr
        end_off = end_addr - base_addr

        if start_off < 0 or end_off > len(binary):
            continue

        # Search for LDA/STA/BIT $C030 pattern
        has_spkr = False
        spkr_offsets = []
        for i in range(start_off, min(end_off, len(binary) - 2)):
            opcode = binary[i]
            # Check for abs addressing with $C030
            if opcode in (0xAD, 0x8D, 0x2C, 0xAE, 0x8E, 0xAC, 0x8C):
                if i + 2 < len(binary):
                    lo = binary[i + 1]
                    hi = binary[i + 2]
                    if lo == spkr_lo and hi == spkr_hi:
                        has_spkr = True
                        spkr_offsets.append(i)

        if has_spkr:
            speaker_funcs.append({
                'address': func['address'],
                'name': func.get('name', '?'),
                'size': func.get('size', 0),
                'spkr_offsets': spkr_offsets,
                'start_off': start_off,
                'end_off': end_off,
            })

    return speaker_funcs


def analyze_timing_loop(binary, spkr_offset, func_start, func_end):
    """Analyze timing loop around a speaker toggle.

    Looks backward from the speaker access for delay loop patterns:
    - LDX/LDY #imm ; DEX/DEY ; BNE (simple delay)
    - Nested loops
    """
    results = {}

    # Look backward for loop setup (LDX/LDY #imm)
    # Then forward for delay loop (DEX/DEY; BNE back)
    search_start = max(func_start, spkr_offset - 20)
    search_end = min(func_end, spkr_offset + 20)

    # Find delay loops near the speaker toggle
    for i in range(search_start, search_end):
        if i >= len(binary):
            break
        opcode = binary[i]

        # LDX #imm or LDY #imm (loop counter setup)
        if opcode in (0xA2, 0xA0) and i + 1 < len(binary):
            count = binary[i + 1]
            if count == 0:
                count = 256  # 0 means 256 iterations

            # Look for DEX/DEY + BNE following
            for j in range(i + 2, min(i + 10, len(binary) - 1)):
                dec_op = binary[j]
                if dec_op in (0xCA, 0x88):  # DEX or DEY
                    if j + 1 < len(binary) and binary[j + 1] == 0xD0:  # BNE
                        # Simple delay loop
                        loop_cycles = 5  # DEX(2) + BNE taken(3)
                        total_cycles = count * loop_cycles
                        results['delay_count'] = count
                        results['loop_cycles'] = loop_cycles
                        results['total_delay_cycles'] = total_cycles
                        break

    return results


def estimate_frequency(half_period_cycles):
    """Estimate frequency from half-period cycle count.

    Apple II clock: 1.0227 MHz (NTSC) or 1.0206 MHz (PAL)
    """
    clock_hz = 1022700  # NTSC
    if half_period_cycles <= 0:
        return 0
    freq = clock_hz / (2 * half_period_cycles)
    return freq


def note_name(freq):
    """Convert frequency to nearest musical note name."""
    if freq <= 0:
        return "?"

    # A4 = 440 Hz
    import math
    semitones = 12 * math.log2(freq / 440.0)
    note_num = round(semitones) + 69  # MIDI note number
    if note_num < 0 or note_num > 127:
        return f"{freq:.0f} Hz"

    notes = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B']
    name = notes[note_num % 12]
    octave = (note_num // 12) - 1
    return f"{name}{octave}"


def generate_sound_report(data, binary, base_addr, output_path):
    """Generate sound analysis report."""
    speaker_funcs = find_speaker_functions(data, binary, base_addr)

    lines = []
    lines.append("# Sound Analysis")
    lines.append("")

    meta = data.get('meta', {})
    lines.append(f"**Binary:** {os.path.basename(meta.get('input_file', '?'))}")
    lines.append(f"**CPU:** {meta.get('cpu_target', '?')}")
    lines.append("")

    hw = data.get('hardware', {})
    subsys = hw.get('subsystems', {})
    speaker_accesses = subsys.get('speaker', 0)
    lines.append(f"**Speaker I/O accesses:** {speaker_accesses}")
    lines.append(f"**Functions with speaker access:** {len(speaker_funcs)}")
    lines.append("")

    if not speaker_funcs:
        lines.append("No speaker access detected in this binary.")
        with open(output_path, 'w', encoding='utf-8') as f:
            f.write('\n'.join(lines))
        return output_path

    lines.append("## Speaker Functions")
    lines.append("")
    lines.append("| Address | Name | Size | Toggle Points |")
    lines.append("|---------|------|------|---------------|")

    for func in speaker_funcs:
        toggle_count = len(func['spkr_offsets'])
        lines.append(f"| `{func['address']}` | {func['name']} | {func['size']} | {toggle_count} |")

    lines.append("")

    # Detailed analysis per function
    for func in speaker_funcs:
        lines.append(f"### {func['name']} (`{func['address']}`)")
        lines.append("")

        for spkr_off in func['spkr_offsets']:
            addr = base_addr + spkr_off
            lines.append(f"**Toggle at `${addr:04X}`:**")

            timing = analyze_timing_loop(binary, spkr_off,
                                         func['start_off'], func['end_off'])

            if timing.get('delay_count'):
                count = timing['delay_count']
                total = timing['total_delay_cycles']
                freq = estimate_frequency(total)
                note = note_name(freq) if freq > 0 else '?'

                lines.append(f"- Delay loop: {count} iterations x "
                             f"{timing['loop_cycles']} cycles = {total} cycles")
                lines.append(f"- Estimated frequency: {freq:.1f} Hz ({note})")
            else:
                lines.append("- No simple delay loop detected (complex timing)")

            lines.append("")

    # Summary
    lines.append("## Sound System Summary")
    lines.append("")
    lines.append("The Apple II speaker produces sound by toggling soft switch $C030. "
                 "Each read/write to this address clicks the speaker diaphragm. "
                 "By toggling at precise intervals (controlled by delay loops), "
                 "the program generates tones.")
    lines.append("")
    lines.append("### Technical Notes")
    lines.append("")
    lines.append("- Apple II clock: 1.0227 MHz (NTSC)")
    lines.append("- Speaker toggle: LDA/STA/BIT $C030")
    lines.append("- Frequency = clock / (2 * half_period_cycles)")
    lines.append("- Simple delay: LDX #n; DEX; BNE (5 cycles/iteration)")

    with open(output_path, 'w', encoding='utf-8') as f:
        f.write('\n'.join(lines))
    return output_path


def main():
    parser = argparse.ArgumentParser(
        description='Analyze speaker toggle patterns from analysis JSON')
    parser.add_argument('analysis_json', help='Path to analysis JSON file')
    parser.add_argument('binary_file', help='Path to binary file')
    parser.add_argument('--output', '-o', default='analysis/sound_analysis.md',
                        help='Output markdown file')
    args = parser.parse_args()

    with open(args.analysis_json, 'r') as f:
        data = json.load(f)

    binary = load_binary(args.binary_file)
    base_addr = int(data.get('meta', {}).get('base_address', '0x0000'), 16)

    os.makedirs(os.path.dirname(args.output) or '.', exist_ok=True)
    path = generate_sound_report(data, binary, base_addr, args.output)
    print(f"Sound analysis written to: {path}")


if __name__ == '__main__':
    main()
