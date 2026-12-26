#!/usr/bin/env python3
"""
parse_original_source.py - Phase 1 Source Parser

Parses Apple IIGS 6.0.1 original source code files (.aii, .asm) to extract
symbols, entry points, equates, and procedure definitions for JSON ROM
definition enhancement.

This script is part of the plan to bring all JSON ROM definitions to 5/5 quality.
See: docs/internal/DOCUMENTATION_ROADMAP.md

GENERATED REFERENCE DATA (not runtime-loaded)
---------------------------------------------
The JSON files this script writes to ``resources/extracted_symbols/``
(``gsfirmware.json``, ``gstoolbox.json``, ``gs_os.json``; ~6.5MB total) are a
build-time reference artifact used to enrich the ROM definition JSONs.  They are
NOT read by the running romiigs application - no module imports them at runtime.
They are checked in as owner reference data and regenerated with this script.

Input source tree (``--source-dir``) is the Apple IIGS 6.0.1 source under
``docs/source/gsos-source`` at the REPO ROOT.  That tree is optional/uncommitted
(it is excluded from the published repo), so this script fails loud with a clear
"Source directory not found" error when it is absent rather than emitting empty
JSON.

Usage:
    python parse_original_source.py --source-dir <path> --output-dir <path>
    python parse_original_source.py --component GSFirmware
    python parse_original_source.py --file <path/to/file.aii>

Output:
    JSON files in apps/romiigs/resources/extracted_symbols/
"""

import argparse
import json
import os
import re
import sys
from dataclasses import dataclass, field, asdict
from pathlib import Path
from typing import Optional

# Path anchors, computed from this script's own location so the defaults are
# correct regardless of the current working directory.  This file lives at
#   rosetta_v3/apps/romiigs/scripts/parse_original_source.py
#   parents[0]=scripts  [1]=romiigs(app)  [2]=apps  [3]=rosetta_v3 (repo root)
_SCRIPT = Path(__file__).resolve()
_APP_ROOT = _SCRIPT.parents[1]                 # .../apps/romiigs
_REPO_ROOT = _SCRIPT.parents[3]                # .../rosetta_v3
# Input source lives in the repo-root docs tree; output is app-local resources.
_DEFAULT_SOURCE_DIR = _REPO_ROOT / "docs" / "source" / "gsos-source"
_DEFAULT_OUTPUT_DIR = _APP_ROOT / "resources" / "extracted_symbols"


@dataclass
class Symbol:
    """Represents a symbol extracted from source code."""
    name: str
    address: Optional[str] = None  # Hex address like "0xFF0000"
    value: Optional[str] = None     # For equates, the value
    type: str = "label"             # "entry", "proc", "equate", "label", "import"
    exported: bool = False
    line: int = 0
    description: str = ""
    source_file: str = ""


@dataclass
class Segment:
    """Represents a segment/procedure in source code."""
    name: str
    org_address: Optional[str] = None
    segment_name: Optional[str] = None
    symbols: list = field(default_factory=list)
    entries: list = field(default_factory=list)
    imports: list = field(default_factory=list)
    start_line: int = 0
    end_line: int = 0


@dataclass
class SourceFile:
    """Represents a parsed source file."""
    path: str
    component: str = ""
    bank: str = ""
    segments: list = field(default_factory=list)
    equates: list = field(default_factory=list)
    includes: list = field(default_factory=list)
    line_count: int = 0


