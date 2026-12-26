"""Apple IIGS ROM Entry Vectors and Expansion ROM Layout.

Documents:
- Firmware entry points in banks $FE and $FF
- Expansion ROM structure at $F80000
- AppleTalk boot vectors
- Serial/SmartPort entry points
- CPU interrupt vectors

Source: GSFirmware/Firmware.Equates.aii
"""

from dataclasses import dataclass
from enum import Enum, auto
from typing import Optional


class VectorCategory(Enum):
    """Category of ROM vector."""
    FIRMWARE = auto()      # Core firmware entry
    TOOLBOX = auto()       # Toolbox dispatch
    EXPANSION = auto()     # Expansion ROM
    INTERRUPT = auto()     # CPU interrupt
    DRIVER = auto()        # Device driver
    APPLESOFT = auto()     # BASIC interpreter
    DIAGNOSTIC = auto()    # Diagnostics


@dataclass
class ROMVector:
    """ROM entry point or vector definition."""
    address: int
    name: str
    description: str
    category: VectorCategory = VectorCategory.FIRMWARE
    notes: str = ""


# ============================================================================
# Bank $FE System Vectors
# ============================================================================

FE_VECTORS: list[ROMVector] = [
    ROMVector(
        address=0xFE0000,
        name="INITDISMGR",
        description="Initialize DISPATCH handler",
        category=VectorCategory.TOOLBOX,
    ),
    ROMVector(
        address=0xFE0004,
        name="MEMORYPEEKER",
        description="Install memory peeker desk accessory",
        category=VectorCategory.TOOLBOX,
    ),
    ROMVector(
        address=0xFE0008,
        name="TODESKMGR",
        description="Private CDA entry point",
        category=VectorCategory.TOOLBOX,
    ),
    ROMVector(
        address=0xFE000C,
        name="APTALKINIT",
        description="AppleTalk coldstart vector",
        category=VectorCategory.DRIVER,
    ),
    ROMVector(
        address=0xFE0010,
        name="APTALKRESET",
        description="AppleTalk warmstart vector",
        category=VectorCategory.DRIVER,
    ),
    ROMVector(
        address=0xFE0014,
        name="ADBSENDTL",
        description="Send command to keyboard micro",
        category=VectorCategory.FIRMWARE,
    ),
]


# ============================================================================
# Bank $FF Firmware Entry Points
# ============================================================================

FF_VECTORS: list[ROMVector] = [
    # Serial Driver
    ROMVector(
        address=0xFF0000,
        name="SERBASPATCH",
        description="Serial code BASIC patch",
        category=VectorCategory.DRIVER,
    ),
    ROMVector(
        address=0xFF0003,
        name="SERPASPATCH",
        description="Serial code Pascal patch",
        category=VectorCategory.DRIVER,
    ),
    ROMVector(
        address=0xFF0006,
        name="SEREXTPATCH",
        description="Serial code external patch",
        category=VectorCategory.DRIVER,
    ),

    # SmartPort / Protocol Converter
    ROMVector(
        address=0xFF5600,
        name="PROCONINIT",
        description="Protocol converter initialization",
        category=VectorCategory.DRIVER,
    ),

    # Diagnostics
    ROMVector(
        address=0xFF6400,
        name="DIAGS",
        description="Diagnostics start",
        category=VectorCategory.DIAGNOSTIC,
    ),
]


# ============================================================================
# AppleTalk Boot Vectors
# ============================================================================

APPLETALK_VECTORS: list[ROMVector] = [
    ROMVector(
        address=0xC1E0,
        name="BOOTAPTALK1",
        description="Boot AppleTalk from slot 1",
        category=VectorCategory.DRIVER,
        notes="In slot 1 ROM space",
    ),
    ROMVector(
        address=0xC2E0,
        name="BOOTAPTALK2",
        description="Boot AppleTalk from slot 2",
        category=VectorCategory.DRIVER,
        notes="In slot 2 ROM space",
    ),
]


# ============================================================================
# Applesoft BASIC Entry Points
# ============================================================================

APPLESOFT_VECTORS: list[ROMVector] = [
    ROMVector(
        address=0xE000,
        name="BASIC",
        description="BASIC cold entry point",
        category=VectorCategory.APPLESOFT,
    ),
    ROMVector(
        address=0xE003,
        name="BASIC2",
        description="BASIC warm entry point",
        category=VectorCategory.APPLESOFT,
    ),
    ROMVector(
        address=0xE6F8,
        name="GETBYT",
        description="Get next user-entered byte",
        category=VectorCategory.APPLESOFT,
    ),
    ROMVector(
        address=0xDEBE,
        name="CHKCOM",
        description="Parse for comma to continue",
        category=VectorCategory.APPLESOFT,
    ),
    ROMVector(
        address=0xF206,
        name="TOOBIG",
        description="Argument too big error",
        category=VectorCategory.APPLESOFT,
    ),
    ROMVector(
        address=0xF20C,
        name="ATFNS2",
        description="HLIN fix return point",
        category=VectorCategory.APPLESOFT,
    ),
]


# ============================================================================
# CPU Interrupt Vectors (at $FFFFE0-$FFFFFF)
# ============================================================================

