#!/usr/bin/env python3
"""Generate standard equate include files from deasmiigs C source data.

Parses luma_equates.c and prodos8.c to extract equate definitions,
then generates categorized .equ files for use with asmiigs.

Usage: python generate_equates.py [--output-dir DIR]
"""

import argparse
import os
import re
import sys
from collections import defaultdict

# Category mapping from luma_equates.c
LUMA_CATEGORIES = {
    "EQ_CAT_ZEROPAGE": "zeropage",
    "EQ_CAT_STACK": "stack",
    "EQ_CAT_TEXT": "text",
    "EQ_CAT_LORES": "lores",
    "EQ_CAT_HIRES": "hires",
    "EQ_CAT_SHR": "shr",
    "EQ_CAT_HARDWARE": "hardware",
    "EQ_CAT_DOC": "doc",
    "EQ_CAT_ROM": "rom",
    "EQ_CAT_GSOS": "gsos",
    "EQ_CAT_PRODOS": "prodos",
    "EQ_CAT_FIRMWARE": "firmware",
    "EQ_CAT_VECTORS": "vectors",
    "EQ_CAT_BANKS": "banks",
    "EQ_CAT_SLOTS": "slots",
    "EQ_CAT_MISC": "misc",
}

ROM_CATEGORIES = {
    "ROM_CAT_MONITOR": "monitor",
    "ROM_CAT_BASIC": "basic",
    "ROM_CAT_INTBASIC": "intbasic",
    "ROM_CAT_DOS33": "dos33",
    "ROM_CAT_PRODOS": "prodos",
    "ROM_CAT_FIRMWARE": "firmware",
}

# ---------------------------------------------------------------------------
# Name corrections for garbled entries in luma_equates.c and prodos8.c.
# Ledger DSM-13.  A 47-entry NAME_CORRECTIONS map and a 22-entry
# DESC_CORRECTIONS map stood here.  They repaired names corrupted by an
# "ESSION" substitution -- RNDL as RESSION, TXTTAB as REMESSION, AN0OFF as
# ANESSION0, and 38 more -- but they repaired them HERE, at generation time,
# and not in `apps/deasmiigs/src/luma_equates.c` and `prodos8.c`, which is
# what deasmiigs itself emits from at runtime.
#
# So the corruption was invisible in the generated .equ files and fully
# present in the tool: `deasmiigs --equates` substituted `ANESSION0` into
# operands and emitted `ANESSION0 EQU $E0C058`.  The map also covered only
# 23 of the 41 corrupted names, so 18 leaked through even here -- one of
# them into a shipped artefact (`iigs.equ`).
#
# Both maps are deleted and the 40 genuinely corrupted names are repaired in
# the C sources.  There is nothing left to correct at generation time, which
# is the point: a repair map downstream of the defect hides the defect from
# exactly one consumer and leaves every other one broken.
#
# `SESSION` at $E117 is NOT corrupted -- it is the GS/OS session-flags byte,
# and the old map carried a comment saying so.  It is the sole remaining
# "ESSION" in either source, and `deasmiigs_equate_names` asserts that it is
# the only one.