class SourceParser:
    """Parses MPW/ORCA-M style 65816 assembly source files."""

    # Regex patterns for parsing
    PATTERNS = {
        # EQU directive: LABEL EQU $VALUE or LABEL EQU VALUE
        'equ': re.compile(r'^(\w+)\s+EQU\s+(\$?[\w\d_]+)', re.IGNORECASE),

        # PROC directive: LABEL PROC
        'proc': re.compile(r'^(\w+)\s+PROC\b', re.IGNORECASE),

        # ORG directive: ORG $ADDRESS
        'org': re.compile(r'^\s*ORG\s+(\$[\dA-Fa-f]+)', re.IGNORECASE),

        # ENTRY directive: ENTRY LABEL
        'entry': re.compile(r'^\s*ENTRY\s+(\w+)', re.IGNORECASE),

        # IMPORT directive: IMPORT LABEL
        'import': re.compile(r'^\s*IMPORT\s+(\w+)', re.IGNORECASE),

        # EXPORT directive: EXPORT LABEL
        'export': re.compile(r'^\s*EXPORT\s+(\w+)', re.IGNORECASE),

        # INCLUDE directive: INCLUDE 'path'
        'include': re.compile(r"^\s*INCLUDE\s+['\"]?([^'\"]+)['\"]?", re.IGNORECASE),

        # SEG directive: SEG 'SEGNAME'
        'seg': re.compile(r"^\s*SEG\s+['\"]?([^'\"]+)['\"]?", re.IGNORECASE),

        # ENDP directive
        'endp': re.compile(r'^\s*ENDP\b', re.IGNORECASE),

        # Label with instruction: LABEL JMP/JSR/JSL target
        'label_instr': re.compile(r'^(\w+)\s+(JMP|JSR|JSL|BRA|BRL)\s+(\w+)', re.IGNORECASE),

        # Standalone label: LABEL (at start of line, followed by whitespace or colon)
        'label': re.compile(r'^([A-Za-z_]\w*)\s*:?\s*(?:$|;)'),

        # Data declarations with labels
        'data_label': re.compile(r'^(\w+)\s+(DC|DS|DB|DW|DL|DA)\b', re.IGNORECASE),

        # Comment line (starts with ; or *)
        'comment': re.compile(r'^\s*[;*]'),

        # Blank line
        'blank': re.compile(r'^\s*$'),
    }

    def __init__(self, source_root: Path):
        self.source_root = source_root
        self.current_file: Optional[SourceFile] = None
        self.current_segment: Optional[Segment] = None
        self.current_org: Optional[str] = None
        self.address_offset: int = 0
        self.exported_symbols: set = set()

    def parse_file(self, filepath: Path) -> SourceFile:
        """Parse a single source file and extract symbols."""
        rel_path = filepath.relative_to(self.source_root) if filepath.is_relative_to(self.source_root) else filepath

        self.current_file = SourceFile(
            path=str(rel_path),
            component=self._detect_component(filepath),
            bank=self._detect_bank(filepath)
        )
        self.current_segment = None
        self.current_org = None
        self.address_offset = 0
        self.exported_symbols = set()

        try:
            with open(filepath, 'r', encoding='utf-8', errors='replace') as f:
                lines = f.readlines()
        except Exception as e:
            print(f"Error reading {filepath}: {e}", file=sys.stderr)
            return self.current_file

        self.current_file.line_count = len(lines)

        for line_num, line in enumerate(lines, 1):
            self._parse_line(line, line_num)

        # Close any open segment
        if self.current_segment:
            self.current_segment.end_line = len(lines)
            self.current_file.segments.append(self.current_segment)

        return self.current_file

    def _parse_line(self, line: str, line_num: int) -> None:
        """Parse a single line of source code."""
        # Skip comments and blank lines
        if self.PATTERNS['comment'].match(line) or self.PATTERNS['blank'].match(line):
            return

        # Remove trailing comments
        if ';' in line:
            line = line[:line.index(';')]
        line = line.rstrip()

        # Check for EQU
        match = self.PATTERNS['equ'].match(line)
        if match:
            name, value = match.groups()
            equate = Symbol(
                name=name,
                value=value,
                type="equate",
                line=line_num,
                source_file=self.current_file.path
            )
            self.current_file.equates.append(equate)
            return

        # Check for PROC
        match = self.PATTERNS['proc'].match(line)
        if match:
            # Save previous segment
            if self.current_segment:
                self.current_segment.end_line = line_num - 1
                self.current_file.segments.append(self.current_segment)

            proc_name = match.group(1)
            self.current_segment = Segment(
                name=proc_name,
                start_line=line_num
            )

            # Check for ORG on same line
            org_match = self.PATTERNS['org'].search(line)
            if org_match:
                self.current_org = self._normalize_address(org_match.group(1))
                self.current_segment.org_address = self.current_org
                self.address_offset = 0
            return

        # Check for ORG (standalone)
        match = self.PATTERNS['org'].match(line)
        if match:
            self.current_org = self._normalize_address(match.group(1))
            if self.current_segment:
                self.current_segment.org_address = self.current_org
            self.address_offset = 0
            return

        # Check for SEG
        match = self.PATTERNS['seg'].match(line)
        if match:
            if self.current_segment:
                self.current_segment.segment_name = match.group(1)
            return

        # Check for ENTRY
        match = self.PATTERNS['entry'].match(line)
        if match:
            entry_name = match.group(1)
            symbol = Symbol(
                name=entry_name,
                type="entry",
                exported=True,
                line=line_num,
                source_file=self.current_file.path
            )
            if self.current_segment:
                self.current_segment.entries.append(symbol)
            self.exported_symbols.add(entry_name)
            return

        # Check for IMPORT
        match = self.PATTERNS['import'].match(line)
        if match:
            import_name = match.group(1)
            symbol = Symbol(
                name=import_name,
                type="import",
                line=line_num,
                source_file=self.current_file.path
            )
            if self.current_segment:
                self.current_segment.imports.append(symbol)
            return

        # Check for EXPORT
        match = self.PATTERNS['export'].match(line)
        if match:
            self.exported_symbols.add(match.group(1))
            return

        # Check for INCLUDE
        match = self.PATTERNS['include'].match(line)
        if match:
            self.current_file.includes.append(match.group(1))
            return

        # Check for ENDP
        if self.PATTERNS['endp'].match(line):
            if self.current_segment:
                self.current_segment.end_line = line_num
                self.current_file.segments.append(self.current_segment)
                self.current_segment = None
            return

        # Check for label with instruction (jump table entries)
        match = self.PATTERNS['label_instr'].match(line)
        if match:
            label_name, instr, target = match.groups()
            symbol = Symbol(
                name=label_name,
                address=self._calculate_address(),
                type="label",
                exported=label_name in self.exported_symbols,
                line=line_num,
                description=f"{instr.upper()} {target}",
                source_file=self.current_file.path
            )
            if self.current_segment:
                self.current_segment.symbols.append(symbol)
            return

        # Check for data label
        match = self.PATTERNS['data_label'].match(line)
        if match:
            label_name, directive = match.groups()
            symbol = Symbol(
                name=label_name,
                address=self._calculate_address(),
                type="data",
                exported=label_name in self.exported_symbols,
                line=line_num,
                description=directive.upper(),
                source_file=self.current_file.path
            )
            if self.current_segment:
                self.current_segment.symbols.append(symbol)
            return

    def _normalize_address(self, addr: str) -> str:
        """Convert address to normalized hex format: 0xFFxxxx"""
        addr = addr.replace('$', '').upper()
        # Pad to 6 hex digits if needed
        if len(addr) <= 4:
            addr = addr.zfill(4)
        elif len(addr) <= 6:
            addr = addr.zfill(6)
        return f"0x{addr}"

    def _calculate_address(self) -> Optional[str]:
        """Calculate current address based on ORG and offset."""
        if not self.current_org:
            return None
        # For now, return ORG address - we'd need full assembly to track offsets
        return self.current_org

    def _detect_component(self, filepath: Path) -> str:
        """Detect which component this file belongs to."""
        path_str = str(filepath)
        if 'GSFirmware' in path_str:
            return 'GSFirmware'
        elif 'GSToolbox' in path_str:
            return 'GSToolbox'
        elif 'GS.OS' in path_str:
            return 'GS.OS'
        elif 'A.U.G' in path_str:
            return 'A.U.G'
        return 'Unknown'

    def _detect_bank(self, filepath: Path) -> str:
        """Detect which ROM bank this file targets."""
        path_str = str(filepath).lower()

        # GSFirmware is Bank $FF
        if 'gsfirmware' in path_str:
            return 'FF'

        # GSToolbox bank detection based on directory
        if 'gstoolbox' in path_str:
            # Bank $FE: Tool Locator, QuickDraw, Event Mgr, Int Math, Text Tools
            if any(x in path_str for x in ['tl/', 'qd/', 'events/', 'intmath/', 'texttools/']):
                return 'FE'
            # Bank $FD: Window, Menu, Control, Note Synth/Seq
            if any(x in path_str for x in ['windowmgr/', 'menumgr/', 'controlmgr/', 'notesynth/', 'noteseq/']):
                return 'FD'
            # Bank $FC: Memory Mgr, SANE, LineEdit, Dialog, Scrap, Font, Sound, ADB, Scheduler, List
            if any(x in path_str for x in ['mm/', 'sane/', 'lineedit/', 'dialogmgr/', 'scrap/',
                                            'fontmgr/', 'sound/', 'adb/', 'scheduler/', 'listmgr/']):
                return 'FC'

        return 'Unknown'


