"""Apple IIGS Hardware Register Decoder.

Provides detailed information about hardware I/O registers including:
- Register names and descriptions
- Bit field definitions
- Read/write behavior
- Related registers

Covers: Soft switches, VGC, DOC/Ensoniq, ADB GLU, SCC, IWM, SmartPort
"""

from dataclasses import dataclass, field
from enum import Enum, auto
from typing import Optional


class RegisterAccess(Enum):
    """Register access type."""
    READ = auto()
    WRITE = auto()
    READ_WRITE = auto()
    STROBE = auto()  # Read or write triggers action


@dataclass
class BitField:
    """A bit field within a register."""
    bit: int  # Single bit or start of range
    end_bit: Optional[int] = None  # End bit for multi-bit fields
    name: str = ""
    description: str = ""
    values: dict[int, str] = field(default_factory=dict)  # Value -> meaning

    @property
    def mask(self) -> int:
        """Get the bitmask for this field."""
        if self.end_bit is None:
            return 1 << self.bit
        mask = 0
        for i in range(self.bit, self.end_bit + 1):
            mask |= (1 << i)
        return mask

    @property
    def width(self) -> int:
        """Get the width in bits."""
        if self.end_bit is None:
            return 1
        return self.end_bit - self.bit + 1

    def decode(self, value: int) -> tuple[int, str]:
        """Decode this field from a register value.

        Returns:
            Tuple of (field_value, description).
        """
        field_val = (value & self.mask) >> self.bit
        desc = self.values.get(field_val, "")
        return field_val, desc


@dataclass
class HWRegister:
    """Hardware register definition."""
    address: int
    name: str
    description: str
    access: RegisterAccess = RegisterAccess.READ_WRITE
    bits: list[BitField] = field(default_factory=list)
    notes: str = ""
    related: list[int] = field(default_factory=list)  # Related register addresses

    def decode(self, value: int) -> dict[str, tuple[int, str]]:
        """Decode all bit fields from a value.

        Returns:
            Dict mapping field name to (value, description).
        """
        result = {}
        for bf in self.bits:
            val, desc = bf.decode(value)
            result[bf.name] = (val, desc)
        return result

    def format_decode(self, value: int) -> str:
        """Format decoded value as human-readable string."""
        lines = [f"${value:02X} = %{value:08b}"]
        for bf in self.bits:
            val, desc = bf.decode(value)
            if bf.end_bit is not None:
                bits_str = f"[{bf.end_bit}:{bf.bit}]"
            else:
                bits_str = f"[{bf.bit}]"
            line = f"  {bits_str} {bf.name} = {val}"
            if desc:
                line += f" ({desc})"
            elif bf.description:
                line += f" - {bf.description}"
            lines.append(line)
        return "\n".join(lines)


# ============================================================================
# Register Definitions
# ============================================================================

# Keyboard and Input
KBD = HWRegister(
    address=0xC000,
    name="KBD",
    description="Keyboard data",
    access=RegisterAccess.READ,
    bits=[
        BitField(7, name="STROBE", description="Key pressed (clear with $C010)"),
        BitField(0, 6, name="KEYCODE", description="ASCII key code"),
    ],
)

KBDSTRB = HWRegister(
    address=0xC010,
    name="KBDSTRB",
    description="Clear keyboard strobe",
    access=RegisterAccess.STROBE,
    notes="Any access clears bit 7 of $C000",
)

ANYKEY = HWRegister(
    address=0xC010,
    name="ANYKEY",
    description="Any key down status",
    access=RegisterAccess.READ,
    bits=[
        BitField(7, name="KEYDOWN", description="1 if any key currently pressed"),
    ],
)

# Video Soft Switches
NEWVIDEO = HWRegister(
    address=0xC029,
    name="NEWVIDEO",
    description="New video mode register",
    access=RegisterAccess.READ_WRITE,
    bits=[
        BitField(7, name="SHR", description="Super hi-res enable", values={0: "Off", 1: "On"}),
        BitField(6, name="LINEARIZE", description="Linearize bank E1", values={0: "Normal", 1: "Linear"}),
        BitField(5, name="BANKLATCH", description="Bank latch enable"),
        BitField(0, name="MONO", description="Monochrome mode", values={0: "Color", 1: "Mono"}),
    ],
)

BORDERCOLOR = HWRegister(
    address=0xC034,
    name="BORDERCOLOR",
    description="Border color register",
    access=RegisterAccess.READ_WRITE,
    bits=[
        BitField(0, 3, name="COLOR", description="Border color (0-15)"),
    ],
)

# SHADOW register - Source: hw.equ.src (Apple Computer 1985-1993)
# CORRECTED: Bit definitions were wrong in previous version
SHADOW = HWRegister(
    address=0xC035,
    name="SHADOW",
    description="Shadow register (shadowing inhibit control)",
    access=RegisterAccess.READ_WRITE,
    bits=[
        # Bit 7: must write 0 (reserved)
        BitField(6, name="IOLCINHIB", description="1=inhibit I/O and LC operation"),
        # Bit 5: must write 0 (reserved)
        BitField(4, name="AUXHIRESINHIB", description="1=inhibit aux hi-res page shadowing"),
        BitField(3, name="SHRINHIB", description="1=inhibit 32K SHR video buffer shadowing"),
        BitField(2, name="HIRES2INHIB", description="1=inhibit hi-res page 2 shadowing"),
        BitField(1, name="HIRES1INHIB", description="1=inhibit hi-res page 1 shadowing"),
        BitField(0, name="TEXTINHIB", description="1=inhibit text page shadowing"),
    ],
    notes="Bits 7 and 5 must be written as 0. Setting bits inhibits shadowing to bank $E1.",
)