# ---------------------------------------------------------------------------
# Apple II Soft Switches ($C000-$C07F) — missing from luma_equates.c
# These are 16-bit addresses used by 8-bit Apple II code.
# Canonical names from Apple II Reference Manual.
# ---------------------------------------------------------------------------
APPLE2_SOFT_SWITCHES = [
    # Keyboard
    (0xC000, "KBD",       "Keyboard data (read)"),
    (0xC010, "KBDSTRB",   "Keyboard strobe (clear)"),

    # Tape
    (0xC020, "TAPEOUT",   "Cassette output toggle"),

    # Speaker
    (0xC030, "SPKR",      "Speaker toggle"),

    # Utility strobes
    (0xC040, "STROBE",    "Game I/O strobe"),

    # Display soft switches
    (0xC050, "TXTCLR",    "Switch to graphics mode"),
    (0xC051, "TXTSET",    "Switch to text mode"),
    (0xC052, "MIXCLR",    "Full-screen mode"),
    (0xC053, "MIXSET",    "Mixed text/graphics mode"),
    (0xC054, "LOWSCR",    "Display page 1"),
    (0xC055, "HISCR",     "Display page 2"),
    (0xC056, "LORES",     "Lo-res graphics mode"),
    (0xC057, "HIRES",     "Hi-res graphics mode"),

    # Annunciators
    (0xC058, "AN0OFF",    "Annunciator 0 off"),
    (0xC059, "AN0ON",     "Annunciator 0 on"),
    (0xC05A, "AN1OFF",    "Annunciator 1 off"),
    (0xC05B, "AN1ON",     "Annunciator 1 on"),
    (0xC05C, "AN2OFF",    "Annunciator 2 off"),
    (0xC05D, "AN2ON",     "Annunciator 2 on"),
    (0xC05E, "AN3OFF",    "Annunciator 3 off"),
    (0xC05F, "AN3ON",     "Annunciator 3 on"),

    # Game I/O
    (0xC060, "TAPEIN",    "Cassette input"),
    (0xC061, "PB0",       "Pushbutton 0 / Open Apple"),
    (0xC062, "PB1",       "Pushbutton 1 / Closed Apple"),
    (0xC063, "PB2",       "Pushbutton 2"),
    (0xC064, "PADDL0",    "Game paddle 0"),
    (0xC065, "PADDL1",    "Game paddle 1"),
    (0xC066, "PADDL2",    "Game paddle 2"),
    (0xC067, "PADDL3",    "Game paddle 3"),
    (0xC070, "PTRIG",     "Paddle trigger / timer reset"),

    # IIe/IIc bank switching
    (0xC080, "RDRAM_B2",  "Read RAM bank 2, write-protect"),
    (0xC081, "ROMIN",     "Read ROM, write-enable RAM"),
    (0xC082, "ROMIN2",    "Read ROM, write-protect RAM"),
    (0xC083, "RDRAM",     "Read/write RAM bank 2"),
    (0xC088, "RDRAM_B1",  "Read RAM bank 1, write-protect"),
    (0xC089, "ROMIN_B1",  "Read ROM, write-enable RAM bank 1"),
    (0xC08A, "ROMIN2_B1", "Read ROM, write-protect RAM bank 1"),
    (0xC08B, "RDRAM2",    "Read/write RAM bank 1"),
]


def apply_corrections(name, addr, desc):
    """Ledger DSM-13: nothing to correct -- the C sources are now the truth.

    Kept as an identity function rather than deleted at every call site, so a
    future need for a genuine generation-time transform has an obvious home and
    does not get open-coded into the three parsers.
    """
    del addr  # part of the old lookup key; retained for signature stability
    return name, desc


def parse_luma_equates(filepath):
    """Parse luma_equates.c and extract equate entries."""
    equates = []
    pattern = re.compile(
        r'\{(0x[0-9A-Fa-f]+),\s*"([^"]+)",\s*"([^"]*)",\s*(\w+),\s*(\d+),\s*(true|false)\}'
    )
    with open(filepath, "r", encoding="utf-8") as f:
        for line in f:
            m = pattern.search(line)
            if m:
                addr = int(m.group(1), 16)
                name = m.group(2)
                desc = m.group(3)
                cat = LUMA_CATEGORIES.get(m.group(4), "misc")
                size = int(m.group(5))
                is_ptr = m.group(6) == "true"
                name, desc = apply_corrections(name, addr, desc)
                equates.append({
                    "addr": addr, "name": name, "desc": desc,
                    "cat": cat, "size": size, "is_ptr": is_ptr
                })
    return equates


def parse_rom_entries(filepath):
    """Parse prodos8.c and extract ROM entry points."""
    entries = []
    pattern = re.compile(
        r'\{(0x[0-9A-Fa-f]+),\s*"([^"]+)",\s*"([^"]*)",\s*(\w+),\s*(true|false)\}'
    )
    with open(filepath, "r", encoding="utf-8") as f:
        for line in f:
            m = pattern.search(line)
            if m:
                addr = int(m.group(1), 16)
                name = m.group(2)
                desc = m.group(3)
                cat = ROM_CATEGORIES.get(m.group(4), "misc")
                is_routine = m.group(5) == "true"
                name, desc = apply_corrections(name, addr, desc)
                entries.append({
                    "addr": addr, "name": name, "desc": desc,
                    "cat": cat, "is_routine": is_routine
                })
    return entries


