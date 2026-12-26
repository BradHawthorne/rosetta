"""Apple IIGS Bank $E1 System Vectors and Variables.

Provides detailed information about the system vectors, interrupt handlers,
and permanent storage locations in Bank $E1 ($E10000-$E1FFFF).

This module documents:
- Toolbox dispatch vectors
- Interrupt manager vectors
- System manager vectors
- IRQ handler vectors
- Register save areas
- Event manager data
- Battery RAM buffer layout
- Mouse/ADB state

Source: GSFirmware/Firmware.Equates.aii
"""

from dataclasses import dataclass, field
from enum import Enum, auto
from typing import Optional


class VectorType(Enum):
    """Type of system vector."""
    DISPATCH = auto()      # Toolbox dispatch
    INTERRUPT = auto()     # IRQ handler
    MANAGER = auto()       # System manager
    CALLBACK = auto()      # User callback
    VARIABLE = auto()      # System variable
    BUFFER = auto()        # Data buffer


class VectorSize(Enum):
    """Size of vector/variable."""
    BYTE = 1
    WORD = 2
    LONG = 3      # 24-bit pointer
    QUAD = 4      # 32-bit value


@dataclass
class SystemVector:
    """Definition of a Bank $E1 system vector or variable."""
    address: int
    name: str
    description: str
    vector_type: VectorType = VectorType.VARIABLE
    size: VectorSize = VectorSize.LONG
    notes: str = ""
    related: list[int] = field(default_factory=list)

    @property
    def end_address(self) -> int:
        """Get end address of this vector/variable."""
        return self.address + self.size.value


# ============================================================================
# Dispatch Vectors ($E10000-$E1001F)
# ============================================================================

DISPATCH1 = SystemVector(
    address=0xE10000,
    name="DISPATCH1",
    description="Jump vector to Tool Locator 1",
    vector_type=VectorType.DISPATCH,
    notes="Primary toolbox entry point",
)

DISPATCH2 = SystemVector(
    address=0xE10004,
    name="DISPATCH2",
    description="Jump vector to Tool Locator 2",
    vector_type=VectorType.DISPATCH,
)

UDISPATCH1 = SystemVector(
    address=0xE10008,
    name="UDISPATCH1",
    description="Jump vector to User's tool locator 1",
    vector_type=VectorType.DISPATCH,
    notes="User-installable tool dispatch",
)

UDISPATCH2 = SystemVector(
    address=0xE1000C,
    name="UDISPATCH2",
    description="Jump vector to User's tool locator 2",
    vector_type=VectorType.DISPATCH,
)

INTMGRV = SystemVector(
    address=0xE10010,
    name="INTMGRV",
    description="Jump vector to Interrupt manager",
    vector_type=VectorType.MANAGER,
)

COPMGRV = SystemVector(
    address=0xE10014,
    name="COPMGRV",
    description="Jump vector to COP manager",
    vector_type=VectorType.MANAGER,
    notes="Handles COP instruction",
)

ABORTMGRV = SystemVector(
    address=0xE10018,
    name="ABORTMGRV",
    description="Jump vector to ABORT manager",
    vector_type=VectorType.MANAGER,
)

SYSDMGRV = SystemVector(
    address=0xE1001C,
    name="SYSDMGRV",
    description="Jump vector to system death manager",
    vector_type=VectorType.MANAGER,
    notes="Fatal error handler",
)

# ============================================================================
# Interrupt Handler Vectors ($E10020-$E1007F)
# ============================================================================

IRQ_APTLK = SystemVector(
    address=0xE10020,
    name="IRQ_APTLK",
    description="AppleTalk interrupt handler",
    vector_type=VectorType.INTERRUPT,
)

IRQ_SERIAL = SystemVector(
    address=0xE10024,
    name="IRQ_SERIAL",
    description="Serial port interrupt handler",
    vector_type=VectorType.INTERRUPT,
)

IRQ_SCAN = SystemVector(
    address=0xE10028,
    name="IRQ_SCAN",
    description="Scan line interrupt handler",
    vector_type=VectorType.INTERRUPT,
)

IRQ_SOUND = SystemVector(
    address=0xE1002C,
    name="IRQ_SOUND",
    description="Sound interrupt handler",
    vector_type=VectorType.INTERRUPT,
)

IRQ_VBL = SystemVector(
    address=0xE10030,
    name="IRQ_VBL",
    description="Vertical blank interrupt handler",
    vector_type=VectorType.INTERRUPT,
)