# Note: $C036 is documented as CYAREG below - this is a duplicate definition removed
# The official Apple name from hw.equ.src is CYAREG

# VGC Interrupts - Source: hw.equ.src (Apple Computer 1985-1993)
# CORRECTED: VGCINT is at $C023, NOT $C041
VGCINT = HWRegister(
    address=0xC023,
    name="VGCINT",
    description="VGC interrupt control/status",
    access=RegisterAccess.READ_WRITE,
    bits=[
        BitField(7, name="VGCIRQ", description="1 if interrupt generated by VGC"),
        BitField(6, name="ONESECINT", description="1-second timer interrupt active"),
        BitField(5, name="SCANINT", description="Scan line interrupt active"),
        BitField(4, name="EXTINT", description="External interrupt active"),
        # Bit 3 is unused
        BitField(2, name="ONESECIE", description="1-second timer interrupt enable"),
        BitField(1, name="SCANIE", description="Scan line interrupt enable"),
        BitField(0, name="EXTIE", description="External interrupt enable"),
    ],
    notes="VGC chip interrupt register. Bit 3 unused. Status in bits 4-7, enables in bits 0-2.",
)

VBLSTATUS = HWRegister(
    address=0xC019,
    name="VBLSTATUS",
    description="Vertical blank status",
    access=RegisterAccess.READ,
    bits=[
        BitField(7, name="VBL", description="1 during vertical blank"),
    ],
)

# Sound - DOC/Ensoniq
SOUNDCTL = HWRegister(
    address=0xC03C,
    name="SOUNDCTL",
    description="Sound data register",
    access=RegisterAccess.READ_WRITE,
    notes="Data read/write for DOC registers",
)

SOUNDADRLO = HWRegister(
    address=0xC03D,
    name="SOUNDADRLO",
    description="Sound address low",
    access=RegisterAccess.READ_WRITE,
    bits=[
        BitField(0, 7, name="ADRLO", description="Low 8 bits of DOC address"),
    ],
)

SOUNDADRHI = HWRegister(
    address=0xC03E,
    name="SOUNDADRHI",
    description="Sound address high",
    access=RegisterAccess.READ_WRITE,
    bits=[
        BitField(0, 7, name="ADRHI", description="High 8 bits of DOC address"),
    ],
)

SOUNDSTAT = HWRegister(
    address=0xC03F,
    name="SOUNDSTAT",
    description="Sound control/status",
    access=RegisterAccess.READ_WRITE,
    bits=[
        BitField(7, name="BUSY", description="DOC busy (read-only)"),
        BitField(6, name="REGSEL", description="Register select", values={0: "Oscillator", 1: "Volume"}),
        BitField(5, name="AUTOINC", description="Auto-increment address"),
        BitField(0, 4, name="VOICE", description="Voice/oscillator number (0-31)"),
    ],
)

# ADB
ADBDATA = HWRegister(
    address=0xC000,
    name="ADBDATA",
    description="ADB keyboard data (remapped)",
    access=RegisterAccess.READ,
    notes="Same as KBD in ADB mode",
)

# NOTE: The register at $C027 is KMSTATUS (defined below), not "ADBSTATUS"
# The official Apple name from hw.equ.src is KMSTATUS (Keyboard/Mouse Status)

# IWM (Disk) - Slot 6 I/O Space ($C0Ex)
# These are the legacy Apple II addresses for the IWM in slot 6 I/O space.
# On the IIGS, native mode code should use bank E1 addresses ($E1C08x) instead.
IWM_PH0OFF = HWRegister(address=0xC0E0, name="IWM_PH0OFF", description="Phase 0 off", access=RegisterAccess.STROBE)
IWM_PH0ON = HWRegister(address=0xC0E1, name="IWM_PH0ON", description="Phase 0 on", access=RegisterAccess.STROBE)
IWM_PH1OFF = HWRegister(address=0xC0E2, name="IWM_PH1OFF", description="Phase 1 off", access=RegisterAccess.STROBE)
IWM_PH1ON = HWRegister(address=0xC0E3, name="IWM_PH1ON", description="Phase 1 on", access=RegisterAccess.STROBE)
IWM_PH2OFF = HWRegister(address=0xC0E4, name="IWM_PH2OFF", description="Phase 2 off", access=RegisterAccess.STROBE)
IWM_PH2ON = HWRegister(address=0xC0E5, name="IWM_PH2ON", description="Phase 2 on", access=RegisterAccess.STROBE)
IWM_PH3OFF = HWRegister(address=0xC0E6, name="IWM_PH3OFF", description="Phase 3 off", access=RegisterAccess.STROBE)
IWM_PH3ON = HWRegister(address=0xC0E7, name="IWM_PH3ON", description="Phase 3 on", access=RegisterAccess.STROBE)
IWM_MOTOROFF = HWRegister(address=0xC0E8, name="IWM_MOTOROFF", description="Motor off", access=RegisterAccess.STROBE)
IWM_MOTORON = HWRegister(address=0xC0E9, name="IWM_MOTORON", description="Motor on", access=RegisterAccess.STROBE)
IWM_SEL1 = HWRegister(address=0xC0EA, name="IWM_SEL1", description="Select drive 1", access=RegisterAccess.STROBE)
IWM_SEL2 = HWRegister(address=0xC0EB, name="IWM_SEL2", description="Select drive 2", access=RegisterAccess.STROBE)
IWM_Q6OFF = HWRegister(address=0xC0EC, name="IWM_Q6OFF", description="Q6 off (read mode)", access=RegisterAccess.STROBE)
IWM_Q6ON = HWRegister(address=0xC0ED, name="IWM_Q6ON", description="Q6 on (write mode)", access=RegisterAccess.STROBE)
IWM_Q7OFF = HWRegister(address=0xC0EE, name="IWM_Q7OFF", description="Q7 off", access=RegisterAccess.STROBE)
IWM_Q7ON = HWRegister(address=0xC0EF, name="IWM_Q7ON", description="Q7 on", access=RegisterAccess.STROBE)

