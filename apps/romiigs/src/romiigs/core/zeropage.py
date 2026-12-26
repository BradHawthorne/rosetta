"""Apple IIGS Zero Page and Page 3 Equates.

Documents the complete zero page usage ($00-$FF) and page 3 vectors
($300-$3FF) used by the Monitor, Applesoft BASIC, and system firmware.

Source: GSFirmware/Firmware.Equates.aii
"""

from dataclasses import dataclass, field
from enum import Enum, auto
from typing import Optional


class ZPUsage(Enum):
    """How the zero page location is used."""
    VECTOR = auto()        # Jump/call vector
    POINTER = auto()       # Memory pointer
    VARIABLE = auto()      # General variable
    TEMP = auto()          # Temporary storage
    HOOK = auto()          # I/O hook
    REGISTER = auto()      # Saved register
    BUFFER = auto()        # Data buffer


@dataclass
class ZPLocation:
    """Zero page location definition."""
    address: int
    name: str
    description: str
    size: int = 1
    usage: ZPUsage = ZPUsage.VARIABLE
    notes: str = ""
    alternate_name: str = ""  # For overlapping uses


# ============================================================================
# Zero Page Locations ($00-$FF)
# ============================================================================

ZP_LOCATIONS: list[ZPLocation] = [
    # Autostart Vector
    ZPLocation(0x00, "LOC0", "Autostart vector low byte", usage=ZPUsage.VECTOR),
    ZPLocation(0x01, "LOC1", "Autostart vector high byte", usage=ZPUsage.VECTOR),

    # Print Temporary
    ZPLocation(0x06, "PRINTTMP", "Print routine temp (3 bytes)", size=3, usage=ZPUsage.TEMP,
               notes="Saved and restored by print routines"),

    # Text Window Definition
    ZPLocation(0x20, "WNDLFT", "Left edge of text window", usage=ZPUsage.VARIABLE),
    ZPLocation(0x21, "WNDWDTH", "Width of text window", usage=ZPUsage.VARIABLE),
    ZPLocation(0x22, "WNDTOP", "Top of text window", usage=ZPUsage.VARIABLE),
    ZPLocation(0x23, "WNDBTM", "Bottom+1 of text window", usage=ZPUsage.VARIABLE),

    # Cursor Position
    ZPLocation(0x24, "CH", "Cursor horizontal position", usage=ZPUsage.VARIABLE),
    ZPLocation(0x25, "CV", "Cursor vertical position", usage=ZPUsage.VARIABLE),

    # Graphics Base Address
    ZPLocation(0x26, "GBASL", "Lo-res graphics base low", usage=ZPUsage.POINTER),
    ZPLocation(0x27, "GBASH", "Lo-res graphics base high", usage=ZPUsage.POINTER),

    # Text Base Address
    ZPLocation(0x28, "BASL", "Text base address low", usage=ZPUsage.POINTER),
    ZPLocation(0x29, "BASH", "Text base address high", usage=ZPUsage.POINTER),
    ZPLocation(0x2A, "BAS2L", "Temp base for scrolling low", usage=ZPUsage.POINTER),
    ZPLocation(0x2B, "BAS2H", "Temp base for scrolling high", usage=ZPUsage.POINTER),

    # Overlapping Temp Variables
    ZPLocation(0x2C, "H2", "Temp for lo-res graphics", usage=ZPUsage.TEMP, alternate_name="LMNEM"),
    ZPLocation(0x2D, "V2", "Temp for lo-res graphics", usage=ZPUsage.TEMP, alternate_name="RMNEM"),
    ZPLocation(0x2E, "MASK", "Color mask for lo-res", usage=ZPUsage.TEMP, alternate_name="FORMAT"),
    ZPLocation(0x2F, "LENGTH", "Temp for opcode decode", usage=ZPUsage.TEMP),
    ZPLocation(0x30, "COLOR", "Color for lo-res graphics", usage=ZPUsage.VARIABLE),

    # Monitor Mode
    ZPLocation(0x31, "MONMODE", "Monitor operating mode", usage=ZPUsage.VARIABLE),
    ZPLocation(0x32, "INVFLG", "Normal/inverse/flash flag", usage=ZPUsage.VARIABLE,
               notes="$FF=normal, $7F=flash, $3F=inverse"),
    ZPLocation(0x33, "PROMPT", "Prompt character", usage=ZPUsage.VARIABLE),
    ZPLocation(0x34, "YSAV", "Y position in monitor command", usage=ZPUsage.TEMP),
    ZPLocation(0x35, "YSAV1", "Temp for Y register", usage=ZPUsage.TEMP),

    # Character I/O Hooks
    ZPLocation(0x36, "CSWL", "Character output hook low", usage=ZPUsage.HOOK),
    ZPLocation(0x37, "CSWH", "Character output hook high", usage=ZPUsage.HOOK),
    ZPLocation(0x38, "KSWL", "Character input hook low", usage=ZPUsage.HOOK),
    ZPLocation(0x39, "KSWH", "Character input hook high", usage=ZPUsage.HOOK),

    # Program Counter
    ZPLocation(0x3A, "PCL", "Program counter low", usage=ZPUsage.POINTER),
    ZPLocation(0x3B, "PCH", "Program counter high", usage=ZPUsage.POINTER),

    # Monitor Temporaries
    ZPLocation(0x3C, "A1L", "Monitor temp A1 low", usage=ZPUsage.TEMP),
    ZPLocation(0x3D, "A1H", "Monitor temp A1 high", usage=ZPUsage.TEMP),
    ZPLocation(0x3E, "A2L", "Monitor temp A2 low", usage=ZPUsage.TEMP),
    ZPLocation(0x3F, "A2H", "Monitor temp A2 high", usage=ZPUsage.TEMP),
    ZPLocation(0x40, "A3L", "Monitor temp A3 low", usage=ZPUsage.TEMP),
    ZPLocation(0x41, "A3H", "Monitor temp A3 high", usage=ZPUsage.TEMP),
    ZPLocation(0x42, "A4L", "Monitor temp A4 low", usage=ZPUsage.TEMP),
    ZPLocation(0x43, "A4H", "Monitor temp A4 high", usage=ZPUsage.TEMP),
    ZPLocation(0x45, "A5H", "Monitor temp A5 high", usage=ZPUsage.TEMP, alternate_name="ACC",
               notes="Also used for ACC after BRK"),

    # Register Save After BRK
    ZPLocation(0x45, "ACC", "Accumulator after BRK", usage=ZPUsage.REGISTER,
               notes="Overlaps A5H"),
    ZPLocation(0x46, "XREG", "X register after BRK", usage=ZPUsage.REGISTER),
    ZPLocation(0x47, "YREG", "Y register after BRK", usage=ZPUsage.REGISTER),
    ZPLocation(0x48, "STATUS", "P register after BRK", usage=ZPUsage.REGISTER),
    ZPLocation(0x49, "SPNT", "Stack pointer after BRK", usage=ZPUsage.REGISTER),

    # Random Counter
    ZPLocation(0x4E, "RNDL", "Random counter low", usage=ZPUsage.VARIABLE),
    ZPLocation(0x4F, "RNDH", "Random counter high", usage=ZPUsage.VARIABLE),
]


