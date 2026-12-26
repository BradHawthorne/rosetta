"""Apple IIGS Battery RAM Buffer Layout.

Documents the complete 256-byte battery RAM buffer at $E102C0
which contains user preferences set via the Control Panel.

The buffer is checksummed and verified on boot. Invalid checksums
cause a reset to default values.

Source: GSFirmware/Firmware.Equates.aii
"""

from dataclasses import dataclass, field
from enum import IntEnum
from typing import Optional


class BRAMOffset(IntEnum):
    """Offsets within the battery RAM buffer ($E102C0 base)."""
    # Port 1 Settings (12 bytes)
    USERPORT1 = 0x00       # Device connected (0=printer)
    PORT1_LINELEN = 0x01   # Line length
    PORT1_DELLF = 0x02     # Delete first LF after CR
    PORT1_ADDLF = 0x03     # Add LF after CR
    PORT1_ECHO = 0x04      # Echo
    PORT1_BUFFER = 0x05    # Buffering
    PORT1_BAUD = 0x06      # Baud rate
    PORT1_DATABITS = 0x07  # Data/stop bits
    PORT1_PARITY = 0x08    # Parity
    PORT1_DCD = 0x09       # DCD handshake
    PORT1_DSR = 0x0A       # DSR handshake
    PORT1_XON = 0x0B       # XON/XOFF handshake

    # Port 2 Settings (12 bytes)
    USERPORT2 = 0x0C       # Device connected (0=modem)
    PORT2_LINELEN = 0x0D   # Line length
    PORT2_DELLF = 0x0E     # Delete first LF after CR
    PORT2_ADDLF = 0x0F     # Add LF after CR
    PORT2_ECHO = 0x10      # Echo
    PORT2_BUFFER = 0x11    # Buffering
    PORT2_BAUD = 0x12      # Baud rate
    PORT2_DATABITS = 0x13  # Data/stop bits
    PORT2_PARITY = 0x14    # Parity
    PORT2_DCD = 0x15       # DCD handshake
    PORT2_DSR = 0x16       # DSR handshake
    PORT2_XON = 0x17       # XON/XOFF handshake

    # Display Settings (6 bytes)
    USERCOLOR = 0x18       # Display type (0=color)
    USERCOL = 0x19         # Columns (0=40, 1=80)
    USERTEXT = 0x1A        # Text color
    USERBACK = 0x1B        # Background color
    USERBORDER = 0x1C      # Border color
    USERHERTZ = 0x1D       # Refresh rate (0=60Hz, 1=50Hz)

    # Sound Settings (2 bytes)
    USERVOL = 0x1E         # Volume level (0-15)
    USERBELL = 0x1F        # Bell pitch

    # Speed Setting (1 byte)
    USERSPEED = 0x20       # Speed (0=normal, 1=fast)

    # Slot Assignments (9 bytes)
    USERSLT1 = 0x21        # Slot 1 device
    USERSLT2 = 0x22        # Slot 2 device
    USERSLT3 = 0x23        # Slot 3 device
    USERSLT4 = 0x24        # Slot 4 device
    USERSLT5 = 0x25        # Slot 5 device
    USERSLT6 = 0x26        # Slot 6 device
    USERSLT7 = 0x27        # Slot 7 device
    USERSLST = 0x28        # Startup slot (0=scan)

    # Language Settings (10 bytes)
    USERDISP = 0x29        # Display language
    USERLANG = 0x2A        # Keyboard language
    USERKBUFF = 0x2B       # Keyboard buffering
    USERRSPD = 0x2C        # Repeat speed
    USERRDLY = 0x2D        # Repeat delay
    USERFLASH = 0x2E       # Cursor flash rate
    USERCAPS = 0x2F        # Shift/caps lock mode
    USERFSPDE = 0x30       # Fast space/delete
    USERDUAL = 0x31        # Dual speed keys

    # Disk Ejection (2 bytes)
    USERD1EJ = 0x32        # Disk 1 ejection option
    USERD2EJ = 0x33        # Disk 2 ejection option

    # Clock Settings (2 bytes)
    USERDATE = 0x34        # Date format
    USERAMPM = 0x35        # Time format (0=24hr, 1=AM/PM)

    # RAM Disk Settings (3 bytes)
    USERMRAM = 0x36        # Minimum RAM option
    USERXRAM = 0x37        # Maximum RAM option
    USERRSTRAM = 0x38      # Reset RAM disk size flag

    # Mouse Settings (5 bytes)
    USERHMR = 0x39         # Mouse tracking
    USERDBCK = 0x3A        # Double click speed
    USERMDLY = 0x3B        # Start delay
    USERSPRT = 0x3C        # Acceleration
    USERMAXSP = 0x3D       # Maximum speed

    # Language Tables
    LANGS = 0x3E           # Languages (9 bytes: count + 8 numbers)
    LAYOUTS = 0x47         # Keyboard layouts (17 bytes)

    # Special
    SPCLSLT1 = 0x58        # Real slot 1 setup
    BRAMDAACT = 0x59       # Monitor/memory peeker install flag

    # Password (at offset $78)
    PASSWDBUFF = 0x78      # Password buffer start
    USRPASSWD0 = 0x78      # Password byte 0
    USRPASSWD7 = 0x7F      # Password byte 7 (=0 for default)

    # AppleTalk (at offset $80)
    APTALKNODE = 0x80      # AppleTalk node number

    # OS Variables (32 bytes at offset $81)
    OSVARIABLES = 0x81     # Operating system variables

    # Checksums (at offset $FC)
    BRAMCHKSUM1 = 0xFC     # Main checksum (word)
    BRAMCHKSUM2 = 0xFE     # = BRAMCHKSUM1 XOR $AAAA