CPU_VECTORS_NATIVE: list[ROMVector] = [
    ROMVector(0xFFFFE0, "Reserved", "Reserved (native)", category=VectorCategory.INTERRUPT),
    ROMVector(0xFFFFE2, "Reserved", "Reserved (native)", category=VectorCategory.INTERRUPT),
    ROMVector(0xFFFFE4, "COP_N", "COP vector (native)", category=VectorCategory.INTERRUPT),
    ROMVector(0xFFFFE6, "BRK_N", "BRK vector (native)", category=VectorCategory.INTERRUPT),
    ROMVector(0xFFFFE8, "ABORT_N", "ABORT vector (native)", category=VectorCategory.INTERRUPT),
    ROMVector(0xFFFFEA, "NMI_N", "NMI vector (native)", category=VectorCategory.INTERRUPT),
    ROMVector(0xFFFFEC, "Reserved", "Reserved (native)", category=VectorCategory.INTERRUPT),
    ROMVector(0xFFFFEE, "IRQ_N", "IRQ vector (native)", category=VectorCategory.INTERRUPT),
]

CPU_VECTORS_EMULATION: list[ROMVector] = [
    ROMVector(0xFFFFF0, "Reserved", "Reserved (emulation)", category=VectorCategory.INTERRUPT),
    ROMVector(0xFFFFF2, "Reserved", "Reserved (emulation)", category=VectorCategory.INTERRUPT),
    ROMVector(0xFFFFF4, "COP_E", "COP vector (emulation)", category=VectorCategory.INTERRUPT),
    ROMVector(0xFFFFF6, "Reserved", "Reserved (emulation)", category=VectorCategory.INTERRUPT),
    ROMVector(0xFFFFF8, "ABORT_E", "ABORT vector (emulation)", category=VectorCategory.INTERRUPT),
    ROMVector(0xFFFFFA, "NMI_E", "NMI vector (emulation)", category=VectorCategory.INTERRUPT),
    ROMVector(0xFFFFFC, "RESET", "RESET vector", category=VectorCategory.INTERRUPT),
    ROMVector(0xFFFFFE, "IRQ_E", "IRQ/BRK vector (emulation)", category=VectorCategory.INTERRUPT),
]


# ============================================================================
# Expansion ROM Layout ($F80000)
# ============================================================================

@dataclass
class ExpansionROMLayout:
    """Expansion ROM structure at $F80000."""
    signature_addr: int = 0xF80000
    signature: str = "ROMTOOLS"  # ASCII with MSB set
    signature_length: int = 8

    version_addr: int = 0xF80008
    version_size: int = 2

    pad_start: int = 0xF8000A
    pad_end: int = 0xF8001F

    entry_point: int = 0xF80020

    notes: str = """
    The expansion ROM must have:
    - $F80000-$F80007: ASCII string 'ROMTOOLS' (MSB set to 1)
    - $F80008-$F80009: Version number (16-bit)
    - $F8000A-$F8001F: Pad area (reserved)
    - $F80020: Entry point

    Entry point is called in 16-bit native mode (e=0, m=0, x=0).
    Code installs ROM-based tool extensions and returns with RTL.
    Returns with carry clear on success, version in A register.
    """


EXPANSION_ROM = ExpansionROMLayout()

# Expansion ROM equates
EXROMSTR = 0xF80000    # Expansion ROM string 'ROMTOOLS'
EXROMVER = 0xF80008    # Expansion ROM version
EXROMPAD = 0xF8000A    # Pad area start
EXROMENTRY = 0xF80020  # Expansion ROM entry point


# ============================================================================
# ROM Build Overlay Addresses (from BuildFFROM)
# ============================================================================

@dataclass
class ROMOverlay:
    """Fixed overlay address for ROM building."""
    address: int
    name: str
    description: str
    source_file: str = ""


ROM_OVERLAYS: list[ROMOverlay] = [
    ROMOverlay(0xFF0000, "SERIAL", "Serial driver base", "Serial/serial.asm"),
    ROMOverlay(0xFF1C06, "ATALK", "AppleTalk patch point", "ATALK/ATALK.asm"),
    ROMOverlay(0xFF3400, "AD35", "AD 3.5\" driver (overlay $6000 from $3400)", "AD3.5/AD3.5.asm"),
    ROMOverlay(0xFF5600, "SMARTPORT", "SmartPort driver", "SmartPort/smartport.asm"),
    ROMOverlay(0xFF6400, "DIAG", "Diagnostics", "Diagnostics/DIAG.aii"),
    ROMOverlay(0xFF7600, "MONITOR", "Monitor", "Monitor/*.aii"),
    ROMOverlay(0xFFC000, "SLOT_C0", "Slot 0 ROM space", ""),
    ROMOverlay(0xFFC100, "SLOT_C1", "Slot 1 (Serial port 1)", "Serial/port1.aii"),
    ROMOverlay(0xFFC200, "SLOT_C2", "Slot 2 (Serial port 2)", "Serial/port2.aii"),
    ROMOverlay(0xFFC300, "SLOT_C3", "Slot 3 (80-column)", "Monitor/C3XXCODE.aii"),
    ROMOverlay(0xFFC400, "SLOT_C4", "Slot 4 (Mouse)", "Monitor/C4XXCODE.aii"),
    ROMOverlay(0xFFC500, "SLOT_C5", "Slot 5 (SmartPort)", "SmartPort/C5XXcode.aii"),
    ROMOverlay(0xFFC600, "SLOT_C6", "Slot 6 (Disk II)", "SmartPort/C6XXcode.aii"),
    ROMOverlay(0xFFC700, "SLOT_C7", "Slot 7 (AppleTalk)", "ATALK/PORT7.aii"),
    ROMOverlay(0xFFC800, "VIDEO_FW", "80-column video firmware", "Monitor/SLOT3.C8.CF.aii"),
    ROMOverlay(0xFFD000, "APPLESOFT", "Applesoft BASIC", "Applesoft/applesoft.asm"),
    ROMOverlay(0xFFFFE0, "VECTORS", "CPU interrupt vectors", ""),
]


