"""Disassembler accuracy measurement against ground-truth source names.

Operationalizes leg 4 of the closed-loop methodology: the disassembler
autoassigns names heuristically; ground-truth source lets us measure how
close those heuristics come to Apple's actual conventions; misses drive
heuristic tuning.

The critical discipline (see docs/design/DEBUG_ROADMAP.md):
  - The disassembler's output is always heuristic-derived, never a source lookup
  - Ground truth is the TRAINING SIGNAL, not the output
  - Accuracy = matches-to-ground-truth / total-named-symbols
  - Track per-module accuracy over time; should trend up as heuristics
    are tuned

This module does the comparison. Tuning is a manual downstream step
that reads the misses and commits heuristic improvements.

Semantic-match handling (M1a-F1, 2026-04-23):
  The disassembler substitutes hardware-register equates for raw hex
  addresses (e.g. `$C051` → `TXTSET`).  When source uses the hex form and
  the disassembler uses the named equate, a string-only match misses this as both a
  "ground-truth symbol not matched" AND an "extra disassembler symbol" —
  double-counting what's actually a defensible improvement.

  We handle this by loading a hardware-equate mapping
  (name → address) and counting equate-substitution as a SEMANTIC
  MATCH: the disassembler's named symbol maps to an address the
  disassembler would have seen in source, so it's an improvement, not a miss.
"""

from __future__ import annotations

import re
from dataclasses import dataclass, field
from pathlib import Path
from typing import Iterator, Optional


# -----------------------------------------------------------------------------
# Symbol extraction from source / disassembly
# -----------------------------------------------------------------------------

# Label-definition patterns for 65816 assembly (ORCA-M/MPW-compatible syntax):
#   LABEL_NAME        — leftmost column, no preceding whitespace
#   LABEL_NAME EQU ...
#   LABEL_NAME START  (segment start)
#   LABEL_NAME PROC
#   LABEL_NAME:       — colon-terminated label
_LABEL_DEF_RE = re.compile(
    r'^([A-Za-z_@][A-Za-z0-9_@.]*)'   # label name
    r'(?:[ \t]+(?:EQU|DS|DC|START|PROC|FUNC|EXPORT|ENTRY|GLOBAL|=)\b|:|[ \t]*$)',
    re.IGNORECASE | re.MULTILINE,
)

# Reserve / filter list — not user-named symbols, just opcodes/directives
_OPCODES_65816 = frozenset([
    "ADC", "AND", "ASL", "BCC", "BCS", "BEQ", "BIT", "BMI", "BNE", "BPL",
    "BRA", "BRK", "BRL", "BVC", "BVS", "CLC", "CLD", "CLI", "CLV", "CMP",
    "COP", "CPX", "CPY", "DEC", "DEX", "DEY", "EOR", "INC", "INX", "INY",
    "JML", "JMP", "JSL", "JSR", "LDA", "LDX", "LDY", "LSR", "MVN", "MVP",
    "NOP", "ORA", "PEA", "PEI", "PER", "PHA", "PHB", "PHD", "PHK", "PHP",
    "PHX", "PHY", "PLA", "PLB", "PLD", "PLP", "PLX", "PLY", "REP", "ROL",
    "ROR", "RTI", "RTL", "RTS", "SBC", "SEC", "SED", "SEI", "SEP", "STA",
    "STP", "STX", "STY", "STZ", "TAX", "TAY", "TCD", "TCS", "TDC", "TRB",
    "TSB", "TSC", "TSX", "TXA", "TXS", "TXY", "TYA", "TYX", "WAI", "WDM",
    "XBA", "XCE",
    # common pseudo-ops
    "BGE", "BLT", "INA", "DEA", "BRAS",
])

_DIRECTIVES = frozenset([
    "ORG", "ALIGN", "EQU", "SET", "DS", "DB", "DW", "DL", "DA", "DC",
    "HEX", "ASC", "STR", "MACRO", "ENDM", "MEND", "IF", "ELSE", "ENDIF",
    "INCLUDE", "USE", "IMPORT", "EXPORT", "ENTRY", "EXTERN", "GLOBAL",
    "START", "END", "PROC", "ENDP", "FUNC", "SEG", "SEGMENT", "KIND",
    "LONGA", "LONGI", "MX", "PHASE", "DEPHASE", "SCOPE", "ENDSCOPE",
    "TRUE", "FALSE",
])