class ComponentExtractor:
    """Extracts symbols for entire components and generates JSON output."""

    def __init__(self, source_root: Path, output_dir: Path):
        self.source_root = source_root
        self.output_dir = output_dir
        self.parser = SourceParser(source_root)

    def extract_component(self, component_name: str) -> dict:
        """Extract all symbols from a component directory."""
        component_dir = self.source_root / component_name
        if not component_dir.exists():
            print(f"Component directory not found: {component_dir}", file=sys.stderr)
            return {}

        result = {
            'component': component_name,
            'source_root': str(self.source_root),
            'files': [],
            'summary': {
                'total_files': 0,
                'total_lines': 0,
                'total_procs': 0,
                'total_entries': 0,
                'total_equates': 0,
                'banks': {}
            }
        }

        # Find all source files
        source_files = list(component_dir.rglob('*.aii')) + list(component_dir.rglob('*.asm'))
        result['summary']['total_files'] = len(source_files)

        for filepath in sorted(source_files):
            print(f"Parsing: {filepath.relative_to(self.source_root)}")
            source_file = self.parser.parse_file(filepath)

            file_data = self._serialize_source_file(source_file)
            result['files'].append(file_data)

            # Update summary
            result['summary']['total_lines'] += source_file.line_count
            result['summary']['total_procs'] += len(source_file.segments)
            result['summary']['total_equates'] += len(source_file.equates)

            for seg in source_file.segments:
                result['summary']['total_entries'] += len(seg.entries)

            # Track banks
            if source_file.bank != 'Unknown':
                if source_file.bank not in result['summary']['banks']:
                    result['summary']['banks'][source_file.bank] = {
                        'files': 0, 'procs': 0, 'entries': 0
                    }
                result['summary']['banks'][source_file.bank]['files'] += 1
                result['summary']['banks'][source_file.bank]['procs'] += len(source_file.segments)
                for seg in source_file.segments:
                    result['summary']['banks'][source_file.bank]['entries'] += len(seg.entries)

        return result

    def _serialize_source_file(self, sf: SourceFile) -> dict:
        """Serialize a SourceFile to JSON-compatible dict."""
        return {
            'path': sf.path,
            'component': sf.component,
            'bank': sf.bank,
            'line_count': sf.line_count,
            'includes': sf.includes,
            'segments': [self._serialize_segment(s) for s in sf.segments],
            'equates': [self._serialize_symbol(e) for e in sf.equates]
        }

    def _serialize_segment(self, seg: Segment) -> dict:
        """Serialize a Segment to JSON-compatible dict."""
        return {
            'name': seg.name,
            'org_address': seg.org_address,
            'segment_name': seg.segment_name,
            'start_line': seg.start_line,
            'end_line': seg.end_line,
            'entries': [self._serialize_symbol(e) for e in seg.entries],
            'imports': [self._serialize_symbol(i) for i in seg.imports],
            'symbols': [self._serialize_symbol(s) for s in seg.symbols]
        }

    def _serialize_symbol(self, sym: Symbol) -> dict:
        """Serialize a Symbol to JSON-compatible dict."""
        return {
            'name': sym.name,
            'address': sym.address,
            'value': sym.value,
            'type': sym.type,
            'exported': sym.exported,
            'line': sym.line,
            'description': sym.description if sym.description else None
        }

    def save_output(self, data: dict, filename: str) -> Path:
        """Save extracted data to JSON file."""
        self.output_dir.mkdir(parents=True, exist_ok=True)
        output_path = self.output_dir / filename

        with open(output_path, 'w', encoding='utf-8') as f:
            json.dump(data, f, indent=2)

        return output_path


