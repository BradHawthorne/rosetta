"""Soft Switch Reference for AI Annotation Accuracy.

Provides authoritative Apple IIGS I/O register information specifically
formatted for LLM prompt injection, with validation functions to catch
and correct common AI annotation errors.

This module addresses accuracy issues identified in AI annotation testing:
- $C006/$C007 confused with 80COL (actually SETSLOTC3ROM/SETINTCXROM)
- $C036 mislabeled as speaker toggle (actually CYAREG; speaker is $C030)
- $C035 mislabeled as border color (actually SHDWREG; border is $C034)

Source: Apple IIGS Hardware Reference, hw.equ.src (Apple Computer 1985-1993)
"""

import re
from dataclasses import dataclass
from typing import Optional


@dataclass
class SoftSwitchInfo:
    """Information about a soft switch / I/O register."""
    address: int
    name: str
    description: str
    access: str = "R/W"  # "R", "W", "R/W", "STROBE"
    common_errors: list[str] = None  # Common AI misidentifications

    def __post_init__(self):
        if self.common_errors is None:
            self.common_errors = []


# ============================================================================
# AUTHORITATIVE SOFT SWITCH TABLE
# This is the ground truth that AI annotations must not contradict.
# ============================================================================

SOFT_SWITCHES: dict[int, SoftSwitchInfo] = {
    # ----- Keyboard -----
    0xC000: SoftSwitchInfo(
        0xC000, "KBD/CLR80COL",
        "Read: keyboard data | Write: disable 80-column store",
        "R/W",
        ["NOT just keyboard - write disables 80STORE"]
    ),
    0xC001: SoftSwitchInfo(
        0xC001, "SET80COL",
        "Enable 80-column store mode",
        "W"
    ),
    0xC010: SoftSwitchInfo(
        0xC010, "KBDSTRB",
        "Clear keyboard strobe (any access clears bit 7 of $C000)",
        "STROBE"
    ),

    # ----- Memory Bank Switching -----
    0xC002: SoftSwitchInfo(0xC002, "RDMAINRAM", "Read from main 48K RAM", "W"),
    0xC003: SoftSwitchInfo(0xC003, "RDCARDRAM", "Read from auxiliary 48K RAM", "W"),
    0xC004: SoftSwitchInfo(0xC004, "WRMAINRAM", "Write to main 48K RAM", "W"),
    0xC005: SoftSwitchInfo(0xC005, "WRCARDRAM", "Write to auxiliary 48K RAM", "W"),

    # ----- ROM Mapping (COMMONLY CONFUSED) -----
    0xC006: SoftSwitchInfo(
        0xC006, "SETSLOTCXROM",
        "Map SLOT ROM at $C100-$CFFF (external cards)",
        "W",
        ["NOT 80COL!", "NOT 80STORE!", "Maps external slot ROM, not display mode"]
    ),
    0xC007: SoftSwitchInfo(
        0xC007, "SETINTCXROM",
        "Map INTERNAL ROM at $C100-$CFFF",
        "W",
        ["NOT 80COL!", "NOT 80STORE!", "Maps internal ROM, not display mode"]
    ),

    # ----- Zero Page/Stack -----
    0xC008: SoftSwitchInfo(0xC008, "SETSTDZP", "Use main zero page and stack", "W"),
    0xC009: SoftSwitchInfo(0xC009, "SETALTZP", "Use auxiliary zero page and stack", "W"),

    # ----- Slot 3 ROM -----
    0xC00A: SoftSwitchInfo(0xC00A, "SETINTC3ROM", "Enable internal slot 3 ROM", "W"),
    0xC00B: SoftSwitchInfo(0xC00B, "SETSLOTC3ROM", "Enable external slot 3 ROM", "W"),

    # ----- 80-Column Display (THE ACTUAL 80COL SWITCHES) -----
    0xC00C: SoftSwitchInfo(
        0xC00C, "CLR80VID",
        "Disable 80-column display hardware",
        "W",
        ["THIS is 80-column off (not $C006!)"]
    ),
    0xC00D: SoftSwitchInfo(
        0xC00D, "SET80VID",
        "Enable 80-column display hardware",
        "W",
        ["THIS is 80-column on (not $C007!)"]
    ),

    # ----- Character Set -----
    0xC00E: SoftSwitchInfo(0xC00E, "CLRALTCHAR", "Normal character set (flashing UC)", "W"),
    0xC00F: SoftSwitchInfo(0xC00F, "SETALTCHAR", "Alternate character set (MouseText)", "W"),

    # ----- Status Reads -----
    0xC011: SoftSwitchInfo(0xC011, "RDLCBNK2", "Read LC bank 2 status (bit 7)", "R"),
    0xC012: SoftSwitchInfo(0xC012, "RDLCRAM", "Read LC RAM status (bit 7)", "R"),
    0xC013: SoftSwitchInfo(0xC013, "RDRAMRD", "Read aux 48K read status (bit 7)", "R"),
    0xC014: SoftSwitchInfo(0xC014, "RDRAMWRT", "Read aux 48K write status (bit 7)", "R"),
    0xC015: SoftSwitchInfo(0xC015, "RDCXROM", "Read internal ROM status (bit 7)", "R"),
    0xC016: SoftSwitchInfo(0xC016, "RDALTZP", "Read alt zero page status (bit 7)", "R"),
    0xC017: SoftSwitchInfo(0xC017, "RDC3ROM", "Read slot 3 ROM status (bit 7)", "R"),
    0xC018: SoftSwitchInfo(0xC018, "RD80COL", "Read 80-column store status (bit 7)", "R"),
    0xC019: SoftSwitchInfo(0xC019, "RDVBLBAR", "Read VBL status (bit 7: 1=VBL active)", "R"),
    0xC01A: SoftSwitchInfo(0xC01A, "RDTEXT", "Read text mode status (bit 7)", "R"),
    0xC01B: SoftSwitchInfo(0xC01B, "RDMIXED", "Read mixed mode status (bit 7)", "R"),
    0xC01C: SoftSwitchInfo(0xC01C, "RDPAGE2", "Read page 2 status (bit 7)", "R"),
    0xC01D: SoftSwitchInfo(0xC01D, "RDHIRES", "Read hi-res status (bit 7)", "R"),
    0xC01E: SoftSwitchInfo(0xC01E, "RDALTCHAR", "Read alt char set status (bit 7)", "R"),
    0xC01F: SoftSwitchInfo(0xC01F, "RD80VID", "Read 80-column hardware status (bit 7)", "R"),

    # ----- IIGS-Specific Video -----
    0xC021: SoftSwitchInfo(0xC021, "MONOCOLOR", "Monochrome/color select (bit 7)", "R/W"),
    0xC022: SoftSwitchInfo(0xC022, "TBCOLOR", "Text foreground/background colors", "R/W"),
    0xC023: SoftSwitchInfo(0xC023, "VGCINT", "VGC interrupt control/status", "R/W"),

    # ----- ADB/Keyboard (IIGS) -----
    0xC024: SoftSwitchInfo(0xC024, "MOUSEDATA", "Mouse X or Y delta data", "R"),
    0xC025: SoftSwitchInfo(0xC025, "KEYMODREG", "Keyboard modifier flags", "R"),
    0xC026: SoftSwitchInfo(0xC026, "DATAREG", "ADB data register", "R/W"),
    0xC027: SoftSwitchInfo(0xC027, "KMSTATUS", "Keyboard/mouse status", "R/W"),

    # ----- Video Mode -----
    0xC028: SoftSwitchInfo(0xC028, "ROMBANK", "ROM bank select toggle", "STROBE"),
    0xC029: SoftSwitchInfo(
        0xC029, "NEWVIDEO",
        "IIGS video mode: SHR enable, linearize bank E1",
        "R/W",
        ["NOT cassette!", "Controls super hi-res and bank E1 linearization"]
    ),

    # ----- Language/Region -----
    0xC02B: SoftSwitchInfo(0xC02B, "LANGSEL", "Language/keyboard layout select", "R/W"),
    0xC02C: SoftSwitchInfo(0xC02C, "CHARROM", "Character ROM address (test mode)", "R"),
    0xC02D: SoftSwitchInfo(0xC02D, "SLTROMSEL", "Slot ROM select bits", "R/W"),
    0xC02E: SoftSwitchInfo(0xC02E, "VERTCNT", "Vertical video counter", "R"),
    0xC02F: SoftSwitchInfo(0xC02F, "HORIZCNT", "Horizontal video counter", "R"),

    # ----- Speaker (THE ACTUAL SPEAKER) -----
    0xC030: SoftSwitchInfo(
        0xC030, "SPKR",
        "Speaker click toggle (any access clicks speaker)",
        "STROBE",
        ["THIS is the speaker toggle!", "NOT $C036!"]
    ),

    # ----- Disk Control -----
    0xC031: SoftSwitchInfo(0xC031, "DISKREG", "3.5\" disk head select and enable", "R/W"),
    0xC032: SoftSwitchInfo(0xC032, "SCANINT", "Scan line interrupt control", "W"),
    0xC033: SoftSwitchInfo(0xC033, "CLOCKDATA", "Clock chip data register", "R/W"),

    # ----- Border Color / Clock Control (COMMONLY CONFUSED) -----
    0xC034: SoftSwitchInfo(
        0xC034, "BORDERCOLOR/CLOCKCTL",
        "Bits 0-3: border color | Bits 5-7: clock chip control",
        "R/W",
        ["THIS is border color (bits 0-3)!", "NOT $C035!"]
    ),

    # ----- Shadow Register (COMMONLY CONFUSED) -----
    0xC035: SoftSwitchInfo(
        0xC035, "SHADOW",
        "Shadow register - controls RAM shadowing to bank E1",
        "R/W",
        ["NOT border color! (border is $C034)",
         "Controls which pages are shadowed to bank $E1 video memory"]
    ),

    # ----- Speed/Config Register (COMMONLY CONFUSED) -----
    0xC036: SoftSwitchInfo(
        0xC036, "CYAREG",
        "Speed control (bit 7) and slot motor detect (bits 0-3)",
        "R/W",
        ["NOT speaker toggle! (speaker is $C030)",
         "NOT 80COL!", "Bit 7: 0=1MHz, 1=2.8MHz"]
    ),

    # ----- DMA -----
    0xC037: SoftSwitchInfo(0xC037, "DMAREG", "DMA bank address", "R/W"),

    # ----- SCC (Serial) -----
    0xC038: SoftSwitchInfo(0xC038, "SCCBREG", "SCC channel B command", "R/W"),
    0xC039: SoftSwitchInfo(0xC039, "SCCAREG", "SCC channel A command", "R/W"),
    0xC03A: SoftSwitchInfo(0xC03A, "SCCBDATA", "SCC channel B data", "R/W"),
    0xC03B: SoftSwitchInfo(0xC03B, "SCCADATA", "SCC channel A data", "R/W"),

    # ----- Sound (DOC/Ensoniq) -----
    0xC03C: SoftSwitchInfo(0xC03C, "SOUNDCTL", "DOC sound data register", "R/W"),
    0xC03D: SoftSwitchInfo(0xC03D, "SOUNDADRLO", "DOC address low byte", "R/W"),
    0xC03E: SoftSwitchInfo(0xC03E, "SOUNDADRHI", "DOC address high byte", "R/W"),
    0xC03F: SoftSwitchInfo(0xC03F, "SOUNDSTAT", "DOC control/status", "R/W"),

    # ----- Mega II Interrupt -----
    0xC041: SoftSwitchInfo(0xC041, "INTEN", "Mega II interrupt enables", "R/W"),
    0xC046: SoftSwitchInfo(0xC046, "INTFLAG", "Interrupt flag register", "R"),
    0xC047: SoftSwitchInfo(0xC047, "CLRVBLINT", "Clear VBL interrupt", "STROBE"),

    # ----- Graphics Mode Switches -----
    0xC050: SoftSwitchInfo(
        0xC050, "TXTCLR",
        "Enable GRAPHICS mode (clear text)",
        "STROBE",
        ["NOT 80STORE!", "Switches from text to graphics"]
    ),
    0xC051: SoftSwitchInfo(
        0xC051, "TXTSET",
        "Enable TEXT mode (set text)",
        "STROBE"
    ),
    0xC052: SoftSwitchInfo(0xC052, "MIXCLR", "Full-screen mode (no text window)", "STROBE"),
    0xC053: SoftSwitchInfo(0xC053, "MIXSET", "Mixed mode (4 lines text at bottom)", "STROBE"),
    0xC054: SoftSwitchInfo(0xC054, "TXTPAGE1", "Display page 1", "STROBE"),
    0xC055: SoftSwitchInfo(0xC055, "TXTPAGE2", "Display page 2", "STROBE"),
    0xC056: SoftSwitchInfo(
        0xC056, "LORES",
        "Enable lo-res graphics (when graphics mode active)",
        "STROBE"
    ),
    0xC057: SoftSwitchInfo(
        0xC057, "HIRES",
        "Enable hi-res graphics (when graphics mode active)",
        "STROBE"
    ),

    # ----- Annunciators -----
    0xC058: SoftSwitchInfo(0xC058, "CLRAN0", "Clear annunciator 0", "STROBE"),
    0xC059: SoftSwitchInfo(0xC059, "SETAN0", "Set annunciator 0", "STROBE"),
    0xC05A: SoftSwitchInfo(0xC05A, "CLRAN1", "Clear annunciator 1", "STROBE"),
    0xC05B: SoftSwitchInfo(0xC05B, "SETAN1", "Set annunciator 1", "STROBE"),
    0xC05C: SoftSwitchInfo(0xC05C, "CLRAN2", "Clear annunciator 2", "STROBE"),
    0xC05D: SoftSwitchInfo(0xC05D, "SETAN2", "Set annunciator 2", "STROBE"),
    0xC05E: SoftSwitchInfo(0xC05E, "CLRAN3", "Clear annunciator 3 / enable DHGR", "STROBE"),
    0xC05F: SoftSwitchInfo(0xC05F, "SETAN3", "Set annunciator 3 / disable DHGR", "STROBE"),

    # ----- Buttons and Paddles -----
    0xC060: SoftSwitchInfo(0xC060, "TAPEIN", "Cassette/switch 3 input", "R"),
    0xC061: SoftSwitchInfo(0xC061, "BUTN0", "Open Apple / Joystick button 0", "R"),
    0xC062: SoftSwitchInfo(0xC062, "BUTN1", "Closed Apple / Joystick button 1", "R"),
    0xC063: SoftSwitchInfo(0xC063, "BUTN2", "Joystick button 2", "R"),
    0xC064: SoftSwitchInfo(0xC064, "PADDL0", "Paddle 0 / Joystick X", "R"),
    0xC065: SoftSwitchInfo(0xC065, "PADDL1", "Paddle 1 / Joystick Y", "R"),
    0xC066: SoftSwitchInfo(0xC066, "PADDL2", "Paddle 2", "R"),
    0xC067: SoftSwitchInfo(0xC067, "PADDL3", "Paddle 3", "R"),

    # ----- State Register -----
    0xC068: SoftSwitchInfo(
        0xC068, "STATEREG",
        "State register - memory mapping control (IIGS)",
        "R/W",
        ["NOT paddle trigger!", "Controls ALTZP, PAGE2, RAMRD, RAMWRT, RDROM, LCBANK2"]
    ),

    # ----- Test Mode -----
    0xC06D: SoftSwitchInfo(0xC06D, "TESTREG", "Test mode register", "R/W"),
    0xC06E: SoftSwitchInfo(0xC06E, "CLRTM", "Clear test mode", "STROBE"),
    0xC06F: SoftSwitchInfo(0xC06F, "ENTM", "Enable test mode", "STROBE"),

    # ----- Paddle Trigger -----
    0xC070: SoftSwitchInfo(0xC070, "PTRIG", "Trigger paddle timers", "STROBE"),

    # ----- Language Card -----
    0xC080: SoftSwitchInfo(0xC080, "LCBANK2_RDRAM", "LC bank 2, read RAM", "STROBE"),
    0xC081: SoftSwitchInfo(0xC081, "LCBANK2_ROMIN", "LC bank 2, read ROM (2x for write)", "STROBE"),
    0xC082: SoftSwitchInfo(0xC082, "LCBANK2_ROMIN2", "LC bank 2, read ROM", "STROBE"),
    0xC083: SoftSwitchInfo(0xC083, "LCBANK2_RDWR", "LC bank 2, read/write RAM (2x)", "STROBE"),
    0xC088: SoftSwitchInfo(0xC088, "LCBANK1_RDRAM", "LC bank 1, read RAM", "STROBE"),
    0xC089: SoftSwitchInfo(0xC089, "LCBANK1_ROMIN", "LC bank 1, read ROM (2x for write)", "STROBE"),
    0xC08A: SoftSwitchInfo(0xC08A, "LCBANK1_ROMIN2", "LC bank 1, read ROM", "STROBE"),
    0xC08B: SoftSwitchInfo(0xC08B, "LCBANK1_RDWR", "LC bank 1, read/write RAM (2x)", "STROBE"),
}