# ============================================================================
# Page 3 Vectors ($300-$3FF)
# ============================================================================

@dataclass
class Page3Vector:
    """Page 3 vector definition."""
    address: int
    name: str
    description: str
    size: int = 2
    notes: str = ""


PAGE3_VECTORS: list[Page3Vector] = [
    Page3Vector(0x3D0, "OSWMSTRT", "QUITMON jumps here", size=3),
    Page3Vector(0x3F0, "BRKV", "BRK instruction vector", size=2),
    Page3Vector(0x3F2, "SOFTEV", "Warm start vector", size=2),
    Page3Vector(0x3F4, "PWREDUP", "Power-up byte", size=1,
                notes="Must = EOR #$A5 of SOFTEV+1"),
    Page3Vector(0x3F5, "AMPERV", "Applesoft & exit vector", size=3),
    Page3Vector(0x3F8, "USRADR", "Applesoft USR function vector", size=3),
    Page3Vector(0x3FB, "NMI", "NMI vector", size=3),
    Page3Vector(0x3FE, "IRQLOC", "Maskable interrupt vector", size=2),
]


# ============================================================================
# Input Buffer
# ============================================================================

INPUT_BUFFER = ZPLocation(
    address=0x200,
    name="IN",
    description="GETLN input buffer",
    size=256,
    usage=ZPUsage.BUFFER,
    notes="Characters terminated by carriage return"
)