def main():
    parser = argparse.ArgumentParser(
        description='Parse Apple IIGS 6.0.1 source code and extract symbols',
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog='''
Examples:
  # Extract all GSFirmware symbols
  python parse_original_source.py --component GSFirmware

  # Extract all GSToolbox symbols
  python parse_original_source.py --component GSToolbox

  # Parse a single file
  python parse_original_source.py --file GSFirmware/Serial/Serial.aii

  # Full extraction with custom paths
  python parse_original_source.py --source-dir /path/to/gsos-source --output-dir /path/to/output
'''
    )

    parser.add_argument('--source-dir', type=Path,
                        default=_DEFAULT_SOURCE_DIR,
                        help='Root directory of original source code '
                             '(default: <repo>/docs/source/gsos-source)')
    parser.add_argument('--output-dir', type=Path,
                        default=_DEFAULT_OUTPUT_DIR,
                        help='Output directory for JSON files '
                             '(default: <repo>/apps/romiigs/resources/extracted_symbols)')
    parser.add_argument('--component', type=str, choices=['GSFirmware', 'GSToolbox', 'GS.OS', 'A.U.G', 'all'],
                        help='Component to extract')
    parser.add_argument('--file', type=Path, help='Single file to parse')
    parser.add_argument('--verbose', '-v', action='store_true', help='Verbose output')

    args = parser.parse_args()

    # Validate source directory
    if not args.source_dir.exists():
        print(f"Error: Source directory not found: {args.source_dir}", file=sys.stderr)
        sys.exit(1)

    extractor = ComponentExtractor(args.source_dir, args.output_dir)

    if args.file:
        # Parse single file
        filepath = args.source_dir / args.file if not args.file.is_absolute() else args.file
        source_file = extractor.parser.parse_file(filepath)
        result = extractor._serialize_source_file(source_file)
        print(json.dumps(result, indent=2))

    elif args.component:
        if args.component == 'all':
            components = ['GSFirmware', 'GSToolbox', 'GS.OS', 'A.U.G']
        else:
            components = [args.component]

        for component in components:
            print(f"\n{'='*60}")
            print(f"Extracting: {component}")
            print('='*60)

            result = extractor.extract_component(component)

            if result:
                output_file = f"{component.lower().replace('.', '_')}.json"
                output_path = extractor.save_output(result, output_file)

                print(f"\nSummary for {component}:")
                print(f"  Files parsed: {result['summary']['total_files']}")
                print(f"  Total lines: {result['summary']['total_lines']}")
                print(f"  Procedures: {result['summary']['total_procs']}")
                print(f"  Entry points: {result['summary']['total_entries']}")
                print(f"  Equates: {result['summary']['total_equates']}")

                if result['summary']['banks']:
                    print(f"  Banks detected:")
                    for bank, stats in result['summary']['banks'].items():
                        print(f"    ${bank}: {stats['files']} files, {stats['procs']} procs, {stats['entries']} entries")

                print(f"\nOutput written to: {output_path}")
    else:
        parser.print_help()
        sys.exit(1)


if __name__ == '__main__':
    main()