_RESERVED = _OPCODES_65816 | _DIRECTIVES


def extract_symbols_from_source(source_text: str) -> set[str]:
    """Pull user-defined labels/symbols from assembly source.

    Filters out opcodes and directives so only genuine names remain.
    Returns uppercased names for case-insensitive comparison.
    """
    symbols: set[str] = set()
    for match in _LABEL_DEF_RE.finditer(source_text):
        name = match.group(1).upper()
        # Strip the ORCA-compatible local-label prefix @ if present — those are scope-local
        # and not the interesting symbol space for accuracy comparison
        if name.startswith("@"):
            continue
        if name in _RESERVED:
            continue
        # Filter obvious garbage (bare digits, single letters in some contexts)
        if name.isdigit():
            continue
        symbols.add(name)
    return symbols


def extract_symbols_from_disassembly(disasm_text: str) -> set[str]:
    """Pull auto-generated labels from disassembled output.

    The disassembler emits labels the same way source does (leftmost column) but
    with heuristically-generated names (Handler_1, Serial_Init, etc.).
    Same extraction logic applies.
    """
    return extract_symbols_from_source(disasm_text)


# -----------------------------------------------------------------------------
# Accuracy comparison
# -----------------------------------------------------------------------------

@dataclass
class AccuracyResult:
    """Disassembler accuracy measurement for one module."""
    module_name: str

    ground_truth_count: int = 0          # symbols in original source
    pass1_count: int = 0                  # symbols in Pass 1 output

    exact_matches: list[str] = field(default_factory=list)
    case_only_matches: list[str] = field(default_factory=list)  # differ only in case

    # Semantic matches: the disassembler correctly identified a hardware register
    # / ROM entry / toolbox call via named equate where source used
    # raw hex.  These count as defensible improvements, not misses.
    # Tuples of (equate_name, raw_address_form_in_source).
    semantic_equate_matches: list[tuple[str, str]] = field(default_factory=list)

    pass1_misses: list[str] = field(default_factory=list)       # ground truth not named by the disassembler
    pass1_extras: list[str] = field(default_factory=list)       # the disassembler named that isn't in source

    @property
    def total_matches(self) -> int:
        return (
            len(self.exact_matches)
            + len(self.case_only_matches)
            + len(self.semantic_equate_matches)
        )

    @property
    def accuracy(self) -> float:
        """matches / total ground-truth symbols (0.0 to 1.0).

        Counts exact, case-only, and hardware-equate semantic matches
        equally.  Denominator is ground-truth symbols PLUS source hex
        references the disassembler legitimately substituted named equates for.
        """
        denom = self.ground_truth_count + len(self.semantic_equate_matches)
        if denom == 0:
            return 1.0 if self.pass1_count == 0 else 0.0
        return self.total_matches / denom

    @property
    def pct(self) -> float:
        return self.accuracy * 100.0

    def summary(self) -> str:
        if self.ground_truth_count == 0 and not self.semantic_equate_matches:
            return f"{self.module_name}: no ground-truth symbols"
        sem = len(self.semantic_equate_matches)
        summary_extras = f"{len(self.pass1_extras)} extras"
        if sem:
            summary_extras += f" ({sem} semantic-equate improvements)"
        return (
            f"{self.module_name}: {self.total_matches}/"
            f"{self.ground_truth_count + sem} matches "
            f"({self.pct:.1f}%), {len(self.pass1_misses)} misses, "
            f"{summary_extras}"
        )