# ============================================================================
# COMMON AI ERROR PATTERNS
# These patterns are frequently produced by LLMs and should be flagged/corrected.
# ============================================================================

COMMON_AI_ERRORS = {
    # Pattern: (incorrect_phrase, correct_info)
    # Note: $ must be escaped as \$ in regex patterns
    r"\$C006.*80.?col": (
        "$C006 is SETSLOTCXROM (slot ROM mapping), NOT 80-column",
        "Use $C00C/CLR80VID or $C00D/SET80VID for 80-column control"
    ),
    r"\$C007.*80.?col": (
        "$C007 is SETINTCXROM (internal ROM mapping), NOT 80-column",
        "Use $C00C/CLR80VID or $C00D/SET80VID for 80-column control"
    ),
    r"\$C036.*speak": (
        "$C036 is CYAREG (speed/config), NOT speaker",
        "Speaker toggle is $C030/SPKR"
    ),
    r"\$C035.*border": (
        "$C035 is SHADOW (RAM shadowing), NOT border color",
        "Border color is $C034 bits 0-3"
    ),
    r"\$C029.*cassette": (
        "$C029 is NEWVIDEO (SHR mode), NOT cassette",
        "Cassette input is $C060/TAPEIN"
    ),
    r"\$C050.*80.?store": (
        "$C050 is TXTCLR (graphics mode), NOT 80STORE",
        "80STORE is controlled by $C000 write / $C001"
    ),
    r"\$C068.*paddle": (
        "$C068 is STATEREG (memory mapping), NOT paddle",
        "Paddle trigger is $C070/PTRIG"
    ),
}