# Memory Soft Switches
RDMAINRAM = HWRegister(address=0xC002, name="RDMAINRAM", description="Read main RAM", access=RegisterAccess.WRITE)
RDCARDRAM = HWRegister(address=0xC003, name="RDCARDRAM", description="Read aux RAM", access=RegisterAccess.WRITE)
WRMAINRAM = HWRegister(address=0xC004, name="WRMAINRAM", description="Write main RAM", access=RegisterAccess.WRITE)
WRCARDRAM = HWRegister(address=0xC005, name="WRCARDRAM", description="Write aux RAM", access=RegisterAccess.WRITE)
SETSLOTCXROM = HWRegister(address=0xC006, name="SETSLOTCXROM", description="Slot ROM at $C100-$CFFF", access=RegisterAccess.WRITE)
SETINTCXROM = HWRegister(address=0xC007, name="SETINTCXROM", description="Internal ROM at $C100-$CFFF", access=RegisterAccess.WRITE)

# STATEREG - Source: hw.equ.src (Apple Computer 1985-1993)
STATEREG = HWRegister(
    address=0xC068,
    name="STATEREG",
    description="State register",
    access=RegisterAccess.READ_WRITE,
    bits=[
        BitField(7, name="ALTZP", description="Alt zero page/stack status"),
        BitField(6, name="PAGE2", description="Page 2 display status"),
        BitField(5, name="RAMRD", description="RAM read from aux status"),
        BitField(4, name="RAMWRT", description="RAM write to aux status"),
        BitField(3, name="RDROM", description="ROM read status (0=RAM, 1=ROM)"),
        BitField(2, name="LCBANK2", description="LC bank status (0=bank0, 1=bank1)"),
        BitField(1, name="ROMBANK", description="ROM bank status"),
        BitField(0, name="INTCXROM", description="Internal $CX ROM status"),
    ],
    notes="Do two reads to $C083 then change STATEREG to change LC banks with write enabled.",
)

# 80-Column Store Switches
CLR80COL = HWRegister(address=0xC000, name="CLR80COL", description="Disable 80-column store", access=RegisterAccess.WRITE)
SET80COL = HWRegister(address=0xC001, name="SET80COL", description="Enable 80-column store", access=RegisterAccess.WRITE)

# Zero Page/Stack Switches
SETSTDZP = HWRegister(address=0xC008, name="SETSTDZP", description="Use main zero page/stack", access=RegisterAccess.WRITE)
SETALTZP = HWRegister(address=0xC009, name="SETALTZP", description="Use alt zero page/stack", access=RegisterAccess.WRITE)

# Slot 3 ROM Switches
SETINTC3ROM = HWRegister(address=0xC00A, name="SETINTC3ROM", description="Enable internal slot 3 ROM", access=RegisterAccess.WRITE)
SETSLOTC3ROM = HWRegister(address=0xC00B, name="SETSLOTC3ROM", description="Enable external slot 3 ROM", access=RegisterAccess.WRITE)

# 80-Column Video Switches
CLR80VID = HWRegister(address=0xC00C, name="CLR80VID", description="Disable 80-column hardware", access=RegisterAccess.WRITE)
SET80VID = HWRegister(address=0xC00D, name="SET80VID", description="Enable 80-column hardware", access=RegisterAccess.WRITE)

# Alternate Character Set Switches
CLRALTCHAR = HWRegister(address=0xC00E, name="CLRALTCHAR", description="Normal LC, flashing UC", access=RegisterAccess.WRITE)
SETALTCHAR = HWRegister(address=0xC00F, name="SETALTCHAR", description="Normal inverse, LC; no flash", access=RegisterAccess.WRITE)

# Status Read Registers
RDLCBNK2 = HWRegister(address=0xC011, name="RDLCBNK2", description="LC bank 2 status",
    access=RegisterAccess.READ, bits=[BitField(7, name="LCBNK2", description="1 if LC bank 2 active")])
RDLCRAM = HWRegister(address=0xC012, name="RDLCRAM", description="LC RAM read status",
    access=RegisterAccess.READ, bits=[BitField(7, name="LCRAM", description="1 if LC RAM read enabled")])
RDRAMRD = HWRegister(address=0xC013, name="RDRAMRD", description="Read from aux 48K status",
    access=RegisterAccess.READ, bits=[BitField(7, name="RAMRD", description="1 if reading aux 48K")])
RDRAMWRT = HWRegister(address=0xC014, name="RDRAMWRT", description="Write to aux 48K status",
    access=RegisterAccess.READ, bits=[BitField(7, name="RAMWRT", description="1 if writing aux 48K")])
RDCXROM = HWRegister(address=0xC015, name="RDCXROM", description="Internal ROM status",
    access=RegisterAccess.READ, bits=[BitField(7, name="CXROM", description="1 if using internal ROM")])
RDALTZP = HWRegister(address=0xC016, name="RDALTZP", description="Alt zero page status",
    access=RegisterAccess.READ, bits=[BitField(7, name="ALTZP", description="1 if alt ZP enabled")])
