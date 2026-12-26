#!/usr/bin/env python3
"""
generate_file_map.py - Generate complete file location map

Creates a comprehensive map showing:
- Every original source file
- Where its annotation should live
- Which bank it belongs to (for ROM reference)
- Which phase it's in

Output: docs/FILE_LOCATION_MAP.md
"""

import os
from pathlib import Path
from dataclasses import dataclass
from typing import Optional

# Bank mapping based on component
BANK_MAP = {
    # GSToolbox
    'MM': 'FC', 'SANE': 'FC', 'LineEdit': 'FC', 'DialogMgr': 'FC',
    'Scrap': 'FC', 'FontMgr': 'FC', 'Sound': 'FC', 'ADB': 'FC',
    'Scheduler': 'FC', 'ListMgr': 'FC',

    'WindMgr': 'FD', 'MenuMgr': 'FD', 'ControlMgr': 'FD',
    'NoteSynth': 'FD', 'NoteSeq': 'FD', 'TextEdit': 'FD',
    'QDAux': 'FD', 'PrintMgr': 'FD', 'StdFile': 'FD',
    'ACE': 'FD', 'Midi': 'FD', 'MIDISynth': 'FD', 'Animation': 'FD',

    'TL': 'FE', 'tl': 'FE', 'QD': 'FE', 'desk': 'FE',
    'EVENTS': 'FE', 'INTMATH': 'FE', 'TEXT.TOOLS': 'FE',
    'MISC.TOOLS': 'FE', 'common': 'FE',

    # GSFirmware - all Bank FF
    'Serial': 'FF', 'Monitor': 'FF', 'SmartPort': 'FF',
    'AD3.5Driver': 'FF', 'Diagnostics': 'FF', 'Applesoft': 'FF',
    'ATALK': 'FF',
}

# Phase assignment
PHASE_MAP = {
    # Phase 1 - Critical Infrastructure
    ('GSToolbox', 'TL'): 1,
    ('GSToolbox', 'MM'): 1,
    ('GSToolbox', 'common'): 1,
    ('GSFirmware', 'Firmware.Equates.aii'): 1,
    ('GSFirmware', 'Firmware.macros.aii'): 1,

    # Phase 2 - Firmware
    ('GSFirmware', 'Serial'): 2,
    ('GSFirmware', 'Monitor'): 2,
    ('GSFirmware', 'SmartPort'): 2,
    ('GSFirmware', 'AD3.5Driver'): 2,
    ('GSFirmware', 'Diagnostics'): 2,
    ('GSFirmware', 'Applesoft'): 2,
    ('GSFirmware', 'ATALK'): 2,

    # Phase 3 - Bank FE
    ('GSToolbox', 'QD'): 3,
    ('GSToolbox', 'EVENTS'): 3,
    ('GSToolbox', 'desk'): 3,
    ('GSToolbox', 'INTMATH'): 3,
    ('GSToolbox', 'TEXT.TOOLS'): 3,
    ('GSToolbox', 'MISC.TOOLS'): 3,
    ('GSToolbox', 'QDAux'): 3,

    # Phase 4 - Bank FD UI
    ('GSToolbox', 'WindMgr'): 4,
    ('GSToolbox', 'MenuMgr'): 4,
    ('GSToolbox', 'ControlMgr'): 4,
    ('GSToolbox', 'DialogMgr'): 4,
    ('GSToolbox', 'TextEdit'): 4,
    ('GSToolbox', 'NoteSynth'): 4,
    ('GSToolbox', 'NoteSeq'): 4,

    # Phase 5 - Bank FC
    ('GSToolbox', 'Sound'): 5,
    ('GSToolbox', 'FontMgr'): 5,
    ('GSToolbox', 'ADB'): 5,
    ('GSToolbox', 'SANE'): 5,
    ('GSToolbox', 'LineEdit'): 5,
    ('GSToolbox', 'ListMgr'): 5,
    ('GSToolbox', 'Scrap'): 5,
    ('GSToolbox', 'Scheduler'): 5,
    ('GSToolbox', 'StdFile'): 5,
    ('GSToolbox', 'PrintMgr'): 5,

    # Phase 6 - Additional Toolbox
    ('GSToolbox', 'Midi'): 6,
    ('GSToolbox', 'MIDISynth'): 6,
    ('GSToolbox', 'Animation'): 6,
    ('GSToolbox', 'ACE'): 6,
    ('GSToolbox', 'PrinterDrivers'): 6,
    ('GSToolbox', 'Patch'): 6,
    ('GSToolbox', 'Kidding'): 6,
    ('GSToolbox', 'VideoMix'): 6,
    ('GSToolbox', 'AppleTalk'): 6,
    ('GSToolbox', 'MediaCtlTool'): 6,
    ('GSToolbox', 'ToolPatch'): 6,
    ('GSToolbox', 'Sys.Resources'): 6,

    # Phase 7 - GS.OS Core
    ('GS.OS', 'FSTs'): 7,
    ('GS.OS', 'P8'): 7,

    # Phase 8 - GS.OS Drivers
    ('GS.OS', 'Drivers'): 8,
    ('GS.OS', 'NetBoot'): 8,
    ('GS.OS', 'SetupFiles'): 8,
    ('GS.OS', 'SupervisoryDrivers'): 8,

    # Phase 9 - Applications
    ('A.U.G', None): 9,

    # Phase 10 - Misc
    ('Debugger', None): 10,
    ('BASIC.SYSTEM', None): 10,
    ('NuMustang', None): 10,
    ('MountImageGS', None): 10,
    ('ToolBoxMisc', None): 10,
}