IRQ_MOUSE = SystemVector(
    address=0xE10034,
    name="IRQ_MOUSE",
    description="Mouse interrupt handler",
    vector_type=VectorType.INTERRUPT,
)

IRQ_QTR = SystemVector(
    address=0xE10038,
    name="IRQ_QTR",
    description="1/4 second interrupt handler",
    vector_type=VectorType.INTERRUPT,
)

IRQ_KBD = SystemVector(
    address=0xE1003C,
    name="IRQ_KBD",
    description="Keyboard interrupt handler",
    vector_type=VectorType.INTERRUPT,
)

IRQ_RESPONSE = SystemVector(
    address=0xE10040,
    name="IRQ_RESPONSE",
    description="FDB response byte interrupt handler",
    vector_type=VectorType.INTERRUPT,
)

IRQ_SRQ = SystemVector(
    address=0xE10044,
    name="IRQ_SRQ",
    description="SRQ interrupt handler",
    vector_type=VectorType.INTERRUPT,
)

IRQ_DSKACC = SystemVector(
    address=0xE10048,
    name="IRQ_DSKACC",
    description="Desk accessory interrupt handler",
    vector_type=VectorType.INTERRUPT,
)

IRQ_FLUSH = SystemVector(
    address=0xE1004C,
    name="IRQ_FLUSH",
    description="Flush buffer interrupt handler",
    vector_type=VectorType.INTERRUPT,
)

IRQ_MICRO = SystemVector(
    address=0xE10050,
    name="IRQ_MICRO",
    description="Keyboard micro interrupt handler",
    vector_type=VectorType.INTERRUPT,
)

IRQ_1SEC = SystemVector(
    address=0xE10054,
    name="IRQ_1SEC",
    description="1 second interrupt handler",
    vector_type=VectorType.INTERRUPT,
)

IRQ_EXT = SystemVector(
    address=0xE10058,
    name="IRQ_EXT",
    description="External VGC interrupt handler",
    vector_type=VectorType.INTERRUPT,
)

IRQ_OTHER = SystemVector(
    address=0xE1005C,
    name="IRQ_OTHER",
    description="Other interrupt handler",
    vector_type=VectorType.INTERRUPT,
    notes="Catch-all for unhandled interrupts",
)

CUPDATE = SystemVector(
    address=0xE10060,
    name="CUPDATE",
    description="Cursor update handler",
    vector_type=VectorType.CALLBACK,
)

INCBUSYFLG = SystemVector(
    address=0xE10064,
    name="INCBUSYFLG",
    description="Increment BUSYFLAG routine",
    vector_type=VectorType.CALLBACK,
)

DECBUSYFLG = SystemVector(
    address=0xE10068,
    name="DECBUSYFLG",
    description="Decrement BUSYFLAG routine",
    vector_type=VectorType.CALLBACK,
)

BELLVECTOR = SystemVector(
    address=0xE1006C,
    name="BELLVECTOR",
    description="Bell routine vector",
    vector_type=VectorType.CALLBACK,
)

BREAKVECTOR = SystemVector(
    address=0xE10070,
    name="BREAKVECTOR",
    description="BRK handler for debuggers",
    vector_type=VectorType.CALLBACK,
)

TRACEVECTOR = SystemVector(
    address=0xE10074,
    name="TRACEVECTOR",
    description="Trace code handler",
    vector_type=VectorType.CALLBACK,
)

STEPVECTOR = SystemVector(
    address=0xE10078,
    name="STEPVECTOR",
    description="Step code handler",
    vector_type=VectorType.CALLBACK,
)

ROMTOOLHOOK = SystemVector(
    address=0xE1007C,
    name="ROMTOOLHOOK",
    description="ROM expansion tools vector",
    vector_type=VectorType.CALLBACK,
)

# ============================================================================
# System Vectors ($E10080-$E100A7)
# ============================================================================

TOWRITEBR = SystemVector(
    address=0xE10080,
    name="TOWRITEBR",
    description="Write battery RAM routine",
    vector_type=VectorType.CALLBACK,
)

TOREADBR = SystemVector(
    address=0xE10084,
    name="TOREADBR",
    description="Read battery RAM routine",
    vector_type=VectorType.CALLBACK,
)

TOWRITETIME = SystemVector(
    address=0xE10088,
    name="TOWRITETIME",
    description="Write time routine",
    vector_type=VectorType.CALLBACK,
)

TOREADTIME = SystemVector(
    address=0xE1008C,
    name="TOREADTIME",
    description="Read time routine",
    vector_type=VectorType.CALLBACK,
)