def measure_accuracy(
    module_name: str,
    ground_truth_source: str,
    pass1_disassembly: str,
    equate_map: Optional[dict[str, int]] = None,
) -> AccuracyResult:
    """Compare Pass 1 disassembly symbols against ground-truth
    source symbols, return structured result.

    If equate_map is provided (dict of equate-name → address),
    hardware-equate substitutions in Pass 1 are credited as semantic
    matches when the source references the raw address form.
    """
    gt_symbols = extract_symbols_from_source(ground_truth_source)
    p1_symbols = extract_symbols_from_disassembly(pass1_disassembly)

    result = AccuracyResult(
        module_name=module_name,
        ground_truth_count=len(gt_symbols),
        pass1_count=len(p1_symbols),
    )

    # Case-sensitive exact matches
    exact = gt_symbols & p1_symbols
    # Case-insensitive matches that aren't exact
    gt_lower_map = {s.lower(): s for s in gt_symbols - exact}
    p1_lower_map = {s.lower(): s for s in p1_symbols - exact}
    case_only_keys = set(gt_lower_map) & set(p1_lower_map)

    result.exact_matches = sorted(exact)
    result.case_only_matches = sorted(gt_lower_map[k] for k in case_only_keys)

    # Remaining ground-truth names the disassembler missed
    matched_names = set(result.exact_matches) | {
        gt_lower_map[k] for k in case_only_keys
    }
    pass1_misses_set = gt_symbols - matched_names

    # Pass 1 names not in ground truth (could be spurious, could be
    # the disassembler naming things Apple's source didn't explicitly label)
    matched_p1 = set(result.exact_matches) | {
        p1_lower_map[k] for k in case_only_keys
    }
    pass1_extras_set = p1_symbols - matched_p1

    # Semantic-equate detection: if equate_map is provided, find
    # cases where the disassembler used a named equate whose address appears
    # (as raw hex) in the source.  These are improvements, not
    # extras.  Pulled out of the extras set and counted as matches.
    if equate_map:
        # Normalize equate-map keys to uppercase for comparison
        equate_map_upper = {k.upper(): v for k, v in equate_map.items()}
        # Find all raw-hex addresses referenced in source (e.g. "$C051")
        hex_refs = _extract_hex_addresses(ground_truth_source)
        reclassified: list[tuple[str, str]] = []
        for extra in list(pass1_extras_set):
            if extra in equate_map_upper:
                addr = equate_map_upper[extra]
                # Check if source references that address in raw hex
                candidate_hex_forms = {
                    f"${addr:02X}", f"${addr:04X}", f"${addr:06X}",
                }
                matched_form = candidate_hex_forms & hex_refs
                if matched_form:
                    reclassified.append((extra, sorted(matched_form)[0]))
                    pass1_extras_set.discard(extra)
        result.semantic_equate_matches = sorted(reclassified)

    result.pass1_misses = sorted(pass1_misses_set)
    result.pass1_extras = sorted(pass1_extras_set)

    return result


# Raw hex-address pattern: $C051, $FC, $FF0000 — 2/4/6 hex digits.
# Matches both LDA $C051 and .word $C051 contexts.
_HEX_ADDR_RE = re.compile(r'\$([0-9A-Fa-f]{2,6})\b')


def _extract_hex_addresses(text: str) -> set[str]:
    """Pull raw hex-address references from source text.

    Returns normalized form ($HHHH uppercase).  Used for semantic-
    equate matching: if the disassembler substituted `TXTSET` ($C051) and source
    contains `$C051`, that's a match.
    """
    addrs: set[str] = set()
    for m in _HEX_ADDR_RE.finditer(text):
        hex_digits = m.group(1).upper()
        # Normalize: strip leading zeros to compare consistently with
        # candidate forms (length-based).
        # We keep the original length so matches can be size-specific
        # (an $C0 reference shouldn't falsely match $C000 equate).
        addrs.add(f"${hex_digits}")
    return addrs


