"""Apple IIGS Hardware Protocol Documentation.

Documents hardware protocols including:
- ADB (Apple Desktop Bus) keyboard/mouse protocol
- G_MOVE_INFO hardware block move
- SCC serial communication

Source: GSFirmware/Firmware.Equates.aii
"""

from dataclasses import dataclass
from enum import IntEnum, IntFlag
from typing import Optional


# ============================================================================
# ADB Protocol Constants
# ============================================================================

class ADBConstants:
    """ADB protocol constants."""
    MICROPOWER = 0xA5     # Keyboard micro power-up byte
    MICRORAMPPWR = 0x51   # Micro power-up byte location in RAM

    # Register addresses
    CMDREG = 0xC026       # Command register (same as DATAREG)
    DATAREG = 0xC026      # Data register
    KMSTATUS = 0xC027     # Keyboard/mouse status

    # Status bits
    CMDFULL = 0x01        # Command register full bit
    DATAFULL = 0x20       # Data register full bit

    # Error codes
    ERRCODE = 0x0911      # System can't sync with ADB keyuc


class KMSTATUSBits(IntFlag):
    """KMSTATUS register ($C027) bit definitions."""
    CMDFULL = 0x01        # Command register full
    MOUSEXY = 0x02        # 0=X data, 1=Y data available
    KEYINT = 0x04         # Key interrupt enable (UNRELIABLE)
    KEYFULL = 0x08        # Key data full (UNRELIABLE)
    DATAINT = 0x10        # Data interrupt enable
    DATAFULL = 0x20       # Data register full
    MOUSEINT = 0x40       # Mouse interrupt enable
    MOUSEFULL = 0x80      # Mouse register full


class DATAREGBits(IntFlag):
    """DATAREG ($C026) bit definitions at interrupt time."""
    BYTES_MASK = 0x07     # Valid bytes - 1 (0=none, 2-8 total)
    SRQ = 0x08            # SRQ valid if set
    FLUSH = 0x10          # Flush buffer key pressed
    DESKMGR = 0x20        # Desktop manager key pressed
    ABORT = 0x40          # Abort valid (if set and others 0)
    RESPONSE = 0x80       # Response byte (vs status byte)


class KEYMODREGBits(IntFlag):
    """KEYMODREG ($C025) bit definitions."""
    SHIFT = 0x01          # Shift key active
    CTRL = 0x02           # Control key active
    CAPSLOCK = 0x04       # Caps lock active
    REPEAT = 0x08         # Repeat active
    KEYPAD = 0x10         # Keypad key active
    MODLATCH = 0x20       # Modifier latch without keypress
    CAPPLE = 0x40         # Closed Apple key active
    OAPPLE = 0x80         # Open Apple key active


class MOUSEDATABits:
    """MOUSEDATA ($C024) bit definitions."""
    DELTA_MASK = 0x3F     # Delta movement (bits 0-5)
    SIGN = 0x40           # Delta sign (0=positive, 1=negative)
    BUTTON = 0x80         # Button status (meaning depends on X/Y)

    @classmethod
    def decode_delta(cls, value: int) -> int:
        """Decode signed delta from mouse data byte.

        Args:
            value: Raw byte from MOUSEDATA.

        Returns:
            Signed delta value (-32 to +31).
        """
        delta = value & cls.DELTA_MASK
        if value & cls.SIGN:
            delta = delta - 64  # Convert to negative
        return delta


@dataclass
class ADBInterruptState:
    """State of ADB at interrupt time (from $E100BF-$E100C8)."""
    intflag: int = 0      # INTFLAG value
    datareg: int = 0      # DATAREG value
    kmstatus: int = 0     # KMSTATUS value
    secflag: int = 0      # 0 if all ints processed
    serial1: int = 0      # Serial info 1
    serial2: int = 0      # Serial info 2
    aptlkhi: int = 0      # AppleTalk info
    volume: int = 0       # Volume at int time
    active: int = 0       # <>0 if called during IRQ
    sounddata: int = 0    # Sound data register

    def is_response_byte(self) -> bool:
        """Check if DATAREG contains a response byte."""
        return bool(self.datareg & DATAREGBits.RESPONSE)

    def get_valid_bytes(self) -> int:
        """Get number of valid FDB bytes (0, or 2-8)."""
        count = self.datareg & DATAREGBits.BYTES_MASK
        return 0 if count == 0 else count + 1