def parse_zp_entries(filepath):
    """Parse prodos8.c for zero-page entries."""
    entries = []
    pattern = re.compile(
        r'\{(0x[0-9A-Fa-f]+),\s*"([^"]+)",\s*"([^"]*)"\}'
    )
    in_zp_table = False
    with open(filepath, "r", encoding="utf-8") as f:
        for line in f:
            if "zp_entries" in line and "[" in line:
                in_zp_table = True
                continue
            if in_zp_table:
                if line.strip().startswith("};"):
                    in_zp_table = False
                    continue
                m = pattern.search(line)
                if m:
                    addr = int(m.group(1), 16)
                    name = m.group(2)
                    desc = m.group(3)
                    name, desc = apply_corrections(name, addr, desc)
                    entries.append({"addr": addr, "name": name, "desc": desc})
    return entries


def dedup_by_name(entries):
    """Remove duplicate symbol names, keeping the entry with the lowest address."""
    seen_names = {}
    result = []
    for e in entries:
        name = e["name"]
        if name in seen_names:
            # Keep the one with the lower address
            existing = seen_names[name]
            if e["addr"] < existing["addr"]:
                result.remove(existing)
                seen_names[name] = e
                result.append(e)
            # else skip this duplicate
        else:
            seen_names[name] = e
            result.append(e)
    return result


def format_equ_line(name, addr, desc, addr_width=4):
    """Format a single EQU line with aligned comment."""
    fmt = f"${addr:0{addr_width}X}"
    line = f"{name:<12} EQU {fmt}"
    if desc:
        line = f"{line:<30} ; {desc}"
    return line


def write_header(f, title, description):
    """Write file header."""
    f.write(f"; {'=' * 70}\n")
    f.write(f"; {title}\n")
    f.write(f"; {description}\n")
    f.write(f"; {'=' * 70}\n")
    f.write(f"; Auto-generated by generate_equates.py\n")
    f.write(f"; Source: apps/deasmiigs/src/luma_equates.c, prodos8.c\n")
    f.write(f"; {'=' * 70}\n\n")


def generate_apple2_equ(luma_equates, zp_entries, rom_entries, output_dir):
    """Generate apple2.equ — hardware I/O and zero page."""
    filepath = os.path.join(output_dir, "apple2.equ")

    # Collect zero page from both sources, dedup by address (luma has priority)
    zp = {}
    for e in luma_equates:
        if e["cat"] == "zeropage":
            zp[e["addr"]] = e
    for e in zp_entries:
        if e["addr"] not in zp:
            zp[e["addr"]] = {"addr": e["addr"], "name": e["name"],
                              "desc": e["desc"], "size": 1, "is_ptr": False}
    zp_sorted = sorted(zp.values(), key=lambda e: e["addr"])
    # Deduplicate by symbol name (keep lowest address)
    zp_sorted = dedup_by_name(zp_sorted)

    # Collect slot I/O
    slots = [e for e in luma_equates if e["cat"] == "slots"]
    slots.sort(key=lambda e: e["addr"])

    total = 0
    with open(filepath, "w", encoding="utf-8", newline="") as f:
        write_header(f, "Apple II Hardware Equates",
                     "Soft switches, zero page, and system addresses")

        # Zero page - System ($00-$4F)
        f.write("; --- Zero Page - System ($00-$4F) ---\n\n")
        for e in zp_sorted:
            if e["addr"] <= 0x4F:
                f.write(format_equ_line(e["name"], e["addr"], e["desc"], 2) + "\n")
                total += 1
        f.write("\n")

        # Zero page - Applesoft BASIC ($50-$FF)
        f.write("; --- Zero Page - Applesoft BASIC ($50-$FF) ---\n\n")
        for e in zp_sorted:
            if 0x50 <= e["addr"] <= 0xFF:
                f.write(format_equ_line(e["name"], e["addr"], e["desc"], 2) + "\n")
                total += 1
        f.write("\n")

        # System areas
        f.write("; --- System Areas ---\n\n")
        sys_areas = [
            (0x0100, "STACK",    "Hardware stack page"),
            (0x0200, "KEYBUF",   "Keyboard input buffer (256 bytes)"),
            (0x0300, "USRVEC",   "User vector area"),
            (0x03D0, "DOS_WARMSTART", "DOS 3.3 warm start vector"),
            (0x03F2, "SOFTEV",   "Applesoft warm start vector"),
            (0x03F4, "PWREDUP",  "Power-up byte ($A5 = valid)"),
        ]
        for addr, name, desc in sys_areas:
            f.write(format_equ_line(name, addr, desc) + "\n")
            total += 1
        f.write("\n")

        # Soft switches
        f.write("; --- Soft Switches ($C000-$C0FF) ---\n")
        f.write("; Read or write to activate; accent on READ vs WRITE varies\n\n")
        prev_group = ""
        groups = [
            ("Keyboard",           0xC000, 0xC01F),
            ("Tape / Speaker",     0xC020, 0xC04F),
            ("Display Mode",       0xC050, 0xC057),
            ("Annunciators",       0xC058, 0xC05F),
            ("Game I/O",           0xC060, 0xC07F),
            ("Language Card",      0xC080, 0xC08F),
        ]
        for addr, name, desc in APPLE2_SOFT_SWITCHES:
            # Find group
            group = ""
            for gname, lo, hi in groups:
                if lo <= addr <= hi:
                    group = gname
                    break
            if group != prev_group:
                if prev_group:
                    f.write("\n")
                f.write(f"; {group}\n")
                prev_group = group
            f.write(format_equ_line(name, addr, desc) + "\n")
            total += 1
        f.write("\n")

        # Slot I/O
        if slots:
            f.write("; --- Slot I/O ---\n\n")
            for e in slots:
                f.write(format_equ_line(e["name"], e["addr"], e["desc"]) + "\n")
                total += 1
        f.write("\n")

    print(f"  Generated {filepath} ({total} entries)")