TOCTRL_PANEL = SystemVector(
    address=0xE10090,
    name="TOCTRL_PANEL",
    description="Control Panel desk accessory entry",
    vector_type=VectorType.CALLBACK,
)

TOBRAMSETUP = SystemVector(
    address=0xE10094,
    name="TOBRAMSETUP",
    description="Battery RAM setup for ext menu",
    vector_type=VectorType.CALLBACK,
)

TOPRINTMSG8 = SystemVector(
    address=0xE10098,
    name="TOPRINTMSG8",
    description="Print message (8-bit entry)",
    vector_type=VectorType.CALLBACK,
)

TOPRINTMSG16 = SystemVector(
    address=0xE1009C,
    name="TOPRINTMSG16",
    description="Print message (16-bit entry)",
    vector_type=VectorType.CALLBACK,
)

CTRLYVECTOR = SystemVector(
    address=0xE100A0,
    name="CTRLYVECTOR",
    description="Ctrl-Y handler (native mode)",
    vector_type=VectorType.CALLBACK,
)

TOTEXTPG2DA = SystemVector(
    address=0xE100A4,
    name="TOTEXTPG2DA",
    description="Text page 2 desk accessory routine",
    vector_type=VectorType.CALLBACK,
)

# ============================================================================
# OS Vectors ($E100A8-$E100BF)
# ============================================================================

PRO16MLI = SystemVector(
    address=0xE100A8,
    name="PRO16MLI",
    description="ProDOS 16 MLI entry point",
    vector_type=VectorType.DISPATCH,
    notes="First OS vector",
)

CHAINVECTOR = SystemVector(
    address=0xE100AC,
    name="CHAINVECTOR",
    description="Called before application launch",
    vector_type=VectorType.CALLBACK,
)