@dataclass
class SourceFile:
    """Represents a source file and its documentation locations."""
    original_path: str          # e.g., GSToolbox/MM/mm.asm
    annotation_path: str        # e.g., docs/annotated/GSToolbox/MM/mm.asm.md
    bank: Optional[str]         # e.g., FC, FD, FE, FF, or None
    rom_ref_path: Optional[str] # e.g., docs/rom/bank_fc/memory_manager/
    phase: int                  # 1-10
    line_count: int


def get_phase(component: str, subdir: str) -> int:
    """Determine which phase a file belongs to."""
    # Check specific matches first
    if (component, subdir) in PHASE_MAP:
        return PHASE_MAP[(component, subdir)]

    # Check component-level matches
    if (component, None) in PHASE_MAP:
        return PHASE_MAP[(component, None)]

    # Check if subdir matches any known component
    for (comp, sub), phase in PHASE_MAP.items():
        if sub and subdir and subdir.startswith(sub):
            return phase

    # Default phases by component
    defaults = {
        'GSFirmware': 2,
        'GSToolbox': 6,
        'GS.OS': 8,
        'A.U.G': 9,
    }
    return defaults.get(component, 10)


def get_bank(component: str, subdir: str) -> Optional[str]:
    """Determine which ROM bank a file belongs to."""
    if component == 'GSFirmware':
        return 'FF'

    if component == 'GSToolbox':
        # Check subdir against bank map
        for key, bank in BANK_MAP.items():
            if subdir and subdir.startswith(key):
                return bank
        return None

    return None  # GS.OS, A.U.G, etc. are not ROM-resident


def get_rom_ref_path(bank: Optional[str], subdir: str) -> Optional[str]:
    """Get the ROM reference path for a bank-resident file."""
    if not bank:
        return None

    # Normalize subdir to component name
    component_map = {
        'MM': 'memory_manager',
        'TL': 'tool_locator', 'tl': 'tool_locator',
        'QD': 'quickdraw',
        'EVENTS': 'event_manager',
        'desk': 'desk_manager',
        'INTMATH': 'integer_math',
        'TEXT.TOOLS': 'text_tools',
        'MISC.TOOLS': 'misc_tools',
        'WindMgr': 'window_manager',
        'MenuMgr': 'menu_manager',
        'ControlMgr': 'control_manager',
        'DialogMgr': 'dialog_manager',
        'Sound': 'sound_manager',
        'FontMgr': 'font_manager',
        'ADB': 'adb_manager',
        'SANE': 'sane',
        'LineEdit': 'line_edit',
        'ListMgr': 'list_manager',
        'Scrap': 'scrap_manager',
        'Scheduler': 'scheduler',
        'Serial': 'serial',
        'Monitor': 'monitor',
        'SmartPort': 'smartport',
        'AD3.5Driver': 'ad35_driver',
        'Diagnostics': 'diagnostics',
        'Applesoft': 'applesoft',
    }

    for key, name in component_map.items():
        if subdir and subdir.startswith(key):
            return f"docs/rom/bank_{bank.lower()}/{name}/"

    return f"docs/rom/bank_{bank.lower()}/{subdir.lower().replace('.', '_')}/"


def scan_sources(source_root: Path) -> list[SourceFile]:
    """Scan all source files and build the file list."""
    files = []

    # Capture ALL files for complete coverage
    for source_file in source_root.rglob('*'):
        if source_file.is_file():
            rel_path = source_file.relative_to(source_root)
            parts = rel_path.parts

            if len(parts) < 1:
                continue

            component = parts[0]  # GSToolbox, GSFirmware, etc.
            subdir = parts[1] if len(parts) > 1 else None

            # Count lines
            try:
                with open(source_file, 'r', encoding='utf-8', errors='replace') as f:
                    line_count = sum(1 for _ in f)
            except:
                line_count = 0

            bank = get_bank(component, subdir)
            phase = get_phase(component, subdir)

            sf = SourceFile(
                original_path=str(rel_path),
                annotation_path=f"docs/annotated/{rel_path}.md",
                bank=bank,
                rom_ref_path=get_rom_ref_path(bank, subdir) if subdir else None,
                phase=phase,
                line_count=line_count
            )
            files.append(sf)

    return sorted(files, key=lambda f: (f.phase, f.original_path))