RDC3ROM = HWRegister(address=0xC017, name="RDC3ROM", description="Slot 3 ROM status",
    access=RegisterAccess.READ, bits=[BitField(7, name="C3ROM", description="1 if slot C3 space enabled")])
RD80COL = HWRegister(address=0xC018, name="RD80COL", description="80-column store status",
    access=RegisterAccess.READ, bits=[BitField(7, name="COL80", description="1 if 80-column store on")])
RDTEXT = HWRegister(address=0xC01A, name="RDTEXT", description="Text/graphics status",
    access=RegisterAccess.READ, bits=[BitField(7, name="TEXT", description="1 if text mode")])
RDMIX = HWRegister(address=0xC01B, name="RDMIX", description="Mixed mode status",
    access=RegisterAccess.READ, bits=[BitField(7, name="MIX", description="1 if mixed mode on")])
RDPAGE2 = HWRegister(address=0xC01C, name="RDPAGE2", description="Page 2 status",
    access=RegisterAccess.READ, bits=[BitField(7, name="PAGE2", description="1 if page 2 switched in")])
RDHIRES = HWRegister(address=0xC01D, name="RDHIRES", description="Hi-res status",
    access=RegisterAccess.READ, bits=[BitField(7, name="HIRES", description="1 if hi-res on")])
RDALTCHAR = HWRegister(address=0xC01E, name="RDALTCHAR", description="Alt char set status",
    access=RegisterAccess.READ, bits=[BitField(7, name="ALTCHAR", description="1 if alt char set in use")])
RD80VID = HWRegister(address=0xC01F, name="RD80VID", description="80-column hardware status",
    access=RegisterAccess.READ, bits=[BitField(7, name="VID80", description="1 if 80-col hardware on")])

# Text/Background Color Register (IIGS specific)
MONOCOLOR = HWRegister(
    address=0xC021,
    name="MONOCOLOR",
    description="Monochrome/color select",
    access=RegisterAccess.READ_WRITE,
    bits=[
        BitField(7, name="MONO", description="1 disables color, 0 enables color"),
    ],
    notes="Bits 0-6 must be 0",
)

TBCOLOR = HWRegister(
    address=0xC022,
    name="TBCOLOR",
    description="Text/background color",
    access=RegisterAccess.READ_WRITE,
    bits=[
        BitField(4, 7, name="TEXT", description="Text color (0-15)"),
        BitField(0, 3, name="BACK", description="Background color (0-15)"),
    ],
    notes="Colors: 0=Black, 1=DeepRed, 2=DarkBlue, 3=Purple, 4=DarkGreen, 5=DarkGray, "
          "6=MedBlue, 7=LightBlue, 8=Brown, 9=Orange, A=LightGray, B=Pink, C=Green, "
          "D=Yellow, E=Aqua, F=White",
)

# ADB Keyboard/Mouse Registers
MOUSEDATA = HWRegister(
    address=0xC024,
    name="MOUSEDATA",
    description="Mouse X or Y data",
    access=RegisterAccess.READ,
    bits=[
        BitField(7, name="BUTTON", description="Button 0/1 status (Y/X reading)"),
        BitField(6, name="SIGN", description="Delta sign (0=+, 1=-)"),
        BitField(0, 5, name="DELTA", description="Delta movement"),
    ],
)

KEYMODREG = HWRegister(
    address=0xC025,
    name="KEYMODREG",
    description="Key modifier register",
    access=RegisterAccess.READ,
    bits=[
        BitField(7, name="OAPPLE", description="Open Apple key active"),
        BitField(6, name="CAPPLE", description="Closed Apple key active"),
        BitField(5, name="MODLATCH", description="Modifier latch without keypress"),
        BitField(4, name="KEYPAD", description="Keypad key active"),
        BitField(3, name="REPEAT", description="Repeat active"),
        BitField(2, name="CAPSLOCK", description="Caps lock active"),
        BitField(1, name="CTRL", description="Control key active"),
        BitField(0, name="SHIFT", description="Shift key active"),
    ],
)

DATAREG = HWRegister(
    address=0xC026,
    name="DATAREG",
    description="ADB data register",
    access=RegisterAccess.READ_WRITE,
    bits=[
        BitField(7, name="RESPONSE", description="Response byte if set"),
        BitField(6, name="ABORT", description="Abort valid if set (others 0)"),
        BitField(5, name="DESKMGR", description="Desktop manager key pressed"),
        BitField(4, name="FLUSH", description="Flush buffer key pressed"),
        BitField(3, name="SRQ", description="SRQ valid if set"),
        BitField(0, 2, name="BYTES", description="Valid bytes - 1 (0=none, else 2-8)"),
    ],
)

KMSTATUS = HWRegister(
    address=0xC027,
    name="KMSTATUS",
    description="Keyboard/mouse status",
    access=RegisterAccess.READ_WRITE,
    bits=[
        BitField(7, name="MOUSEFULL", description="Mouse register full"),
        BitField(6, name="MOUSEINT", description="Mouse interrupt enable"),
        BitField(5, name="DATAFULL", description="Data register full"),
        BitField(4, name="DATAINT", description="Data interrupt enable"),
        BitField(3, name="KEYFULL", description="Key data full (unreliable)"),
        BitField(2, name="KEYINT", description="Key interrupt enable (unreliable)"),
        BitField(1, name="MOUSEXY", description="0=X data, 1=Y data available"),
        BitField(0, name="CMDFULL", description="Command register full"),
    ],
)

# ROM Bank Select
ROMBANK = HWRegister(address=0xC028, name="ROMBANK", description="ROM bank select toggle", access=RegisterAccess.STROBE)