# ============================================================================
# Screen Holes (Permanent Storage in Text Screen Memory)
# ============================================================================

@dataclass
class ScreenHole:
    """Screen hole location used for firmware storage."""
    address: int
    name: str
    description: str
    notes: str = ""


SCREEN_HOLES: list[ScreenHole] = [
    ScreenHole(0x478 + 3, "OLDCH", "Last CH used by video firmware"),
    ScreenHole(0x4F8 + 3, "MODE", "Video firmware operating mode"),
    ScreenHole(0x578 + 3, "OURCH", "80-column CH"),
    ScreenHole(0x5F8 + 3, "OURCV", "80-column CV"),
    ScreenHole(0x678 + 3, "CHAR", "Character to print/read"),
    ScreenHole(0x6F8 + 3, "XCOORD", "GOTOXY X-coord (Pascal only)"),
    ScreenHole(0x778 + 3, "TEMP1", "Temp / OLDBASL (Pascal only)", notes="Also called OLDBASL"),
    ScreenHole(0x7F8, "MSLOT", "$Cn where n=slot using $C800"),
    ScreenHole(0x7F8 + 3, "OLDBASH", "Last BASH (Pascal only)"),
]


# ============================================================================
# MODE Byte Bit Definitions
# ============================================================================

class ModeBits:
    """Video firmware MODE byte bit definitions."""

    # BASIC mode bits
    M_6 = 0x40         # Reserved
    M_CTL2 = 0x20      # Don't print control chars (method 2)
    M_4 = 0x10         # Reserved
    M_CTL = 0x08       # Don't print control chars
    M_2 = 0x04         # Reserved
    M_1 = 0x02         # 1200 baud home instead of scroll
    M_MOUSE = 0x01     # Mouse text active

    # Pascal mode bits
    M_PASCAL = 0x80    # Pascal active (vs BASIC)
    M_CURSOR = 0x10    # Cursor always off
    M_GOXY = 0x08      # GOTOXY in progress
    M_VMODE = 0x04     # Inverse video
    M_PAS1_0 = 0x02    # Pascal 1.0 mode

    @classmethod
    def decode_basic(cls, mode: int) -> list[str]:
        """Decode MODE byte in BASIC mode."""
        flags = []
        if mode & cls.M_CTL2:
            flags.append("No ctrl chars (2)")
        if mode & cls.M_CTL:
            flags.append("No ctrl chars")
        if mode & cls.M_1:
            flags.append("1200 baud home")
        if mode & cls.M_MOUSE:
            flags.append("Mouse text")
        return flags if flags else ["Normal"]

    @classmethod
    def decode_pascal(cls, mode: int) -> list[str]:
        """Decode MODE byte in Pascal mode."""
        flags = ["Pascal active"]
        if mode & cls.M_CURSOR:
            flags.append("Cursor off")
        if mode & cls.M_GOXY:
            flags.append("GOTOXY in progress")
        if mode & cls.M_VMODE:
            flags.append("Inverse video")
        if mode & cls.M_PAS1_0:
            flags.append("Pascal 1.0")
        return flags

    @classmethod
    def decode(cls, mode: int) -> list[str]:
        """Decode MODE byte automatically."""
        if mode & cls.M_PASCAL:
            return cls.decode_pascal(mode)
        return cls.decode_basic(mode)


# ============================================================================
# Applesoft Entry Points
# ============================================================================