# ============================================================================
# PUBLIC API
# ============================================================================

def get_soft_switch(address: int) -> Optional[SoftSwitchInfo]:
    """Get soft switch info for an address.

    Args:
        address: I/O address (e.g., 0xC036).

    Returns:
        SoftSwitchInfo if known, None otherwise.
    """
    # Handle both $C0xx and $00C0xx forms
    normalized = address & 0xFFFF
    if normalized >= 0xC000 and normalized <= 0xC0FF:
        return SOFT_SWITCHES.get(normalized)
    return None


def get_soft_switch_name(address: int) -> str:
    """Get the canonical name for a soft switch.

    Args:
        address: I/O address.

    Returns:
        Register name or "$XXXX" if unknown.
    """
    info = get_soft_switch(address)
    if info:
        return info.name
    return f"${address:04X}"


def validate_io_references(annotations: dict[int, str]) -> dict[int, tuple[str, str]]:
    """Post-process AI annotations to detect common I/O register errors.

    Args:
        annotations: Dict mapping instruction address -> comment text.

    Returns:
        Dict mapping address -> (issue_description, suggested_correction).
    """
    issues = {}

    # Pattern to find I/O register references like $C036, $C000, etc.
    io_pattern = re.compile(r'\$C0([0-9A-Fa-f]{2})\b')

    for addr, comment in annotations.items():
        comment_lower = comment.lower()

        # Check for known error patterns
        for error_pattern, (issue, correction) in COMMON_AI_ERRORS.items():
            if re.search(error_pattern, comment, re.IGNORECASE):
                issues[addr] = (issue, correction)
                break

        # Check for I/O references that contradict known facts
        io_refs = io_pattern.findall(comment)
        for ref in io_refs:
            io_addr = 0xC000 + int(ref, 16)
            info = get_soft_switch(io_addr)
            if info and info.common_errors:
                # Check if comment contradicts known function
                for error_hint in info.common_errors:
                    # Check if comment contains text that the error hint says is wrong
                    if "NOT" in error_hint:
                        # Extract what shouldn't be there
                        wrong_terms = re.findall(r"NOT (\w+)", error_hint, re.IGNORECASE)
                        for term in wrong_terms:
                            if term.lower() in comment_lower:
                                issues[addr] = (
                                    f"${io_addr:04X} ({info.name}): {error_hint}",
                                    info.description
                                )
                                break

    return issues