def generate_apple2rom_equ(rom_entries, output_dir):
    """Generate apple2rom.equ — Monitor and Applesoft ROM routines."""
    filepath = os.path.join(output_dir, "apple2rom.equ")

    monitor = [e for e in rom_entries if e["cat"] == "monitor"]
    basic = [e for e in rom_entries if e["cat"] == "basic"]
    intbasic = [e for e in rom_entries if e["cat"] == "intbasic"]
    monitor.sort(key=lambda e: e["addr"])
    basic.sort(key=lambda e: e["addr"])
    intbasic.sort(key=lambda e: e["addr"])

    # Deduplicate by name within each group
    monitor = dedup_by_name(monitor)
    basic = dedup_by_name(basic)
    intbasic = dedup_by_name(intbasic)

    with open(filepath, "w", encoding="utf-8", newline="") as f:
        write_header(f, "Apple II ROM Equates",
                     "Monitor, Applesoft BASIC, and Integer BASIC ROM routines")

        if monitor:
            f.write("; --- Monitor ROM ($F800-$FFFF) ---\n\n")
            for e in monitor:
                f.write(format_equ_line(e["name"], e["addr"], e["desc"]) + "\n")
            f.write("\n")

        if basic:
            f.write("; --- Applesoft BASIC ($D000-$F7FF) ---\n\n")
            for e in basic:
                f.write(format_equ_line(e["name"], e["addr"], e["desc"]) + "\n")
            f.write("\n")

        if intbasic:
            f.write("; --- Integer BASIC ---\n\n")
            for e in intbasic:
                f.write(format_equ_line(e["name"], e["addr"], e["desc"]) + "\n")
            f.write("\n")

    total = len(monitor) + len(basic) + len(intbasic)
    print(f"  Generated {filepath} ({total} entries)")