# Language Select Register
LANGSEL = HWRegister(
    address=0xC02B,
    name="LANGSEL",
    description="Language/PAL/NTSC select",
    access=RegisterAccess.READ_WRITE,
    bits=[
        BitField(5, 7, name="CHARGEN", description="Char gen language (0-7)"),
        BitField(4, name="PAL", description="0=NTSC, 1=PAL"),
        BitField(3, name="LANG", description="0=primary, 1=secondary language"),
    ],
    notes="Languages: 0=USA/Dvorak, 1=UK/USA, 2=French, 3=Danish, 4=Spanish, 5=Italian, 6=German, 7=Swedish",
)

# Character ROM Address (test mode)
CHARROM = HWRegister(address=0xC02C, name="CHARROM", description="Character ROM address (test mode)", access=RegisterAccess.READ)

# Slot ROM Select
SLTROMSEL = HWRegister(
    address=0xC02D,
    name="SLTROMSEL",
    description="Slot ROM select",
    access=RegisterAccess.READ_WRITE,
    bits=[
        BitField(7, name="SLOT7", description="0=internal, 1=external slot 7"),
        BitField(6, name="SLOT6", description="0=internal, 1=external slot 6"),
        BitField(5, name="SLOT5", description="0=internal, 1=external slot 5"),
        BitField(4, name="SLOT4", description="0=internal, 1=external slot 4"),
        BitField(2, name="SLOT2", description="0=internal, 1=external slot 2"),
        BitField(1, name="SLOT1", description="0=internal, 1=external slot 1"),
    ],
    notes="Bits 0,3 must be 0",
)

# Video Counters
VERTCNT = HWRegister(address=0xC02E, name="VERTCNT", description="Vertical video counter (V5-VB)", access=RegisterAccess.READ)
HORIZCNT = HWRegister(address=0xC02F, name="HORIZCNT", description="Horizontal video counter (VA-H0)", access=RegisterAccess.READ)

# Speaker
SPKR = HWRegister(address=0xC030, name="SPKR", description="Speaker click", access=RegisterAccess.STROBE)

# 3.5" Disk Control
DISKREG = HWRegister(
    address=0xC031,
    name="DISKREG",
    description="3.5\" disk control",
    access=RegisterAccess.READ_WRITE,
    bits=[
        BitField(7, name="HEAD", description="Head select for 3.5\" drive"),
        BitField(6, name="ENABLE35", description="Enable 3.5\" drive"),
    ],
    notes="Bits 0-5 unused",
)

# Scan Line Interrupt Control
SCANINT = HWRegister(
    address=0xC032,
    name="SCANINT",
    description="Scan line interrupt control",
    access=RegisterAccess.WRITE,
    bits=[
        BitField(6, name="CLR1SEC", description="Write 0 to clear 1-second interrupt"),
        BitField(5, name="CLRSCAN", description="Write 0 to clear scan line interrupt"),
    ],
)

# Clock Registers
CLOCKDATA = HWRegister(address=0xC033, name="CLOCKDATA", description="Clock data register", access=RegisterAccess.READ_WRITE)

CLOCKCTL = HWRegister(
    address=0xC034,
    name="CLOCKCTL",
    description="Clock control/border color",
    access=RegisterAccess.READ_WRITE,
    bits=[
        BitField(7, name="XFER", description="1=start transfer, reads 0 when done"),
        BitField(6, name="RW", description="0=write, 1=read clock chip"),
        BitField(5, name="ENABLE", description="Clock chip enable after transfer"),
        BitField(0, 3, name="BORDER", description="Border color (0-15)"),
    ],
)

# CYA/Speed Register - Source: hw.equ.src (Apple Computer 1985-1993)
CYAREG = HWRegister(
    address=0xC036,
    name="CYAREG",
    description="Speed and motor detect register",
    access=RegisterAccess.READ_WRITE,
    bits=[
        BitField(7, name="FAST", description="0=1MHz slow, 1=2.8MHz fast"),
        # Bit 6: must write 0 (reserved)
        # Bit 5: must write 0 (reserved)
        BitField(4, name="SHADOWALL", description="Shadow in all RAM banks"),
        BitField(3, name="SLOT7MTR", description="Slot 7 motor detect (read-only)"),
        BitField(2, name="SLOT6MTR", description="Slot 6 motor detect (read-only)"),
        BitField(1, name="SLOT5MTR", description="Slot 5 motor detect (read-only)"),
        BitField(0, name="SLOT4MTR", description="Slot 4 motor detect (read-only)"),
    ],
    notes="Bits 6,5 must be written as 0. Bits 0-3 are read-only motor detect status.",
)

# DMA Bank Address
DMAREG = HWRegister(address=0xC037, name="DMAREG", description="DMA bank address", access=RegisterAccess.READ_WRITE)

# SCC Registers
SCCBREG = HWRegister(address=0xC038, name="SCCBREG", description="SCC channel B command", access=RegisterAccess.READ_WRITE)
SCCAREG = HWRegister(address=0xC039, name="SCCAREG", description="SCC channel A command", access=RegisterAccess.READ_WRITE)
SCCBDATA = HWRegister(address=0xC03A, name="SCCBDATA", description="SCC channel B data", access=RegisterAccess.READ_WRITE)
SCCADATA = HWRegister(address=0xC03B, name="SCCADATA", description="SCC channel A data", access=RegisterAccess.READ_WRITE)