# Checksum constant
CHKSMCNST = 0xAAAA


@dataclass
class BRAMField:
    """Definition of a battery RAM field."""
    offset: int
    name: str
    description: str
    size: int = 1
    values: dict[int, str] = field(default_factory=dict)
    default: int = 0
    notes: str = ""


# ============================================================================
# Field Definitions with Value Mappings
# ============================================================================

BRAM_FIELDS: list[BRAMField] = [
    # Port 1
    BRAMField(
        offset=BRAMOffset.USERPORT1,
        name="USERPORT1",
        description="Port 1 device",
        values={0: "Printer", 1: "Modem", 2: "Nothing"},
        default=0,
    ),
    BRAMField(
        offset=BRAMOffset.PORT1_BAUD,
        name="PORT1_BAUD",
        description="Port 1 baud rate",
        values={0: "300", 1: "600", 2: "1200", 3: "2400",
                4: "4800", 5: "9600", 6: "19200", 7: "57600"},
        default=5,  # 9600
    ),
    BRAMField(
        offset=BRAMOffset.PORT1_DATABITS,
        name="PORT1_DATABITS",
        description="Port 1 data/stop bits",
        values={0: "8 data, 1 stop", 1: "7 data, 1 stop",
                2: "8 data, 2 stop", 3: "7 data, 2 stop"},
        default=0,
    ),
    BRAMField(
        offset=BRAMOffset.PORT1_PARITY,
        name="PORT1_PARITY",
        description="Port 1 parity",
        values={0: "None", 1: "Odd", 2: "Even"},
        default=0,
    ),

    # Port 2
    BRAMField(
        offset=BRAMOffset.USERPORT2,
        name="USERPORT2",
        description="Port 2 device",
        values={0: "Modem", 1: "Printer", 2: "Nothing"},
        default=0,
    ),
    BRAMField(
        offset=BRAMOffset.PORT2_BAUD,
        name="PORT2_BAUD",
        description="Port 2 baud rate",
        values={0: "300", 1: "600", 2: "1200", 3: "2400",
                4: "4800", 5: "9600", 6: "19200", 7: "57600"},
        default=2,  # 1200
    ),

    # Display
    BRAMField(
        offset=BRAMOffset.USERCOLOR,
        name="USERCOLOR",
        description="Display type",
        values={0: "Color", 1: "Monochrome"},
        default=0,
    ),
    BRAMField(
        offset=BRAMOffset.USERCOL,
        name="USERCOL",
        description="Text columns",
        values={0: "40 columns", 1: "80 columns"},
        default=0,
    ),
    BRAMField(
        offset=BRAMOffset.USERTEXT,
        name="USERTEXT",
        description="Text color",
        values={
            0x0: "Black", 0x1: "Deep Red", 0x2: "Dark Blue", 0x3: "Purple",
            0x4: "Dark Green", 0x5: "Dark Gray", 0x6: "Medium Blue", 0x7: "Light Blue",
            0x8: "Brown", 0x9: "Orange", 0xA: "Light Gray", 0xB: "Pink",
            0xC: "Green", 0xD: "Yellow", 0xE: "Aquamarine", 0xF: "White",
        },
        default=0xF,  # White
    ),
    BRAMField(
        offset=BRAMOffset.USERBACK,
        name="USERBACK",
        description="Background color",
        values={
            0x0: "Black", 0x1: "Deep Red", 0x2: "Dark Blue", 0x3: "Purple",
            0x4: "Dark Green", 0x5: "Dark Gray", 0x6: "Medium Blue", 0x7: "Light Blue",
            0x8: "Brown", 0x9: "Orange", 0xA: "Light Gray", 0xB: "Pink",
            0xC: "Green", 0xD: "Yellow", 0xE: "Aquamarine", 0xF: "White",
        },
        default=0x6,  # Medium Blue
    ),
    BRAMField(
        offset=BRAMOffset.USERBORDER,
        name="USERBORDER",
        description="Border color",
        default=0x6,  # Medium Blue
    ),
    BRAMField(
        offset=BRAMOffset.USERHERTZ,
        name="USERHERTZ",
        description="Refresh rate",
        values={0: "60 Hz (NTSC)", 1: "50 Hz (PAL)"},
        default=0,
    ),

    # Sound
    BRAMField(
        offset=BRAMOffset.USERVOL,
        name="USERVOL",
        description="Speaker volume",
        notes="0-15, where 0=off, 15=max",
        default=8,
    ),
    BRAMField(
        offset=BRAMOffset.USERBELL,
        name="USERBELL",
        description="Bell pitch",
        notes="0-15 pitch level",
        default=8,
    ),

    # Speed
    BRAMField(
        offset=BRAMOffset.USERSPEED,
        name="USERSPEED",
        description="Processor speed",
        values={0: "Normal (1 MHz)", 1: "Fast (2.8 MHz)"},
        default=1,
    ),

    # Slots
    BRAMField(
        offset=BRAMOffset.USERSLT1,
        name="USERSLT1",
        description="Slot 1 assignment",
        values={0: "Serial Port 1", 1: "Your Card"},
        default=0,
    ),
    BRAMField(
        offset=BRAMOffset.USERSLT2,
        name="USERSLT2",
        description="Slot 2 assignment",
        values={0: "Serial Port 2", 1: "Your Card"},
        default=0,
    ),
    BRAMField(
        offset=BRAMOffset.USERSLT3,
        name="USERSLT3",
        description="Slot 3 assignment",
        values={0: "Text Display", 1: "Your Card"},
        default=0,
    ),
    BRAMField(
        offset=BRAMOffset.USERSLT4,
        name="USERSLT4",
        description="Slot 4 assignment",
        values={0: "Mouse Port", 1: "Your Card"},
        default=0,
    ),
    BRAMField(
        offset=BRAMOffset.USERSLT5,
        name="USERSLT5",
        description="Slot 5 assignment",
        values={0: "SmartPort", 1: "Your Card"},
        default=0,
    ),
    BRAMField(
        offset=BRAMOffset.USERSLT6,
        name="USERSLT6",
        description="Slot 6 assignment",
        values={0: "Disk Port", 1: "Your Card"},
        default=0,
    ),
    BRAMField(
        offset=BRAMOffset.USERSLT7,
        name="USERSLT7",
        description="Slot 7 assignment",
        values={0: "AppleTalk", 1: "Your Card"},
        default=0,
    ),
    BRAMField(
        offset=BRAMOffset.USERSLST,
        name="USERSLST",
        description="Startup slot",
        values={0: "Scan", 1: "Slot 1", 2: "Slot 2", 3: "Slot 3",
                4: "Slot 4", 5: "Slot 5", 6: "Slot 6", 7: "Slot 7"},
        default=0,
    ),

    # Language
    BRAMField(
        offset=BRAMOffset.USERDISP,
        name="USERDISP",
        description="Display language",
        values={0: "English (US)", 1: "English (UK)", 2: "French",
                3: "Danish", 4: "Spanish", 5: "Italian", 6: "German", 7: "Swedish"},
        default=0,
    ),
    BRAMField(
        offset=BRAMOffset.USERLANG,
        name="USERLANG",
        description="Keyboard language",
        values={0: "English (US)", 1: "English (UK)", 2: "French",
                3: "Danish", 4: "Spanish", 5: "Italian", 6: "German", 7: "Swedish"},
        default=0,
    ),
    BRAMField(
        offset=BRAMOffset.USERKBUFF,
        name="USERKBUFF",
        description="Keyboard buffering",
        values={0: "Off", 1: "On"},
        default=0,
    ),
    BRAMField(
        offset=BRAMOffset.USERRSPD,
        name="USERRSPD",
        description="Key repeat speed",
        notes="0-15, where 0=slowest, 15=fastest",
        default=8,
    ),
    BRAMField(
        offset=BRAMOffset.USERRDLY,
        name="USERRDLY",
        description="Key repeat delay",
        notes="0-15, where 0=shortest, 15=longest",
        default=8,
    ),
    BRAMField(
        offset=BRAMOffset.USERFLASH,
        name="USERFLASH",
        description="Cursor flash rate",
        notes="0-15 flash speed",
        default=8,
    ),
    BRAMField(
        offset=BRAMOffset.USERCAPS,
        name="USERCAPS",
        description="Shift/Caps Lock mode",
        values={0: "Caps Lock", 1: "Shift Lock"},
        default=0,
    ),
    BRAMField(
        offset=BRAMOffset.USERFSPDE,
        name="USERFSPDE",
        description="Fast space/delete",
        values={0: "Off", 1: "On"},
        default=0,
    ),
    BRAMField(
        offset=BRAMOffset.USERDUAL,
        name="USERDUAL",
        description="Dual speed keys",
        values={0: "Normal", 1: "Dual Speed"},
        default=0,
    ),

    # Clock
    BRAMField(
        offset=BRAMOffset.USERDATE,
        name="USERDATE",
        description="Date format",
        values={0: "MM/DD/YY", 1: "DD/MM/YY", 2: "YY/MM/DD"},
        default=0,
    ),
    BRAMField(
        offset=BRAMOffset.USERAMPM,
        name="USERAMPM",
        description="Time format",
        values={0: "24-hour", 1: "12-hour AM/PM"},
        default=1,
    ),

    # RAM Disk
    BRAMField(
        offset=BRAMOffset.USERMRAM,
        name="USERMRAM",
        description="Minimum RAM for RAM disk",
        notes="Option number for minimum RAM",
    ),
    BRAMField(
        offset=BRAMOffset.USERXRAM,
        name="USERXRAM",
        description="Maximum RAM for RAM disk",
        notes="Option number for maximum RAM",
    ),
    BRAMField(
        offset=BRAMOffset.USERRSTRAM,
        name="USERRSTRAM",
        description="Reset RAM disk size on next reset",
        values={0: "No", 1: "Yes"},
        default=0,
    ),

    # Mouse
    BRAMField(
        offset=BRAMOffset.USERHMR,
        name="USERHMR",
        description="Mouse tracking",
        notes="0-15 tracking sensitivity",
        default=0,
    ),
    BRAMField(
        offset=BRAMOffset.USERDBCK,
        name="USERDBCK",
        description="Double click speed",
        notes="0-15, where 0=slowest, 15=fastest",
        default=8,
    ),
    BRAMField(
        offset=BRAMOffset.USERMDLY,
        name="USERMDLY",
        description="Mouse start delay",
        notes="0-15 delay before acceleration",
        default=8,
    ),
    BRAMField(
        offset=BRAMOffset.USERSPRT,
        name="USERSPRT",
        description="Mouse acceleration",
        notes="0-15 acceleration rate",
        default=8,
    ),
    BRAMField(
        offset=BRAMOffset.USERMAXSP,
        name="USERMAXSP",
        description="Mouse maximum speed",
        notes="0-15 maximum speed",
        default=8,
    ),

    # Special
    BRAMField(
        offset=BRAMOffset.APTALKNODE,
        name="APTALKNODE",
        description="AppleTalk node number",
        notes="Network node ID",
    ),
    BRAMField(
        offset=BRAMOffset.BRAMDAACT,
        name="BRAMDAACT",
        description="Install monitor/memory peeker",
        values={0: "Don't install", 1: "Install"},
        default=0,
        notes="Set by # command in monitor",
    ),

    # Checksums
    BRAMField(
        offset=BRAMOffset.BRAMCHKSUM1,
        name="BRAMCHKSUM1",
        description="Battery RAM checksum 1",
        size=2,
    ),
    BRAMField(
        offset=BRAMOffset.BRAMCHKSUM2,
        name="BRAMCHKSUM2",
        description="Battery RAM checksum 2",
        size=2,
        notes="= BRAMCHKSUM1 XOR $AAAA",
    ),
]