OS_KIND = SystemVector(
    address=0xE100B8,
    name="OS_KIND",
    description="Current OS (0=P8, 1=P16)",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

OS_BOOT = SystemVector(
    address=0xE100B9,
    name="OS_BOOT",
    description="Booted OS (0=P8, 1=P16)",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

OS_FLAGS = SystemVector(
    address=0xE100BA,
    name="OS_FLAGS",
    description="ProDOS 16 flags",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.WORD,
)

MSGPOINTER = SystemVector(
    address=0xE100BC,
    name="MSGPOINTER",
    description="Pointer to messages table",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.LONG,
)

# ============================================================================
# IRQ State Variables ($E100C0-$E1011F)
# ============================================================================

IRQ_INTFLAG = SystemVector(
    address=0xE100BF,
    name="IRQ_INTFLAG",
    description="INTFLAG value at interrupt time",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

IRQ_DATAREG = SystemVector(
    address=0xE100C0,
    name="IRQ_DATAREG",
    description="DATAREG value at interrupt time",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

IRQ_KMSTATUS = SystemVector(
    address=0xE100C1,
    name="IRQ_KMSTATUS",
    description="KMSTATUS value at interrupt time",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

IRQ_SECFLAG = SystemVector(
    address=0xE100C2,
    name="IRQ_SECFLAG",
    description="0 if all ints processed, <>0 otherwise",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

IRQ_SERIAL1 = SystemVector(
    address=0xE100C3,
    name="IRQ_SERIAL1",
    description="Serial interrupt info for users",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

IRQ_SERIAL2 = SystemVector(
    address=0xE100C4,
    name="IRQ_SERIAL2",
    description="Serial interrupt info for users",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

IRQ_APTLKHI = SystemVector(
    address=0xE100C5,
    name="IRQ_APTLKHI",
    description="AppleTalk interrupt info for users",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

IRQ_VOLUME = SystemVector(
    address=0xE100C6,
    name="IRQ_VOLUME",
    description="Volume used during interrupt",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

IRQ_ACTIVE = SystemVector(
    address=0xE100C7,
    name="IRQ_ACTIVE",
    description="<>0 if called during IRQ",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

IRQ_SOUNDDATA = SystemVector(
    address=0xE100C8,
    name="IRQ_SOUNDDATA",
    description="Sound data register at int time",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

SIOFLAG = SystemVector(
    address=0xE100CF,
    name="SIOFLAG",
    description="Slots enabled via init call",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

INMASK = SystemVector(
    address=0xE100D0,
    name="INMASK",
    description="AND mask / OR mask / slot # (input)",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.LONG,
)

OUTMASK = SystemVector(
    address=0xE100D3,
    name="OUTMASK",
    description="AND mask / OR mask / slot # (output)",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.LONG,
)

ENSONIQFLG = SystemVector(
    address=0xE100D6,
    name="ENSONIQFLG",
    description="0=DOC installed, 1=no chip",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

IRQ_MOUSVBL = SystemVector(
    address=0xE100D7,
    name="IRQ_MOUSVBL",
    description="0 if mouse not using VBL",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

HBPTR = SystemVector(
    address=0xE100D8,
    name="HBPTR",
    description="Heartbeat queue pointer",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.QUAD,
)

TICKCNT = SystemVector(
    address=0xE100DC,
    name="TICKCNT",
    description="Tick count (updated by heartbeat)",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.QUAD,
)

MOUSESLOT = SystemVector(
    address=0xE100E0,
    name="MOUSESLOT",
    description="Mouse slot in use",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

EVMGRDATA = SystemVector(
    address=0xE100E1,
    name="EVMGRDATA",
    description="Event manager permanent info (30 bytes)",
    vector_type=VectorType.BUFFER,
    size=VectorSize.BYTE,
    notes="30 bytes of event manager state",
)

BUSYFLAG = SystemVector(
    address=0xE100FF,
    name="BUSYFLAG",
    description="System busy flag",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.WORD,
)

SCCSTAT = SystemVector(
    address=0xE10101,
    name="SCCSTAT",
    description="0=not SCC int, <>0=SCC int",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

SCCFLAG2 = SystemVector(
    address=0xE10103,
    name="SCCFLAG2",
    description="AppleTalk int mask ($07=B, $38=A)",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

SERFLAG = SystemVector(
    address=0xE10104,
    name="SERFLAG",
    description="Serial int mask ($07=B, $38=A, $3F=both)",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

SCC1 = SystemVector(
    address=0xE10105,
    name="SCC1",
    description="1st data byte from int handler",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

SCC2 = SystemVector(
    address=0xE10106,
    name="SCC2",
    description="2nd data byte from int handler",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

# ============================================================================
# Register Save Area ($E10108-$E1011F) - Also used for ASCIITIME
# ============================================================================

ASCIITIME = SystemVector(
    address=0xE10108,
    name="ASCIITIME",
    description="Time in ASCII 'mm/dd/yy hh:mm:ss am/pm'",
    vector_type=VectorType.BUFFER,
    notes="Shared with IRQ register save area",
)

IRQ_A = SystemVector(
    address=0xE10108,
    name="IRQ_A",
    description="Saved A register (16-bit)",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.WORD,
)

IRQ_X = SystemVector(
    address=0xE1010A,
    name="IRQ_X",
    description="Saved X register (16-bit)",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.WORD,
)

IRQ_Y = SystemVector(
    address=0xE1010C,
    name="IRQ_Y",
    description="Saved Y register (16-bit)",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.WORD,
)

IRQ_S = SystemVector(
    address=0xE1010E,
    name="IRQ_S",
    description="Saved stack pointer (16-bit)",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.WORD,
)

IRQ_D = SystemVector(
    address=0xE10110,
    name="IRQ_D",
    description="Saved direct page register (16-bit)",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.WORD,
)

IRQ_P = SystemVector(
    address=0xE10112,
    name="IRQ_P",
    description="Saved processor status",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

IRQ_DB = SystemVector(
    address=0xE10113,
    name="IRQ_DB",
    description="Saved data bank register",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
    notes="IRQ_DB and IRQ_E cannot be separated",
)

IRQ_E = SystemVector(
    address=0xE10114,
    name="IRQ_E",
    description="Saved emulation mode flag",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

IRQ_K = SystemVector(
    address=0xE10115,
    name="IRQ_K",
    description="Saved program bank register",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

IRQ_PC = SystemVector(
    address=0xE10116,
    name="IRQ_PC",
    description="Saved program counter (16-bit)",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.WORD,
)

IRQ_STATE = SystemVector(
    address=0xE10118,
    name="IRQ_STATE",
    description="IRQ state byte",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

IRQ_SHADOW = SystemVector(
    address=0xE10119,
    name="IRQ_SHADOW",
    description="Saved shadow register (16-bit)",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.WORD,
)

IRQ_MSLOT = SystemVector(
    address=0xE1011B,
    name="IRQ_MSLOT",
    description="Saved MSLOT value",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

IRQ_EMULSTKPTR = SystemVector(
    address=0xE1011C,
    name="IRQ_EMULSTKPTR",
    description="Emulation stack pointer ($010100)",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

# ============================================================================
# Monitor Register Values ($E10120-$E1013F)
# ============================================================================

AVAL = SystemVector(
    address=0xE10120,
    name="AVAL",
    description="A register value",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.WORD,
)

XVAL = SystemVector(
    address=0xE10122,
    name="XVAL",
    description="X register value",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.WORD,
)

YVAL = SystemVector(
    address=0xE10124,
    name="YVAL",
    description="Y register value",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.WORD,
)

SVAL = SystemVector(
    address=0xE10126,
    name="SVAL",
    description="Stack pointer value",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.WORD,
)

DVAL = SystemVector(
    address=0xE10128,
    name="DVAL",
    description="Direct page register value",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.WORD,
)

PVAL = SystemVector(
    address=0xE1012A,
    name="PVAL",
    description="Processor status value",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

BVAL = SystemVector(
    address=0xE1012B,
    name="BVAL",
    description="Data bank register value",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

KVAL = SystemVector(
    address=0xE1012C,
    name="KVAL",
    description="Program bank register value",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

MVAL = SystemVector(
    address=0xE1012D,
    name="MVAL",
    description="Memory status value",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

QVAL = SystemVector(
    address=0xE1012E,
    name="QVAL",
    description="Speed/shadow (bit7=speed, 6-0=shadow)",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

LVAL = SystemVector(
    address=0xE1012F,
    name="LVAL",
    description="Language card bank (0/1)",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

MPVAL = SystemVector(
    address=0xE10130,
    name="MPVAL",
    description="Memory access mode bit (m)",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

XPVAL = SystemVector(
    address=0xE10131,
    name="XPVAL",
    description="Index mode bit (x)",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

EPVAL = SystemVector(
    address=0xE10132,
    name="EPVAL",
    description="Emulation mode status (e)",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

DDVAL = SystemVector(
    address=0xE10133,
    name="DDVAL",
    description="Disassembly option (d)",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

ASCFILTER = SystemVector(
    address=0xE10134,
    name="ASCFILTER",
    description="ASCII input filter mask (F)",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

CURSOR = SystemVector(
    address=0xE10135,
    name="CURSOR",
    description="Cursor character",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

NXTCUR = SystemVector(
    address=0xE10136,
    name="NXTCUR",
    description="Next cursor character",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

CHGCURFLG = SystemVector(
    address=0xE10137,
    name="CHGCURFLG",
    description="<>0=change cursor, 0=no change",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

SYSTEMSPD = SystemVector(
    address=0xE10138,
    name="SYSTEMSPD",
    description="$00=slow, $80=fast speed mask",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

SLOTSFLG = SystemVector(
    address=0xE10139,
    name="SLOTSFLG",
    description="SLTROMSEL value for reset",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

E1PCLH = SystemVector(
    address=0xE1013A,
    name="E1PCLH",
    description="Program counter for 'G'o routine",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.WORD,
)

GOS = SystemVector(
    address=0xE1013C,
    name="GOS",
    description="Stack value to return after 'G'o",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.WORD,
)

BANKS = SystemVector(
    address=0xE1013E,
    name="BANKS",
    description="Source bank",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

BANKD = SystemVector(
    address=0xE1013F,
    name="BANKD",
    description="Destination bank",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

# ============================================================================
# Additional System Vectors ($E10200-$E102BF)
# ============================================================================

TOMEMMOVER = SystemVector(
    address=0xE10200,
    name="TOMEMMOVER",
    description="Memory mover routine",
    vector_type=VectorType.CALLBACK,
)

TOSETSPEED = SystemVector(
    address=0xE10204,
    name="TOSETSPEED",
    description="Set system speed routine",
    vector_type=VectorType.CALLBACK,
)

SLTARBITER = SystemVector(
    address=0xE10208,
    name="SLTARBITER",
    description="Slot arbitration routine",
    vector_type=VectorType.CALLBACK,
)

SERBASIC = SystemVector(
    address=0xE1020C,
    name="SERBASIC",
    description="Serial BASIC patch vector",
    vector_type=VectorType.CALLBACK,
)

SERPASCAL = SystemVector(
    address=0xE10210,
    name="SERPASCAL",
    description="Serial Pascal patch vector",
    vector_type=VectorType.CALLBACK,
)

SEREXTERL = SystemVector(
    address=0xE10214,
    name="SEREXTERL",
    description="Serial external patch vector",
    vector_type=VectorType.CALLBACK,
)

INDINTVTR = SystemVector(
    address=0xE10218,
    name="INDINTVTR",
    description="Hardware independent interrupt vector",
    vector_type=VectorType.CALLBACK,
)

IRQ_MIDI = SystemVector(
    address=0xE1021C,
    name="IRQ_MIDI",
    description="MIDI interrupt polling vector",
    vector_type=VectorType.INTERRUPT,
)

# Mouse Clamp Values
LOWXCLAMP = SystemVector(
    address=0xE102B8,
    name="LOWXCLAMP",
    description="Low X clamp value",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.WORD,
)

LOWYCLAMP = SystemVector(
    address=0xE102BA,
    name="LOWYCLAMP",
    description="Low Y clamp value",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.WORD,
)

HIXCLAMP = SystemVector(
    address=0xE102BC,
    name="HIXCLAMP",
    description="High X clamp value",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.WORD,
)

HIYCLAMP = SystemVector(
    address=0xE102BE,
    name="HIYCLAMP",
    description="High Y clamp value",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.WORD,
)

# ============================================================================
# Battery RAM Buffer ($E102C0-$E103BF)
# ============================================================================

BRAMBUFFER = SystemVector(
    address=0xE102C0,
    name="BRAMBUFFER",
    description="Battery RAM buffer (256 bytes)",
    vector_type=VectorType.BUFFER,
    notes="1-page image of battery RAM settings",
)

# ============================================================================
# Special Locations
# ============================================================================

SERPWRUP = SystemVector(
    address=0xE10FFE,
    name="SERPWRUP",
    description="Serial port power-up bytes (2)",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.WORD,
)

RAMDSKPWRUP = SystemVector(
    address=0xE115FF,
    name="RAMDSKPWRUP",
    description="<>0 if RAM disk powered up before",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.BYTE,
)

SYSVOLLOC = SystemVector(
    address=0xE11DB0,
    name="SYSVOLLOC",
    description="Sound tools volume (high byte)",
    vector_type=VectorType.VARIABLE,
    size=VectorSize.WORD,
)

# ============================================================================
# Vector Database
# ============================================================================

VECTORS: dict[int, SystemVector] = {}


def _build_vector_db():
    """Build the vector database from all defined vectors."""
    global VECTORS
    import sys
    module = sys.modules[__name__]
    for name in dir(module):
        obj = getattr(module, name)
        if isinstance(obj, SystemVector):
            VECTORS[obj.address] = obj


_build_vector_db()


# ============================================================================
# Public API
# ============================================================================

def get_vector(address: int) -> Optional[SystemVector]:
    """Get vector definition for an address.

    Args:
        address: Vector address (e.g., 0xE10000).

    Returns:
        SystemVector if known, None otherwise.
    """
    return VECTORS.get(address)


def get_vector_name(address: int) -> str:
    """Get the name of a vector, or formatted address if unknown.

    Args:
        address: Vector address.

    Returns:
        Vector name or "$XXXXXX" format.
    """
    vec = get_vector(address)
    if vec:
        return vec.name
    return f"${address:06X}"


def get_vector_info(address: int) -> str:
    """Get brief description of a vector.

    Args:
        address: Vector address.

    Returns:
        Description string like "DISPATCH1 - Jump vector to Tool Locator 1".
    """
    vec = get_vector(address)
    if vec:
        return f"{vec.name} - {vec.description}"
    return f"${address:06X} - Unknown"


def is_e1_vector(address: int) -> bool:
    """Check if an address is a known Bank $E1 vector.

    Args:
        address: Address to check.

    Returns:
        True if this is a known vector/variable.
    """
    return address in VECTORS


def get_all_vectors() -> list[SystemVector]:
    """Get all defined system vectors.

    Returns:
        List of all SystemVector definitions.
    """
    return list(VECTORS.values())


def get_vectors_in_range(start: int, end: int) -> list[SystemVector]:
    """Get all vectors in an address range.

    Args:
        start: Start address (inclusive).
        end: End address (exclusive).

    Returns:
        List of vectors in the range.
    """
    return [vec for addr, vec in VECTORS.items() if start <= addr < end]


def get_interrupt_vectors() -> list[SystemVector]:
    """Get all interrupt handler vectors.

    Returns:
        List of interrupt vectors.
    """
    return [vec for vec in VECTORS.values() if vec.vector_type == VectorType.INTERRUPT]


def get_dispatch_vectors() -> list[SystemVector]:
    """Get all dispatch vectors.

    Returns:
        List of dispatch vectors.
    """
    return [vec for vec in VECTORS.values() if vec.vector_type == VectorType.DISPATCH]