# ============================================================================
# System Constants
# ============================================================================

# Power-up and version constants
MICROPOWER = 0xA5      # Keyboard micro power-up byte
MICRORAMPPWR = 0x51    # Micro power-up byte location
DECAY = 0x0250         # Decay rate for NEWBELL1 sounds
DURBELL = 0x2000       # Duration of bell sound
TOGPATTERN = 0x8888    # Speaker toggle pattern

# Checksum constant
CHKSMCNST = 0xAAAA     # Battery RAM checksum EOR constant

# ID bytes
GOODF8 = 0x06          # //e ID byte
F8VERSION = 0x06       # F8 ROM version

# Processor status masks
X8 = 0x10              # Index 8-bit mask
M8 = 0x20              # Accumulator 8-bit mask
EXMEMCMD = 0x38        # Extended memory designator mask

# Monitor special locations
GOTOMON = 0xF7         # CLI + JMP MONZ
RETURNFROM = 0xFB      # Return from monitor
RETURNBANK = 0xFF      # Return bank modifier

# Error codes
ERRCODE = 0x0911       # Can't sync with ADB keyuc


# ============================================================================
# Build Lookup Tables
# ============================================================================

ALL_VECTORS = (
    FE_VECTORS +
    FF_VECTORS +
    APPLETALK_VECTORS +
    APPLESOFT_VECTORS +
    CPU_VECTORS_NATIVE +
    CPU_VECTORS_EMULATION
)

VECTORS_BY_ADDRESS: dict[int, ROMVector] = {v.address: v for v in ALL_VECTORS}
OVERLAYS_BY_ADDRESS: dict[int, ROMOverlay] = {o.address: o for o in ROM_OVERLAYS}


# ============================================================================
# Public API
# ============================================================================

def get_vector(address: int) -> Optional[ROMVector]:
    """Get ROM vector by address.

    Args:
        address: Vector address.

    Returns:
        ROMVector if known, None otherwise.
    """
    return VECTORS_BY_ADDRESS.get(address)


def get_overlay(address: int) -> Optional[ROMOverlay]:
    """Get ROM overlay by address.

    Args:
        address: Overlay address.

    Returns:
        ROMOverlay if known, None otherwise.
    """
    return OVERLAYS_BY_ADDRESS.get(address)


def get_vector_name(address: int) -> str:
    """Get vector name or formatted address.

    Args:
        address: Vector address.

    Returns:
        Vector name or "$XXXXXX" format.
    """
    vec = get_vector(address)
    if vec:
        return vec.name
    return f"${address:06X}"


def is_cpu_vector(address: int) -> bool:
    """Check if address is a CPU interrupt vector.

    Args:
        address: Address to check.

    Returns:
        True if CPU vector address.
    """
    return 0xFFFFE0 <= address <= 0xFFFFFF


def get_cpu_vectors() -> list[ROMVector]:
    """Get all CPU interrupt vectors.

    Returns:
        List of native and emulation mode vectors.
    """
    return CPU_VECTORS_NATIVE + CPU_VECTORS_EMULATION


def get_firmware_vectors() -> list[ROMVector]:
    """Get all firmware entry vectors.

    Returns:
        List of Bank $FE and $FF vectors.
    """
    return FE_VECTORS + FF_VECTORS


def validate_expansion_rom(data: bytes, base: int = 0xF80000) -> tuple[bool, str]:
    """Validate expansion ROM structure.

    Args:
        data: ROM data (at least 32 bytes).
        base: Base address of data.

    Returns:
        Tuple of (valid, message).
    """
    if len(data) < 32:
        return False, "Data too short"

    # Check signature (with MSB set)
    sig_bytes = bytes([ord(c) | 0x80 for c in "ROMTOOLS"])
    if data[0:8] != sig_bytes:
        actual = data[0:8].hex()
        return False, f"Invalid signature: {actual}"

    # Get version
    version = data[8] | (data[9] << 8)

    # Check entry point exists (byte at $20 offset)
    if len(data) <= 0x20:
        return False, "Missing entry point"

    return True, f"Valid expansion ROM, version ${version:04X}"