@dataclass
class ApplesoftEntry:
    """Applesoft BASIC entry point."""
    address: int
    name: str
    description: str


APPLESOFT_ENTRIES: list[ApplesoftEntry] = [
    ApplesoftEntry(0xE000, "BASIC", "BASIC cold entry point"),
    ApplesoftEntry(0xE003, "BASIC2", "BASIC warm entry point"),
    ApplesoftEntry(0xE6F8, "GETBYT", "Get next user-entered byte"),
    ApplesoftEntry(0xDEBE, "CHKCOM", "Parse for comma to continue"),
    ApplesoftEntry(0xF206, "TOOBIG", "Argument too big error"),
    ApplesoftEntry(0xF20C, "ATFNS2", "HLIN fix return point"),
]


# ============================================================================
# Build Lookup Tables
# ============================================================================

ZP_BY_ADDRESS: dict[int, ZPLocation] = {loc.address: loc for loc in ZP_LOCATIONS}
PAGE3_BY_ADDRESS: dict[int, Page3Vector] = {vec.address: vec for vec in PAGE3_VECTORS}
HOLES_BY_ADDRESS: dict[int, ScreenHole] = {hole.address: hole for hole in SCREEN_HOLES}


# ============================================================================
# Public API
# ============================================================================

def get_zp_location(address: int) -> Optional[ZPLocation]:
    """Get zero page location definition.

    Args:
        address: Address ($00-$FF).

    Returns:
        ZPLocation if known, None otherwise.
    """
    return ZP_BY_ADDRESS.get(address)


def get_page3_vector(address: int) -> Optional[Page3Vector]:
    """Get page 3 vector definition.

    Args:
        address: Address ($300-$3FF).

    Returns:
        Page3Vector if known, None otherwise.
    """
    return PAGE3_BY_ADDRESS.get(address)


def get_screen_hole(address: int) -> Optional[ScreenHole]:
    """Get screen hole definition.

    Args:
        address: Address in text screen memory.

    Returns:
        ScreenHole if known, None otherwise.
    """
    return HOLES_BY_ADDRESS.get(address)


def get_symbol_for_address(address: int) -> Optional[str]:
    """Get symbol name for any known address.

    Args:
        address: Any address.

    Returns:
        Symbol name if known, None otherwise.
    """
    # Zero page
    if address < 0x100:
        loc = get_zp_location(address)
        if loc:
            return loc.name

    # Page 3
    if 0x300 <= address < 0x400:
        vec = get_page3_vector(address)
        if vec:
            return vec.name

    # Screen holes
    hole = get_screen_hole(address)
    if hole:
        return hole.name

    # Input buffer
    if 0x200 <= address < 0x300:
        return f"IN+${address - 0x200:02X}"

    return None


def format_zp_usage() -> str:
    """Format all zero page usage as text.

    Returns:
        Formatted string showing all ZP locations.
    """
    lines = ["Zero Page Usage:", "=" * 40]

    current_section = None
    sections = {
        (0x00, 0x02): "Autostart",
        (0x06, 0x09): "Print Temp",
        (0x20, 0x24): "Text Window",
        (0x24, 0x26): "Cursor",
        (0x26, 0x28): "Graphics Base",
        (0x28, 0x2C): "Text Base",
        (0x2C, 0x31): "Temp Variables",
        (0x31, 0x36): "Monitor Mode",
        (0x36, 0x3A): "I/O Hooks",
        (0x3A, 0x3C): "Program Counter",
        (0x3C, 0x4A): "Monitor Temps/Registers",
        (0x4E, 0x50): "Random",
    }

    for loc in sorted(ZP_LOCATIONS, key=lambda x: x.address):
        # Find section
        for (start, end), name in sections.items():
            if start <= loc.address < end:
                if current_section != name:
                    current_section = name
                    lines.append(f"\n{name}:")
                break

        alt = f" ({loc.alternate_name})" if loc.alternate_name else ""
        lines.append(f"  ${loc.address:02X}: {loc.name}{alt} - {loc.description}")

    return "\n".join(lines)