def correct_io_annotation(comment: str, io_addr: int) -> str:
    """Attempt to correct a misidentified I/O register annotation.

    Args:
        comment: Original comment text.
        io_addr: The I/O address being referenced.

    Returns:
        Corrected comment, or original if no correction needed.
    """
    info = get_soft_switch(io_addr)
    if not info:
        return comment

    # Check common error patterns and fix them
    corrected = comment

    # Fix wrong register names - only replace once
    wrong_names = {
        0xC006: [r"\b80.?col(?:umn)?\b", r"\b80.?store\b"],
        0xC007: [r"\b80.?col(?:umn)?\b", r"\b80.?store\b"],
        0xC035: [r"\bborder(?:\s+color)?\b"],
        0xC036: [r"\bspeak(?:er)?\b", r"\bclick\b"],
        0xC050: [r"\b80.?store\b"],
        0xC068: [r"\bpaddle\b", r"\bgame\s*port\b"],
    }

    if io_addr in wrong_names:
        replacement_made = False
        for pattern in wrong_names[io_addr]:
            if not replacement_made and re.search(pattern, corrected, re.IGNORECASE):
                # Replace the wrong description with the correct register name
                # Only do one replacement to avoid duplication
                corrected = re.sub(
                    pattern,
                    info.name,
                    corrected,
                    count=1,  # Only replace first occurrence
                    flags=re.IGNORECASE
                )
                replacement_made = True

    return corrected