# Mega II Mouse Registers
INTEN = HWRegister(
    address=0xC041,
    name="INTEN",
    description="Mega II interrupt enable",
    access=RegisterAccess.READ_WRITE,
    bits=[
        BitField(4, name="QTRINT", description="1/4 second interrupt enable"),
        BitField(3, name="VBLINT", description="VBL interrupt enable"),
        BitField(2, name="SWINT", description="Mouse switch interrupt enable"),
        BitField(1, name="MOVEINT", description="Mouse movement interrupt enable"),
        BitField(0, name="MOUSE", description="Mega II mouse enable"),
    ],
    notes="Bits 5-7 must be 0",
)

MMDELTAX = HWRegister(address=0xC044, name="MMDELTAX", description="Mega II mouse delta X", access=RegisterAccess.READ)
MMDELTAY = HWRegister(address=0xC045, name="MMDELTAY", description="Mega II mouse delta Y", access=RegisterAccess.READ)

INTFLAG = HWRegister(
    address=0xC046,
    name="INTFLAG",
    description="Interrupt flag register",
    access=RegisterAccess.READ,
    bits=[
        BitField(7, name="MBNOW", description="Mouse button currently down"),
        BitField(6, name="MBLAST", description="Mouse button down on last read"),
        BitField(5, name="AN3", description="Annunciator 3 status"),
        BitField(4, name="QTRINT", description="1/4 second interrupt"),
        BitField(3, name="VBLINT", description="VBL interrupt"),
        BitField(2, name="SWINT", description="Mouse switch interrupt"),
        BitField(1, name="MOVEINT", description="Mouse movement interrupt"),
        BitField(0, name="SYSIRQ", description="System IRQ line asserted"),
    ],
)

CLRVBLINT = HWRegister(address=0xC047, name="CLRVBLINT", description="Clear VBL/3.75Hz interrupt", access=RegisterAccess.STROBE)
CLRXYINT = HWRegister(address=0xC048, name="CLRXYINT", description="Clear mouse XY interrupt", access=RegisterAccess.STROBE)

# Graphics Mode Switches
TXTCLR = HWRegister(address=0xC050, name="TXTCLR", description="Graphics mode (clear text)", access=RegisterAccess.STROBE)
TXTSET = HWRegister(address=0xC051, name="TXTSET", description="Text mode (set text)", access=RegisterAccess.STROBE)
MIXCLR = HWRegister(address=0xC052, name="MIXCLR", description="Full screen (clear mixed)", access=RegisterAccess.STROBE)
MIXSET = HWRegister(address=0xC053, name="MIXSET", description="Mixed mode (4 lines text)", access=RegisterAccess.STROBE)
TXTPAGE1 = HWRegister(address=0xC054, name="TXTPAGE1", description="Display page 1", access=RegisterAccess.STROBE)
TXTPAGE2 = HWRegister(address=0xC055, name="TXTPAGE2", description="Display page 2", access=RegisterAccess.STROBE)
LORES = HWRegister(address=0xC056, name="LORES", description="Lo-res graphics", access=RegisterAccess.STROBE)
HIRES = HWRegister(address=0xC057, name="HIRES", description="Hi-res graphics", access=RegisterAccess.STROBE)

# Annunciators
SETAN0 = HWRegister(address=0xC058, name="SETAN0", description="Clear annunciator 0", access=RegisterAccess.STROBE)
CLRAN0 = HWRegister(address=0xC059, name="CLRAN0", description="Set annunciator 0", access=RegisterAccess.STROBE)
SETAN1 = HWRegister(address=0xC05A, name="SETAN1", description="Clear annunciator 1", access=RegisterAccess.STROBE)
CLRAN1 = HWRegister(address=0xC05B, name="CLRAN1", description="Set annunciator 1", access=RegisterAccess.STROBE)
SETAN2 = HWRegister(address=0xC05C, name="SETAN2", description="Clear annunciator 2", access=RegisterAccess.STROBE)
CLRAN2 = HWRegister(address=0xC05D, name="CLRAN2", description="Set annunciator 2", access=RegisterAccess.STROBE)
SETAN3 = HWRegister(address=0xC05E, name="SETAN3", description="Clear annunciator 3", access=RegisterAccess.STROBE)
CLRAN3 = HWRegister(address=0xC05F, name="CLRAN3", description="Set annunciator 3", access=RegisterAccess.STROBE)

# Buttons and Paddles
BUTN0 = HWRegister(address=0xC061, name="BUTN0", description="Open Apple key", access=RegisterAccess.READ,
    bits=[BitField(7, name="PRESSED", description="1 if pressed")])
BUTN1 = HWRegister(address=0xC062, name="BUTN1", description="Closed Apple key", access=RegisterAccess.READ,
    bits=[BitField(7, name="PRESSED", description="1 if pressed")])
BUTN2 = HWRegister(address=0xC063, name="BUTN2", description="Switch 2", access=RegisterAccess.READ,
    bits=[BitField(7, name="PRESSED", description="1 if pressed")])
BUTN3 = HWRegister(address=0xC060, name="BUTN3", description="Switch 3", access=RegisterAccess.READ,
    bits=[BitField(7, name="PRESSED", description="1 if pressed")])
PADDL0 = HWRegister(address=0xC064, name="PADDL0", description="Paddle 0 status", access=RegisterAccess.READ,
    bits=[BitField(7, name="TIMING", description="1 while timing")])
PADDL1 = HWRegister(address=0xC065, name="PADDL1", description="Paddle 1 status", access=RegisterAccess.READ)
PADDL2 = HWRegister(address=0xC066, name="PADDL2", description="Paddle 2 status", access=RegisterAccess.READ)
PADDL3 = HWRegister(address=0xC067, name="PADDL3", description="Paddle 3 status", access=RegisterAccess.READ)