def generate_prodos_equ(rom_entries, output_dir):
    """Generate prodos.equ — ProDOS 8 MLI and DOS 3.3 equates."""
    filepath = os.path.join(output_dir, "prodos.equ")

    prodos = [e for e in rom_entries if e["cat"] == "prodos"]
    dos33 = [e for e in rom_entries if e["cat"] == "dos33"]
    prodos.sort(key=lambda e: e["addr"])
    dos33.sort(key=lambda e: e["addr"])

    # ProDOS MLI call codes — standard (v2 / enhanced)
    # v1 codes ($40/$41/$80/$81) are aliased with _V1 suffix
    mli_calls = [
        (0x40, "P_ALLOC_INT_V1",    "Allocate interrupt (ProDOS 1.x)"),
        (0x41, "P_DEALLOC_INT_V1",  "Deallocate interrupt (ProDOS 1.x)"),
        (0x65, "P_QUIT",            "Quit to ProDOS dispatcher"),
        (0x80, "P_READ_BLOCK_V1",   "Read disk block (ProDOS 1.x)"),
        (0x81, "P_WRITE_BLOCK_V1",  "Write disk block (ProDOS 1.x)"),
        (0xC0, "P_ALLOC_INTERRUPT", "Allocate interrupt handler"),
        (0xC1, "P_DEALLOC_INTERRUPT", "Deallocate interrupt handler"),
        (0xC2, "P_READ_BLOCK",      "Read disk block"),
        (0xC3, "P_WRITE_BLOCK",     "Write disk block"),
        (0xC4, "P_GET_TIME",        "Get date/time"),
        (0xC5, "P_CREATE",          "Create file/directory"),
        (0xC6, "P_DESTROY",         "Delete file"),
        (0xC7, "P_RENAME",          "Rename file"),
        (0xC8, "P_SET_FILE_INFO",   "Set file attributes"),
        (0xC9, "P_GET_FILE_INFO",   "Get file attributes"),
        (0xCA, "P_ONLINE",          "List online volumes"),
        (0xCB, "P_SET_PREFIX",      "Set pathname prefix"),
        (0xCC, "P_GET_PREFIX",      "Get pathname prefix"),
        (0xCE, "P_OPEN",            "Open file"),
        (0xCF, "P_NEWLINE",         "Set newline character"),
        (0xD0, "P_READ",            "Read from file"),
        (0xD1, "P_WRITE",           "Write to file"),
        (0xD2, "P_CLOSE",           "Close file"),
        (0xD3, "P_FLUSH",           "Flush file buffer"),
        (0xD4, "P_SET_MARK",        "Set file position"),
        (0xD5, "P_GET_MARK",        "Get file position"),
        (0xD6, "P_SET_EOF",         "Set end of file"),
        (0xD7, "P_GET_EOF",         "Get end of file"),
        (0xD8, "P_SET_BUF",         "Set file buffer address"),
        (0xD9, "P_GET_BUF",         "Get file buffer address"),
    ]

    with open(filepath, "w", encoding="utf-8", newline="") as f:
        write_header(f, "ProDOS 8 Equates",
                     "MLI call codes, system addresses, and DOS 3.3 compatibility")

        # ProDOS system addresses (skip any that duplicate the MLI entry)
        f.write("; --- ProDOS 8 System ---\n\n")
        f.write(format_equ_line("MLI", 0xBF00, "Machine Language Interface entry") + "\n")
        seen_names = {"MLI"}
        if prodos:
            for e in prodos:
                if e["name"] not in seen_names:
                    f.write(format_equ_line(e["name"], e["addr"], e["desc"]) + "\n")
                    seen_names.add(e["name"])
        f.write("\n")

        f.write("; --- ProDOS MLI Call Codes ---\n")
        f.write("; Usage: JSR MLI / DB call_code / DW param_block\n\n")
        for code, name, desc in sorted(mli_calls, key=lambda x: x[0]):
            f.write(format_equ_line(name, code, desc, 2) + "\n")
        f.write("\n")

        if dos33:
            f.write("; --- DOS 3.3 ---\n\n")
            for e in dos33:
                f.write(format_equ_line(e["name"], e["addr"], e["desc"]) + "\n")
            f.write("\n")

    total = len(seen_names) + len(dos33) + len(mli_calls)
    print(f"  Generated {filepath} ({total} entries)")