def build_prompt_reference() -> str:
    """Build a complete soft switch reference table for LLM prompts.

    This generates the reference table that should be included in the
    system prompt to prevent common AI errors.

    Returns:
        Formatted markdown reference table.
    """
    lines = [
        "## Critical: Apple IIGS I/O Register Reference",
        "",
        "ALWAYS use these EXACT register names and functions. Common AI errors are noted.",
        "",
        "### COMMONLY CONFUSED REGISTERS",
        "",
        "| Address | Name | Function | COMMON ERRORS |",
        "|---------|------|----------|---------------|",
    ]

    # Add commonly confused registers first
    confused = [0xC006, 0xC007, 0xC00C, 0xC00D, 0xC030, 0xC034, 0xC035, 0xC036, 0xC050, 0xC068]
    for addr in confused:
        info = SOFT_SWITCHES.get(addr)
        if info:
            errors = "; ".join(info.common_errors) if info.common_errors else "-"
            lines.append(f"| ${addr:04X} | {info.name} | {info.description} | {errors} |")

    lines.extend([
        "",
        "### KEYBOARD AND MEMORY SWITCHES",
        "",
        "| Address | Name | Function |",
        "|---------|------|----------|",
    ])

    # Keyboard and memory
    for addr in range(0xC000, 0xC020):
        if addr in confused:
            continue
        info = SOFT_SWITCHES.get(addr)
        if info:
            lines.append(f"| ${addr:04X} | {info.name} | {info.description} |")

    lines.extend([
        "",
        "### VIDEO AND GRAPHICS SWITCHES",
        "",
        "| Address | Name | Function |",
        "|---------|------|----------|",
    ])

    # Video registers
    video_addrs = [0xC021, 0xC022, 0xC023, 0xC029] + list(range(0xC050, 0xC060))
    for addr in video_addrs:
        if addr in confused:
            continue
        info = SOFT_SWITCHES.get(addr)
        if info:
            lines.append(f"| ${addr:04X} | {info.name} | {info.description} |")

    lines.extend([
        "",
        "### SOUND AND SERIAL",
        "",
        "| Address | Name | Function |",
        "|---------|------|----------|",
    ])

    # Sound and serial
    for addr in range(0xC038, 0xC040):
        info = SOFT_SWITCHES.get(addr)
        if info:
            lines.append(f"| ${addr:04X} | {info.name} | {info.description} |")

    lines.extend([
        "",
        "### LANGUAGE CARD",
        "",
        "| Address | Name | Function |",
        "|---------|------|----------|",
    ])

    # Language card
    for addr in [0xC080, 0xC081, 0xC082, 0xC083, 0xC088, 0xC089, 0xC08A, 0xC08B]:
        info = SOFT_SWITCHES.get(addr)
        if info:
            lines.append(f"| ${addr:04X} | {info.name} | {info.description} |")

    return "\n".join(lines)