# Build lookup by offset
BRAM_BY_OFFSET: dict[int, BRAMField] = {f.offset: f for f in BRAM_FIELDS}


# ============================================================================
# Public API
# ============================================================================

def get_field(offset: int) -> Optional[BRAMField]:
    """Get BRAM field definition by offset.

    Args:
        offset: Offset within battery RAM buffer (0-255).

    Returns:
        BRAMField if known, None otherwise.
    """
    return BRAM_BY_OFFSET.get(offset)


def get_field_by_address(address: int) -> Optional[BRAMField]:
    """Get BRAM field by absolute address.

    Args:
        address: Absolute address ($E102C0-$E103BF).

    Returns:
        BRAMField if within BRAM buffer and known, None otherwise.
    """
    base = 0xE102C0
    if base <= address < base + 256:
        return get_field(address - base)
    return None


def decode_field(offset: int, value: int) -> str:
    """Decode a BRAM field value to human-readable string.

    Args:
        offset: Field offset.
        value: Field value.

    Returns:
        Human-readable description.
    """
    field = get_field(offset)
    if not field:
        return f"${value:02X}"

    if field.values and value in field.values:
        return f"{field.values[value]} ({value})"

    return f"{value}"


def format_bram_dump(data: bytes) -> str:
    """Format a 256-byte BRAM buffer as human-readable text.

    Args:
        data: 256 bytes of BRAM data.

    Returns:
        Formatted string with all decoded values.
    """
    lines = ["Battery RAM Settings:", "=" * 40]

    sections = [
        ("Port 1", range(0x00, 0x0C)),
        ("Port 2", range(0x0C, 0x18)),
        ("Display", range(0x18, 0x1E)),
        ("Sound", range(0x1E, 0x20)),
        ("Speed", range(0x20, 0x21)),
        ("Slots", range(0x21, 0x29)),
        ("Language", range(0x29, 0x32)),
        ("Disk", range(0x32, 0x34)),
        ("Clock", range(0x34, 0x36)),
        ("RAM Disk", range(0x36, 0x39)),
        ("Mouse", range(0x39, 0x3E)),
    ]

    for section_name, offsets in sections:
        lines.append(f"\n{section_name}:")
        for offset in offsets:
            field = get_field(offset)
            if field and offset < len(data):
                value = data[offset]
                decoded = decode_field(offset, value)
                lines.append(f"  {field.name}: {decoded}")

    # Checksums
    if len(data) >= 256:
        chk1 = data[0xFC] | (data[0xFD] << 8)
        chk2 = data[0xFE] | (data[0xFF] << 8)
        lines.append(f"\nChecksums:")
        lines.append(f"  BRAMCHKSUM1: ${chk1:04X}")
        lines.append(f"  BRAMCHKSUM2: ${chk2:04X}")
        expected = chk1 ^ CHKSMCNST
        valid = "VALID" if chk2 == expected else "INVALID"
        lines.append(f"  Status: {valid}")

    return "\n".join(lines)


def validate_checksum(data: bytes) -> bool:
    """Validate BRAM checksum.

    Args:
        data: 256 bytes of BRAM data.

    Returns:
        True if checksum is valid.
    """
    if len(data) < 256:
        return False
    chk1 = data[0xFC] | (data[0xFD] << 8)
    chk2 = data[0xFE] | (data[0xFF] << 8)
    return chk2 == (chk1 ^ CHKSMCNST)