def generate_markdown(files: list[SourceFile]) -> str:
    """Generate the complete file location map."""
    lines = [
        "# Complete File Location Map",
        "",
        "Every source file and where its documentation belongs.",
        "",
        "**Total Files:** " + str(len(files)),
        "",
        "---",
        "",
        "## Organization Overview",
        "",
        "```",
        "ORIGINAL SOURCE (read-only)",
        "docs/source/gsos-source/{Component}/{file}.asm",
        "",
        "       ↓ annotated to",
        "",
        "ANNOTATION (How/Why/History/Diagrams)",
        "docs/annotated/{Component}/{file}.asm.md",
        "",
        "       ↓ summarized in (for ROM-resident files)",
        "",
        "ROM REFERENCE (for romiigs)",
        "docs/rom/bank_{XX}/{component}/FUNCTION_MAP.md",
        "```",
        "",
        "---",
        "",
    ]

    # Group by phase
    current_phase = 0
    phase_names = {
        1: "Critical Infrastructure",
        2: "Bank $FF Firmware",
        3: "Bank $FE Core Tools",
        4: "Bank $FD UI Managers",
        5: "Bank $FC System Managers",
        6: "Additional Toolbox",
        7: "GS.OS Core",
        8: "GS.OS Drivers & Net",
        9: "A.U.G Applications",
        10: "Miscellaneous",
    }

    for f in files:
        if f.phase != current_phase:
            current_phase = f.phase
            phase_count = sum(1 for x in files if x.phase == current_phase)
            phase_lines = sum(x.line_count for x in files if x.phase == current_phase)
            lines.extend([
                f"## Phase {current_phase}: {phase_names.get(current_phase, 'Other')}",
                "",
                f"**Files:** {phase_count} | **Lines:** {phase_lines:,}",
                "",
                "| # | Original Source | Annotation Location | Bank | Lines |",
                "|---|-----------------|---------------------|------|-------|",
            ])

        file_num = sum(1 for x in files if x.phase == current_phase and files.index(x) <= files.index(f))
        bank_str = f"${f.bank}" if f.bank else "-"

        lines.append(
            f"| {current_phase}.{file_num:02d} | `{f.original_path}` | `{f.annotation_path}` | {bank_str} | {f.line_count} |"
        )

    lines.extend([
        "",
        "---",
        "",
        "## ROM Reference Locations",
        "",
        "For ROM-resident files, summaries go here:",
        "",
        "| Bank | Component | ROM Reference Path |",
        "|------|-----------|-------------------|",
    ])

    # Unique ROM ref paths
    rom_refs = {}
    for f in files:
        if f.rom_ref_path and f.bank:
            key = (f.bank, f.rom_ref_path)
            if key not in rom_refs:
                rom_refs[key] = f.rom_ref_path

    for (bank, path), _ in sorted(rom_refs.items()):
        component = path.split('/')[-2] if path.endswith('/') else path.split('/')[-1]
        lines.append(f"| ${bank} | {component} | `{path}` |")

    lines.extend([
        "",
        "---",
        "",
        "## Summary by Phase",
        "",
        "| Phase | Description | Files | Lines | % of Total |",
        "|-------|-------------|-------|-------|------------|",
    ])

    total_files = len(files)
    total_lines = sum(f.line_count for f in files)

    for phase in range(1, 11):
        phase_files = [f for f in files if f.phase == phase]
        count = len(phase_files)
        phase_lines = sum(f.line_count for f in phase_files)
        pct = round(count / total_files * 100) if total_files else 0
        lines.append(
            f"| {phase} | {phase_names.get(phase, 'Other')} | {count} | {phase_lines:,} | {pct}% |"
        )

    lines.append(f"| **Total** | | **{total_files}** | **{total_lines:,}** | **100%** |")

    return "\n".join(lines)


def main():
    project_root = Path(__file__).resolve().parents[2]
    source_root = project_root / "docs" / "source" / "gsos-source"
    output_path = project_root / "docs" / "FILE_LOCATION_MAP.md"

    print("Scanning source files...")
    files = scan_sources(source_root)
    print(f"Found {len(files)} files")

    print("Generating file map...")
    content = generate_markdown(files)

    output_path.write_text(content, encoding='utf-8')
    print(f"Wrote: {output_path}")


if __name__ == '__main__':
    main()