# Test Mode
TESTREG = HWRegister(address=0xC06D, name="TESTREG", description="Test mode bit register", access=RegisterAccess.READ_WRITE)
CLRTM = HWRegister(address=0xC06E, name="CLRTM", description="Clear test mode", access=RegisterAccess.STROBE)
ENTM = HWRegister(address=0xC06F, name="ENTM", description="Enable test mode", access=RegisterAccess.STROBE)

# Paddle Trigger
PTRIG = HWRegister(address=0xC070, name="PTRIG", description="Trigger paddles", access=RegisterAccess.STROBE)

# Language Card Switches
ROMIN = HWRegister(address=0xC081, name="ROMIN", description="Enable ROM read, 2 reads enable LC write", access=RegisterAccess.STROBE)
LCBANK2 = HWRegister(address=0xC083, name="LCBANK2", description="Select LC bank 2, 2 reads enable write", access=RegisterAccess.STROBE)
LCBANK1 = HWRegister(address=0xC08B, name="LCBANK1", description="Select LC bank 1, 2 reads enable write", access=RegisterAccess.STROBE)

# Slot I/O base addresses
SLOT_IO = {
    0: 0xC080,
    1: 0xC090,
    2: 0xC0A0,
    3: 0xC0B0,
    4: 0xC0C0,
    5: 0xC0D0,
    6: 0xC0E0,
    7: 0xC0F0,
}


# ============================================================================
# Bank E1 Hardware Registers (IIGS Native Mode)
# ============================================================================
# Source: hw.equ.src - Apple Computer, Inc. 1985-1993
# These are the proper addresses for native 16-bit mode code on the IIGS.

# IWM (Integrated Woz Machine) - Bank E1 addresses
# Q6/Q7 state determines which register is accessed:
#   Q7=0, Q6=0, MOTOR=0: Read all ones
#   Q7=0, Q6=0, MOTOR=1: Read data register
#   Q7=0, Q6=1, MOTOR=X: Read status register
#   Q7=1, Q6=0, MOTOR=X: Read write-handshake register
#   Q7=1, Q6=1, MOTOR=0: Write mode register
#   Q7=1, Q6=1, MOTOR=1: Write data register

E1_IWM_PH0OFF = HWRegister(address=0xE1C080, name="E1_IWM_PH0OFF", description="Phase 0 off (native)", access=RegisterAccess.STROBE)
E1_IWM_PH0ON = HWRegister(address=0xE1C081, name="E1_IWM_PH0ON", description="Phase 0 on (native)", access=RegisterAccess.STROBE)
E1_IWM_PH1OFF = HWRegister(address=0xE1C082, name="E1_IWM_PH1OFF", description="Phase 1 off (native)", access=RegisterAccess.STROBE)
E1_IWM_PH1ON = HWRegister(address=0xE1C083, name="E1_IWM_PH1ON", description="Phase 1 on (native)", access=RegisterAccess.STROBE)
E1_IWM_PH2OFF = HWRegister(address=0xE1C084, name="E1_IWM_PH2OFF", description="Phase 2 off (native)", access=RegisterAccess.STROBE)
E1_IWM_PH2ON = HWRegister(address=0xE1C085, name="E1_IWM_PH2ON", description="Phase 2 on (native)", access=RegisterAccess.STROBE)
E1_IWM_PH3OFF = HWRegister(address=0xE1C086, name="E1_IWM_PH3OFF", description="Phase 3 off (native)", access=RegisterAccess.STROBE)
E1_IWM_PH3ON = HWRegister(address=0xE1C087, name="E1_IWM_PH3ON", description="Phase 3 on (native)", access=RegisterAccess.STROBE)
E1_IWM_MOTOROFF = HWRegister(address=0xE1C088, name="E1_IWM_MOTOROFF", description="Motor off (native)", access=RegisterAccess.STROBE)
E1_IWM_MOTORON = HWRegister(address=0xE1C089, name="E1_IWM_MOTORON", description="Motor on (native)", access=RegisterAccess.STROBE)
E1_IWM_DRIVE0 = HWRegister(address=0xE1C08A, name="E1_IWM_DRIVE0", description="Select drive 0 (native)", access=RegisterAccess.STROBE)
E1_IWM_DRIVE1 = HWRegister(address=0xE1C08B, name="E1_IWM_DRIVE1", description="Select drive 1 (native)", access=RegisterAccess.STROBE)
E1_IWM_Q6L = HWRegister(address=0xE1C08C, name="E1_IWM_Q6L", description="Q6 low (native)", access=RegisterAccess.STROBE)
E1_IWM_Q6H = HWRegister(address=0xE1C08D, name="E1_IWM_Q6H", description="Q6 high (native)", access=RegisterAccess.STROBE)
E1_IWM_Q7L = HWRegister(address=0xE1C08E, name="E1_IWM_Q7L", description="Q7 low (native)", access=RegisterAccess.STROBE)
E1_IWM_Q7H = HWRegister(address=0xE1C08F, name="E1_IWM_Q7H", description="Q7 high (native)", access=RegisterAccess.STROBE)

# DISKREG - 3.5" Disk Drive Control (Bank E1 only on IIGS)
# Note: This moved to bank E1 per Apple engineering change 08/13/87
E1_DISKREG = HWRegister(
    address=0xE1C031,
    name="E1_DISKREG",
    description="3.5\" disk control (native mode)",
    access=RegisterAccess.READ_WRITE,
    bits=[
        BitField(7, name="HEADSEL", description="Head select for 3.5\" drive", values={0: "Head 0", 1: "Head 1"}),
        BitField(6, name="ENABLE35", description="Enable 3.5\" drive", values={0: "Disabled", 1: "Enabled"}),
    ],
    notes="Bits 0-5 unused, must be 0. Changed to $E1C031 in IIGS (was $C031).",
)