# Convenience loader for the disassembler's shipped equate set
def load_iigs_equate_map() -> dict[str, int]:
    """Return the canonical Apple IIgs hardware-equate name→address
    map the disassembler uses.

    Sourced from stdlib/include/apple2.equ and iigs.equ — the same
    databases the disassembler's Pass 1 pulls from.  Implemented inline for now
    rather than parsing the .equ files, to keep the comparison tool
    self-contained.  Extend as new equates are catalogued.
    """
    return {
        # Soft switches ($C000-$C07F)
        "KBD":          0xC000,
        "CLRKBD":       0xC010,  "KBDSTRB":      0xC010,
        "RDLCBBK2":     0xC011,
        "RDLCRAM":      0xC012,
        "RDRAMRD":      0xC013,
        "RDRAMWRT":     0xC014,
        "RDCXROM":      0xC015,
        "RDALTZP":      0xC016,
        "RDC3ROM":      0xC017,
        "RD80COL":      0xC018,
        "RDTEXT":       0xC01A,
        "RDMIX":        0xC01B,
        "RDPAGE2":      0xC01C,
        "RDHIRES":      0xC01D,
        "ALTCHARSET":   0xC01E,
        "RD80VID":      0xC01F,
        "MONOCOLOR":    0xC021,
        "TBCOLOR":      0xC022,
        "VGCINT":       0xC023,
        "MOUSEDATA":    0xC024,
        "KEYMODREG":    0xC025,
        "KMSTATUS":     0xC027,
        "NEWVIDEO":     0xC029,
        "LANGSEL":      0xC02B,
        "SLTROMSEL":    0xC02D,
        "VERTCNT":      0xC02E,
        "DISKREG":      0xC031,
        "INTFLAG":      0xC032,  "SCANINT":      0xC032,
        "CLOCKDATA":    0xC033,
        "CLOCKCTL":     0xC034,
        "SHADOW":       0xC035,
        "CYAREG":       0xC036,
        "DMAREG":       0xC037,
        "SCCBREG":      0xC038,
        "SCCAREG":      0xC039,
        "SCCBDATA":     0xC03A,
        "SCCADATA":     0xC03B,
        "SOUNDCTL":     0xC03C,
        "SOUNDDATA":    0xC03D,
        "SOUNDADRL":    0xC03E,
        "SOUNDADRH":    0xC03F,  "SOUNDARDH":    0xC03F,
        "INTEN":        0xC041,
        "INTFLAG2":     0xC046,
        "TXTCLR":       0xC050,
        "TXTSET":       0xC051,
        "MIXCLR":       0xC052,
        "MIXSET":       0xC053,
        "TXTPAGE1":     0xC054,  "PAGE1":        0xC054,
        "TXTPAGE2":     0xC055,  "PAGE2":        0xC055,
        "LORES":        0xC056,
        "HIRES":        0xC057,
        "SETAN0":       0xC058,  "CLRAN0":       0xC059,
        "SETAN1":       0xC05A,  "CLRAN1":       0xC05B,
        "SETAN2":       0xC05C,  "CLRAN2":       0xC05D,
        "DHIRESOFF":    0xC05E,  "DHIRESON":     0xC05F,
        "SW0":          0xC061,
        "SW1":          0xC062,
        "SW2":          0xC063,
        "STATEREG":     0xC068,
        "SET80COL":     0xC00D,  "SETALTCHAR":   0xC00F,
        "SET80VID":     0xC00D,
        "DHIRESSET":    0xC05F,
        "VBLINT":       0xC032,
    }


def load_equate_file(equ_path: str | Path) -> dict[str, int]:
    """Parse a Merlin-compatible .equ file (NAME EQU $HHHH ; comment) into
    a name→address dict.  Silent on parse failures — missing files
    return an empty dict."""
    import re
    result: dict[str, int] = {}
    path = Path(equ_path)
    if not path.is_file():
        return result
    # Accept "NAME EQU $HEX" or "NAME equ $HEX" with any whitespace.
    # Allow trailing ;comment.  Addresses up to 6 hex digits (24-bit).
    pattern = re.compile(
        r"^\s*([A-Za-z_][A-Za-z0-9_]*)\s+[Ee][Qq][Uu]\s+\$([0-9A-Fa-f]{1,6})",
        re.MULTILINE,
    )
    for match in pattern.finditer(path.read_text(encoding="utf-8", errors="replace")):
        name = match.group(1).upper()
        addr = int(match.group(2), 16)
        result.setdefault(name, addr)
    return result


def load_rom_entry_map() -> dict[str, int]:
    """Return name→address map for Apple II ROM entry points (Monitor,
    Applesoft, Integer BASIC), sourced from
    `stdlib/include/apple2rom.equ`.  These are the same symbols the disassembler's
    `--equates --apple2-rom` emits, so a disassembler substitution like
    `JSR COUT` for a source literal `JSR $FDED` counts as a semantic
    match (TUNE-005 residual)."""
    # Walk up from this file to the repo root and into stdlib/include.
    here = Path(__file__).resolve()
    root = here.parent.parent.parent
    return load_equate_file(root / "stdlib" / "include" / "apple2rom.equ")


def load_prodos_mli_map() -> dict[str, int]:
    """Return name→call-code map for ProDOS 8 MLI calls.  Used only if
    the module under test references MLI codes symbolically."""
    here = Path(__file__).resolve()
    root = here.parent.parent.parent
    return load_equate_file(root / "stdlib" / "include" / "prodos.equ")