# ============================================================================
# G_MOVE_INFO Hardware Block Move
# ============================================================================

class MoveCommand(IntEnum):
    """Hardware block move command values."""
    MOVEBLKCMD = 0x0800   # Base command for block move

    # Common commands (source/dest direction combinations)
    MOVESCONCON = 0x0800  # Source constant, dest constant
    MOVESINCCON = 0x0801  # Source increment, dest constant
    MOVESDECCON = 0x0802  # Source decrement, dest constant
    MOVESCONINC = 0x0804  # Source constant, dest increment
    MOVESINCINC = 0x0805  # Source increment, dest increment (MOST COMMON)
    MOVESDECINC = 0x0806  # Source decrement, dest increment
    MOVESCONDEC = 0x0808  # Source constant, dest decrement
    MOVESINCDEC = 0x0809  # Source increment, dest decrement
    MOVESDECDEC = 0x080A  # Source decrement, dest decrement


class MoveValidityMask:
    """Mask for validating move command."""
    # Invalid move if any of these bits are set
    INVALID_MASK = 0xF7F0

    @classmethod
    def is_valid(cls, command: int) -> bool:
        """Check if move command is valid.

        Args:
            command: Move command word.

        Returns:
            True if valid command.
        """
        return (command & cls.INVALID_MASK) == 0


# Error code for invalid parameters
PARMRANGEERR = 0xFFFF


@dataclass
class MoveInfo:
    """Parameters for hardware block move."""
    source_addr: int      # 24-bit source address
    dest_addr: int        # 24-bit destination address
    length: int           # Number of bytes to move
    command: int          # Move command (direction flags)

    def is_valid(self) -> bool:
        """Check if move parameters are valid."""
        return MoveValidityMask.is_valid(self.command)

    def source_direction(self) -> str:
        """Get source address direction."""
        cmd = self.command & 0x0F
        if cmd & 0x01:
            return "increment"
        elif cmd & 0x02:
            return "decrement"
        return "constant"

    def dest_direction(self) -> str:
        """Get destination address direction."""
        cmd = self.command & 0x0F
        if cmd & 0x04:
            return "increment"
        elif cmd & 0x08:
            return "decrement"
        return "constant"


# ============================================================================
# SCC (Serial Communications Controller) Protocol
# ============================================================================

class SCCRegisters:
    """SCC register addresses."""
    SCCBREG = 0xC038      # Channel B command register
    SCCAREG = 0xC039      # Channel A command register
    SCCBDATA = 0xC03A     # Channel B data register
    SCCADATA = 0xC03B     # Channel A data register


class SCCFlags:
    """SCC interrupt flag masks."""
    CHANNEL_B = 0x07      # Channel B interrupt mask
    CHANNEL_A = 0x38      # Channel A interrupt mask
    BOTH = 0x3F           # Both channels


@dataclass
class SCCState:
    """SCC state from system variables."""
    stat: int = 0         # 0=not SCC int, <>0=SCC int
    flag2: int = 0        # AppleTalk int mask
    serflag: int = 0      # Serial int mask
    scc1: int = 0         # 1st data byte from int handler
    scc2: int = 0         # 2nd data byte from int handler

    def is_scc_interrupt(self) -> bool:
        """Check if SCC interrupt is pending."""
        return self.stat != 0

    def has_channel_a(self) -> bool:
        """Check if channel A has interrupt."""
        return bool(self.serflag & SCCFlags.CHANNEL_A)

    def has_channel_b(self) -> bool:
        """Check if channel B has interrupt."""
        return bool(self.serflag & SCCFlags.CHANNEL_B)


# ============================================================================
# VGC Interrupt Protocol
# ============================================================================