# ============================================================================
# IWM Mode/Status/Handshake Register Bit Fields
# ============================================================================
# These are "virtual" registers accessed via Q6/Q7 state, not direct addresses.
# Documented here for disassembly annotation reference.

# IWM Mode Register bit definitions (write-only, Q7=1/Q6=1/MOTOR=0)
# Source: hw.equ.src Apple Computer 1985-1993
IWM_MODE_BITS = {
    "LATCH": (0, "1=Latch mode enabled"),
    "ASYNC": (1, "0=Synchronous, 1=Asynchronous"),
    "TIMER": (2, "0=Timer enabled, 1=Timer disabled"),
    "FAST": (3, "0=Slow mode, 1=Fast mode"),
    "CLOCK": (4, "0=7MHz clock, 1=8MHz clock"),
    "TEST": (5, "1=Test mode, 0=Normal mode"),
    "MZRESET": (6, "1=MZ reset (not used)"),
    "RESERVED": (7, "Reserved"),
}

# IWM Status Register bit definitions (read-only, Q7=0/Q6=1)
IWM_STATUS_BITS = {
    "LATCH": (0, "1=Latch mode active"),
    "ASYNC": (1, "0=Synchronous, 1=Asynchronous"),
    "TIMER": (2, "0=Timer enabled, 1=Timer disabled"),
    "FAST": (3, "0=Slow mode, 1=Fast mode"),
    "CLOCK": (4, "0=7MHz clock, 1=8MHz clock"),
    "ENBL": (5, "1=ENBL is active"),
    "MZ": (6, "1=MZ"),
    "SENSE": (7, "1=Sense high, 0=Sense low"),
}

# IWM Handshake Register bit definitions (read-only, Q7=1/Q6=0)
IWM_HANDSHAKE_BITS = {
    "RESERVED_LO": (0, "Reserved (reads as 1)"),
    "RESERVED_1": (1, "Reserved (reads as 1)"),
    "RESERVED_2": (2, "Reserved (reads as 1)"),
    "RESERVED_3": (3, "Reserved (reads as 1)"),
    "RESERVED_4": (4, "Reserved (reads as 1)"),
    "RESERVED_5": (5, "Reserved (reads as 1)"),
    "WRITESTATE": (6, "1=Write state OK, 0=Write underrun"),
    "READY": (7, "1=Write data buffer ready"),
}


# ============================================================================
# Register Database
# ============================================================================

# Master register table (address -> register)
REGISTERS: dict[int, HWRegister] = {}


def _build_register_db():
    """Build the register database from all defined registers."""
    global REGISTERS
    # Get all HWRegister instances defined in this module
    import sys
    module = sys.modules[__name__]
    for name in dir(module):
        obj = getattr(module, name)
        if isinstance(obj, HWRegister):
            REGISTERS[obj.address] = obj


_build_register_db()


# ============================================================================
# Public API
# ============================================================================

def get_register(address: int) -> Optional[HWRegister]:
    """Get register definition for an address.

    Args:
        address: Register address (e.g., 0xC029).

    Returns:
        HWRegister if known, None otherwise.
    """
    # Try direct lookup
    if address in REGISTERS:
        return REGISTERS[address]

    # Handle mirrored addresses ($00C0xx = $C0xx)
    if address >= 0xC000 and address <= 0xC0FF:
        return REGISTERS.get(address)

    if address >= 0x00C000 and address <= 0x00C0FF:
        return REGISTERS.get(address & 0xFFFF)

    return None


def get_register_name(address: int) -> str:
    """Get the name of a register, or a formatted address if unknown.

    Args:
        address: Register address.

    Returns:
        Register name or "$XXXX" format.
    """
    reg = get_register(address)
    if reg:
        return reg.name
    return f"${address:04X}"


def get_register_info(address: int) -> str:
    """Get a brief description of a register.

    Args:
        address: Register address.

    Returns:
        Description string like "NEWVIDEO - New video mode register".
    """
    reg = get_register(address)
    if reg:
        return f"{reg.name} - {reg.description}"
    return f"${address:04X} - Unknown register"


def decode_register(address: int, value: int) -> str:
    """Decode a register value and return human-readable breakdown.

    Args:
        address: Register address.
        value: Value read from or written to the register.

    Returns:
        Formatted string with bit field breakdown.
    """
    reg = get_register(address)
    if reg:
        header = f"{reg.name} (${address:04X}) - {reg.description}"
        if reg.bits:
            return header + "\n" + reg.format_decode(value)
        return header + f"\n  Value: ${value:02X}"

    return f"${address:04X} = ${value:02X}"


def is_hw_register(address: int) -> bool:
    """Check if an address is a known hardware register.

    Args:
        address: Address to check.

    Returns:
        True if this is a known I/O register.
    """
    return get_register(address) is not None


def get_all_registers() -> list[HWRegister]:
    """Get all defined hardware registers.

    Returns:
        List of all HWRegister definitions.
    """
    return list(REGISTERS.values())


def get_registers_in_range(start: int, end: int) -> list[HWRegister]:
    """Get all registers in an address range.

    Args:
        start: Start address (inclusive).
        end: End address (exclusive).

    Returns:
        List of registers in the range.
    """
    return [reg for addr, reg in REGISTERS.items() if start <= addr < end]