def load_combined_equate_map() -> dict[str, int]:
    """Aggregate equate map: IIgs hardware + Apple II ROM entries +
    ProDOS MLI.  Later sources do not override earlier definitions
    (hardware wins for same-name collisions)."""
    combined = dict(load_iigs_equate_map())
    for extra in (load_rom_entry_map(), load_prodos_mli_map()):
        for name, addr in extra.items():
            combined.setdefault(name, addr)
    return combined


# -----------------------------------------------------------------------------
# File-driven CLI for CTest integration
# -----------------------------------------------------------------------------

def measure_from_files(
    module_name: str,
    ground_truth_path: str | Path,
    pass1_path: str | Path,
    use_iigs_equates: bool = True,
) -> AccuracyResult:
    """Measure accuracy by reading source + Pass 1 output from disk.

    If use_iigs_equates is True (default), the combined equate map
    (IIgs hardware + Apple II ROM entries + ProDOS MLI) credits
    the disassembler's symbolic substitutions as semantic matches.
    """
    gt = Path(ground_truth_path).read_text(encoding="utf-8", errors="replace")
    p1 = Path(pass1_path).read_text(encoding="utf-8", errors="replace")
    equate_map = load_combined_equate_map() if use_iigs_equates else None
    return measure_accuracy(module_name, gt, p1, equate_map=equate_map)


def format_report(
    result: AccuracyResult,
    max_misses_shown: int = 20,
    max_extras_shown: int = 10,
) -> str:
    lines: list[str] = []
    lines.append(f"=== Disassembler Accuracy: {result.module_name} ===")
    lines.append(result.summary())
    lines.append("")
    lines.append(f"Ground-truth symbols: {result.ground_truth_count}")
    lines.append(f"Pass 1 symbols:       {result.pass1_count}")
    lines.append(f"Exact matches:        {len(result.exact_matches)}")
    lines.append(f"Case-only matches:    {len(result.case_only_matches)}")
    lines.append(f"Semantic-equate matches: {len(result.semantic_equate_matches)}")
    lines.append(f"Disassembler misses:  {len(result.pass1_misses)}")
    lines.append(f"Disassembler extras:  {len(result.pass1_extras)}")
    lines.append(f"Accuracy:             {result.pct:.2f}%")

    if result.semantic_equate_matches:
        lines.append("")
        shown = min(len(result.semantic_equate_matches), 10)
        lines.append(
            f"Hardware-equate substitutions credited as semantic matches (first {shown}):"
        )
        for name, source_form in result.semantic_equate_matches[:shown]:
            lines.append(f"  ~ {name} (source had {source_form})")

    if result.pass1_misses:
        lines.append("")
        shown = min(len(result.pass1_misses), max_misses_shown)
        lines.append(f"Ground-truth names the disassembler missed (first {shown}):")
        for name in result.pass1_misses[:shown]:
            lines.append(f"  - {name}")
        if len(result.pass1_misses) > max_misses_shown:
            lines.append(f"  ... {len(result.pass1_misses) - max_misses_shown} more")

    if result.pass1_extras:
        lines.append("")
        shown = min(len(result.pass1_extras), max_extras_shown)
        lines.append(f"Disassembler-only names not in source (first {shown}):")
        for name in result.pass1_extras[:shown]:
            lines.append(f"  + {name}")
        if len(result.pass1_extras) > max_extras_shown:
            lines.append(f"  ... {len(result.pass1_extras) - max_extras_shown} more")

    return "\n".join(lines)


if __name__ == "__main__":
    import argparse
    ap = argparse.ArgumentParser(description="Disassembler accuracy measurement")
    ap.add_argument("--module", required=True, help="Module name for report")
    ap.add_argument("--ground-truth", required=True,
                    help="Path to original source file")
    ap.add_argument("--pass1", required=True,
                    help="Path to Pass 1 disassembly output")
    ap.add_argument("--threshold", type=float, default=0.0,
                    help="Minimum accuracy required (0.0-1.0); exit nonzero if below")
    args = ap.parse_args()

    result = measure_from_files(args.module, args.ground_truth, args.pass1)
    print(format_report(result))

    if result.accuracy < args.threshold:
        import sys
        print(f"\nFAIL: accuracy {result.pct:.2f}% below threshold {args.threshold * 100:.2f}%")
        sys.exit(1)