class VGCINTBits(IntFlag):
    """VGCINT register ($C041) bit definitions."""
    EXTIE = 0x01          # External interrupt enable
    SCANLIE = 0x02        # Scan line interrupt enable
    VBLIE = 0x04          # VBL interrupt enable (Note: This is bit 1 in INTEN)
    QSECIE = 0x04         # Quarter-second int enable
    EXTINT = 0x10         # External interrupt active
    SCNINT = 0x20         # Scan line interrupt active
    SECINT = 0x40         # 1-second timer interrupt active
    IRQPEND = 0x80        # Any VGC interrupt pending


class INTENBits(IntFlag):
    """INTEN register ($C041) bit definitions for Mega II mouse."""
    MOUSE = 0x01          # Mega II mouse enable
    MOVEINT = 0x02        # Mouse movement interrupt enable
    SWINT = 0x04          # Mouse switch interrupt enable
    VBLINT = 0x08         # VBL interrupt enable
    QTRINT = 0x10         # 1/4 second interrupt enable


class INTFLAGBits(IntFlag):
    """INTFLAG register ($C046) bit definitions."""
    SYSIRQ = 0x01         # System IRQ line asserted
    MOVEINT = 0x02        # Mouse movement interrupt
    SWINT = 0x04          # Mouse switch interrupt
    VBLINT = 0x08         # VBL interrupt
    QTRINT = 0x10         # 1/4 second interrupt
    AN3 = 0x20            # Annunciator 3 status
    MBLAST = 0x40         # Mouse button down on last read
    MBNOW = 0x80          # Mouse button currently down


class DIAGTYPEBits(IntFlag):
    """DIAGTYPE register ($C046) bit definitions."""
    # Bits 0-6 same as INTFLAG
    BURNIN = 0x80         # 0=self diagnostics, 1=burn-in diagnostics
    # (when BUTN0=1 and BUTN1=1)


# ============================================================================
# Helper Functions
# ============================================================================

def decode_keymod(value: int) -> list[str]:
    """Decode KEYMODREG value to list of active modifiers.

    Args:
        value: KEYMODREG byte value.

    Returns:
        List of active modifier names.
    """
    modifiers = []
    if value & KEYMODREGBits.SHIFT:
        modifiers.append("Shift")
    if value & KEYMODREGBits.CTRL:
        modifiers.append("Control")
    if value & KEYMODREGBits.CAPSLOCK:
        modifiers.append("Caps Lock")
    if value & KEYMODREGBits.OAPPLE:
        modifiers.append("Open Apple")
    if value & KEYMODREGBits.CAPPLE:
        modifiers.append("Closed Apple")
    if value & KEYMODREGBits.KEYPAD:
        modifiers.append("Keypad")
    if value & KEYMODREGBits.REPEAT:
        modifiers.append("Repeat")
    return modifiers if modifiers else ["None"]


def decode_intflag(value: int) -> list[str]:
    """Decode INTFLAG value to list of active interrupts.

    Args:
        value: INTFLAG byte value.

    Returns:
        List of active interrupt names.
    """
    flags = []
    if value & INTFLAGBits.SYSIRQ:
        flags.append("System IRQ")
    if value & INTFLAGBits.MOVEINT:
        flags.append("Mouse Move")
    if value & INTFLAGBits.SWINT:
        flags.append("Mouse Switch")
    if value & INTFLAGBits.VBLINT:
        flags.append("VBL")
    if value & INTFLAGBits.QTRINT:
        flags.append("1/4 Second")
    if value & INTFLAGBits.MBNOW:
        flags.append("Button Down")
    return flags if flags else ["None"]


def format_move_command(cmd: int) -> str:
    """Format move command for display.

    Args:
        cmd: Move command word.

    Returns:
        Human-readable description.
    """
    if not MoveValidityMask.is_valid(cmd):
        return f"INVALID (${cmd:04X})"

    src = "const"
    if cmd & 0x01:
        src = "inc"
    elif cmd & 0x02:
        src = "dec"

    dst = "const"
    if cmd & 0x04:
        dst = "inc"
    elif cmd & 0x08:
        dst = "dec"

    return f"Source: {src}, Dest: {dst}"