def generate_iigs_equ(luma_equates, output_dir):
    """Generate iigs.equ — IIgs-specific equates."""
    filepath = os.path.join(output_dir, "iigs.equ")

    # IIgs-specific categories
    shr = [e for e in luma_equates if e["cat"] == "shr"]
    doc = [e for e in luma_equates if e["cat"] == "doc"]
    gsos = [e for e in luma_equates if e["cat"] == "gsos"]
    vectors = [e for e in luma_equates if e["cat"] == "vectors"]
    banks = [e for e in luma_equates if e["cat"] == "banks"]
    firmware = [e for e in luma_equates if e["cat"] == "firmware"]
    hw_mega2 = [e for e in luma_equates if e["cat"] == "hardware"
                and e["addr"] >= 0xE0C000]

    for lst in [shr, doc, gsos, vectors, banks, firmware, hw_mega2]:
        lst.sort(key=lambda e: e["addr"])

    # Dedup each list by name
    shr = dedup_by_name(shr)
    doc = dedup_by_name(doc)
    gsos = dedup_by_name(gsos)
    vectors = dedup_by_name(vectors)
    banks = dedup_by_name(banks)
    firmware = dedup_by_name(firmware)
    hw_mega2 = dedup_by_name(hw_mega2)

    with open(filepath, "w", encoding="utf-8", newline="") as f:
        write_header(f, "Apple IIgs Equates",
                     "IIgs-specific hardware, DOC, SHR, GS/OS, and vectors")

        if hw_mega2:
            f.write("; --- Mega II I/O ($E0C000-$E0C07F) ---\n\n")
            for e in hw_mega2:
                f.write(format_equ_line(e["name"], e["addr"], e["desc"], 6) + "\n")
            f.write("\n")

        if doc:
            f.write("; --- DOC (Ensoniq) Sound Chip ---\n\n")
            for e in doc:
                f.write(format_equ_line(e["name"], e["addr"], e["desc"], 6) + "\n")
            f.write("\n")

        if shr:
            f.write("; --- Super Hi-Res ($E12000-$E1FFFF) ---\n\n")
            for e in shr:
                f.write(format_equ_line(e["name"], e["addr"], e["desc"], 6) + "\n")
            f.write("\n")

        if gsos:
            f.write("; --- GS/OS System ---\n\n")
            for e in gsos:
                f.write(format_equ_line(e["name"], e["addr"], e["desc"], 6) + "\n")
            f.write("\n")

        if vectors:
            f.write("; --- CPU Vectors ---\n\n")
            for e in vectors:
                f.write(format_equ_line(e["name"], e["addr"], e["desc"], 6) + "\n")
            f.write("\n")

        if banks:
            f.write("; --- Memory Banks ---\n\n")
            for e in banks:
                f.write(format_equ_line(e["name"], e["addr"], e["desc"], 6) + "\n")
            f.write("\n")

        if firmware:
            f.write("; --- Firmware ROM ---\n\n")
            for e in firmware:
                f.write(format_equ_line(e["name"], e["addr"], e["desc"], 6) + "\n")
            f.write("\n")

    total = sum(len(lst) for lst in [shr, doc, gsos, vectors, banks, firmware, hw_mega2])
    print(f"  Generated {filepath} ({total} entries)")


def main():
    parser = argparse.ArgumentParser(description="Generate equate include files")
    parser.add_argument("--output-dir", default=None,
                        help="Output directory (default: stdlib/include/)")
    args = parser.parse_args()

    # Find project root
    script_dir = os.path.dirname(os.path.abspath(__file__))
    project_root = os.path.dirname(script_dir)

    if args.output_dir:
        output_dir = args.output_dir
    else:
        output_dir = os.path.join(project_root, "stdlib", "include")

    os.makedirs(output_dir, exist_ok=True)

    # Source files
    # Ledger BLD-02: these resolved against a pre-`apps/` layout, so the
    # generator exited 1 on its first file lookup and had never been run
    # since that move. The four shipped .equ files were therefore stale --
    # `apple2rom.equ` by 28 missing entries and a wrong symbol name.
    luma_path = os.path.join(project_root, "apps", "deasmiigs", "src",
                             "luma_equates.c")
    prodos_path = os.path.join(project_root, "apps", "deasmiigs", "src",
                               "prodos8.c")

    if not os.path.exists(luma_path):
        print(f"ERROR: Cannot find {luma_path}")
        sys.exit(1)
    if not os.path.exists(prodos_path):
        print(f"ERROR: Cannot find {prodos_path}")
        sys.exit(1)

    print(f"Parsing {luma_path}...")
    luma_equates = parse_luma_equates(luma_path)
    print(f"  Found {len(luma_equates)} LUMA equates")

    print(f"Parsing {prodos_path}...")
    rom_entries = parse_rom_entries(prodos_path)
    zp_entries = parse_zp_entries(prodos_path)
    print(f"  Found {len(rom_entries)} ROM entries, {len(zp_entries)} ZP entries")

    print(f"\nGenerating equate files in {output_dir}/")
    generate_apple2_equ(luma_equates, zp_entries, rom_entries, output_dir)
    generate_apple2rom_equ(rom_entries, output_dir)
    generate_prodos_equ(rom_entries, output_dir)
    generate_iigs_equ(luma_equates, output_dir)
    print("\nDone.")


if __name__ == "__main__":
    main()