def calculate_io_confidence(comment: str, io_addr: int) -> float:
    """Calculate confidence score for an I/O register annotation.

    Lower confidence for annotations that:
    - Reference soft switches without using correct name
    - Use generic descriptions like "hardware register"
    - Contradict known register functions

    Args:
        comment: The annotation text.
        io_addr: The I/O address being referenced.

    Returns:
        Confidence multiplier (0.0 to 1.0).
    """
    confidence = 1.0
    info = get_soft_switch(io_addr)

    if not info:
        # Unknown register - moderate confidence
        return 0.7

    comment_lower = comment.lower()
    name_lower = info.name.lower()

    # Check if correct name is used
    if name_lower not in comment_lower:
        # Partial name match?
        name_parts = name_lower.split("/")
        if not any(part in comment_lower for part in name_parts):
            confidence *= 0.8

    # Check for generic descriptions (low value annotations)
    generic_phrases = [
        "hardware register",
        "i/o register",
        "soft switch",
        "unknown",
        "some register",
    ]
    for phrase in generic_phrases:
        if phrase in comment_lower:
            confidence *= 0.7
            break

    # Check for known error patterns
    for error_pattern in COMMON_AI_ERRORS.keys():
        if re.search(error_pattern, comment, re.IGNORECASE):
            confidence *= 0.3  # Severe penalty for known errors
            break

    # Check if common errors are present
    if info.common_errors:
        for error_hint in info.common_errors:
            if "NOT" in error_hint:
                wrong_terms = re.findall(r"NOT (\w+)", error_hint, re.IGNORECASE)
                for term in wrong_terms:
                    if term.lower() in comment_lower:
                        confidence *= 0.4  # Severe penalty
                        break

    return max(0.1, confidence)  # Never go below 0.1


def detect_likely_data(opcodes: list[int]) -> bool:
    """Heuristic to detect when "code" is actually data.

    Args:
        opcodes: List of opcode bytes from disassembly.

    Returns:
        True if the bytes are likely data, not code.
    """
    if not opcodes:
        return False

    total = len(opcodes)
    if total < 4:
        return False

    # Count suspicious opcodes
    brk_count = opcodes.count(0x00)  # BRK
    cop_count = opcodes.count(0x02)  # COP
    wdm_count = opcodes.count(0x42)  # WDM

    # High density of these = likely data
    suspicious = brk_count + cop_count + wdm_count
    if suspicious / total > 0.2:
        return True

    # Check for patterns suggesting string data
    # High ASCII or printable characters
    printable = sum(1 for b in opcodes if 0x20 <= b <= 0x7E)
    if printable / total > 0.7:
        return True

    # Check for repeated patterns (likely table data)
    if total >= 8:
        # Check for 2-byte or 4-byte patterns
        for stride in [2, 4]:
            matches = 0
            for i in range(0, total - stride * 2, stride):
                if opcodes[i:i+stride] == opcodes[i+stride:i+stride*2]:
                    matches += 1
            if matches >= 3:
                return True

    return False
