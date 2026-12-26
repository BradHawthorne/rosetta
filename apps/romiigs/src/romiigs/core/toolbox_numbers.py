"""Apple IIGS Toolbox Tool and Function Numbers.

Documents the tool set numbers and function call numbers used
by the toolbox system. Each tool is identified by a number, and
each function within a tool has its own number.

Function numbers are typically encoded as (function_index << 8) | tool_number.
For example, NewHandle is $0902 = function $09 of tool $02 (Memory Manager).

Source: GSFirmware/Firmware.Equates.aii, GSToolbox headers
"""

from dataclasses import dataclass, field
from typing import Optional


@dataclass
class ToolFunction:
    """Definition of a toolbox function."""
    number: int          # Full function number (e.g., $0902)
    name: str
    description: str = ""

    @property
    def tool_number(self) -> int:
        """Extract tool number from function number."""
        return self.number & 0xFF

    @property
    def function_index(self) -> int:
        """Extract function index from function number."""
        return (self.number >> 8) & 0xFF


@dataclass
class ToolSet:
    """Definition of a toolbox tool set."""
    number: int
    name: str
    short_name: str      # Abbreviated name used in code
    description: str = ""
    functions: list[ToolFunction] = field(default_factory=list)


# ============================================================================
# Tool Set Definitions
# ============================================================================

TOOL_SETS: list[ToolSet] = [
    ToolSet(
        number=0x01,
        name="Tool Locator",
        short_name="TLN",
        description="Manages tool set loading and dispatch",
        functions=[
            ToolFunction(0x0101, "TLBootInit", "Boot initialization"),
            ToolFunction(0x0201, "TLStartUp", "Start up Tool Locator"),
            ToolFunction(0x0301, "TLShutDown", "Shut down Tool Locator"),
            ToolFunction(0x0401, "TLVersion", "Get Tool Locator version"),
            ToolFunction(0x0501, "TLReset", "Reset Tool Locator"),
            ToolFunction(0x0601, "TLStatus", "Get Tool Locator status"),
            ToolFunction(0x0901, "GetTSPtr", "Get tool set pointer"),
            ToolFunction(0x0A01, "SetTSPtr", "Set tool set pointer"),
            ToolFunction(0x0B01, "GetFuncPtr", "Get function pointer"),
            ToolFunction(0x0C01, "GetWAP", "Get work area pointer"),
            ToolFunction(0x0D01, "SetWAP", "Set work area pointer"),
            ToolFunction(0x0E01, "LoadTools", "Load tool sets"),
            ToolFunction(0x0F01, "LoadOneTool", "Load one tool set"),
            ToolFunction(0x1001, "UnloadOneTool", "Unload one tool set"),
            ToolFunction(0x1101, "TLMountVolume", "Mount volume dialog"),
            ToolFunction(0x1201, "TLTextMountVolume", "Text mount volume"),
            ToolFunction(0x1301, "SaveTextState", "Save text state"),
            ToolFunction(0x1401, "RestoreTextState", "Restore text state"),
            ToolFunction(0x1501, "MessageCenter", "Message center"),
        ],
    ),

    ToolSet(
        number=0x02,
        name="Memory Manager",
        short_name="MMN",
        description="Manages memory allocation and handles",
        functions=[
            ToolFunction(0x0102, "MMBootInit", "Boot initialization"),
            ToolFunction(0x0202, "MMStartUp", "Start up Memory Manager"),
            ToolFunction(0x0302, "MMShutDown", "Shut down Memory Manager"),
            ToolFunction(0x0402, "MMVersion", "Get MM version"),
            ToolFunction(0x0502, "MMReset", "Reset Memory Manager"),
            ToolFunction(0x0602, "MMStatus", "Get MM status"),
            ToolFunction(0x0902, "NewHandle", "Allocate new handle"),
            ToolFunction(0x0A02, "ReAllocHandle", "Reallocate handle"),
            ToolFunction(0x0B02, "RestoreHandle", "Restore purged handle"),
            ToolFunction(0x0C02, "AddToOOMQueue", "Add to out-of-memory queue"),
            ToolFunction(0x0D02, "RemoveFromOOMQueue", "Remove from OOM queue"),
            ToolFunction(0x1002, "DisposeHandle", "Dispose handle"),
            ToolFunction(0x1102, "DisposeAll", "Dispose all handles for user"),
            ToolFunction(0x1202, "PurgeHandle", "Purge handle"),
            ToolFunction(0x1302, "PurgeAll", "Purge all purgeable handles"),
            ToolFunction(0x1802, "GetHandleSize", "Get handle size"),
            ToolFunction(0x1902, "SetHandleSize", "Set handle size"),
            ToolFunction(0x1A02, "FindHandle", "Find handle for pointer"),
            ToolFunction(0x1B02, "FreeMem", "Get free memory", ),
            ToolFunction(0x1C02, "MaxBlock", "Get largest free block"),
            ToolFunction(0x1D02, "TotalMem", "Get total memory"),
            ToolFunction(0x1E02, "CheckHandle", "Check handle validity"),
            ToolFunction(0x1F02, "CompactMem", "Compact memory"),
            ToolFunction(0x2002, "HLock", "Lock handle"),
            ToolFunction(0x2102, "HLockAll", "Lock all handles"),
            ToolFunction(0x2202, "HUnlock", "Unlock handle"),
            ToolFunction(0x2302, "HUnlockAll", "Unlock all handles"),
            ToolFunction(0x2402, "SetPurge", "Set purge level"),
            ToolFunction(0x2502, "SetPurgeAll", "Set purge for all handles"),
            ToolFunction(0x2802, "PtrToHand", "Copy pointer to new handle"),
            ToolFunction(0x2902, "HandToPtr", "Copy handle to pointer"),
            ToolFunction(0x2A02, "HandToHand", "Copy handle to new handle"),
            ToolFunction(0x2B02, "BlockMove", "Move memory block"),
            ToolFunction(0x2E02, "SetHandleID", "Set handle user ID"),
            ToolFunction(0x2F02, "RealFreeMem", "Get real free memory"),
        ],
    ),

    ToolSet(
        number=0x03,
        name="Miscellaneous Tools",
        short_name="MTN",
        description="Utility functions for time, strings, and system info",
        functions=[
            ToolFunction(0x0103, "MTBootInit", "Boot initialization"),
            ToolFunction(0x0203, "MTStartUp", "Start up Misc Tools"),
            ToolFunction(0x0303, "MTShutDown", "Shut down Misc Tools"),
            ToolFunction(0x0403, "MTVersion", "Get Misc Tools version"),
            ToolFunction(0x0503, "MTReset", "Reset Misc Tools"),
            ToolFunction(0x0603, "MTStatus", "Get Misc Tools status"),
            ToolFunction(0x0903, "WriteBRam", "Write battery RAM"),
            ToolFunction(0x0A03, "ReadBRam", "Read battery RAM"),
            ToolFunction(0x0B03, "WriteBParam", "Write battery parameter"),
            ToolFunction(0x0C03, "ReadBParam", "Read battery parameter"),
            ToolFunction(0x0D03, "ReadTimeHex", "Read time in hex"),
            ToolFunction(0x0E03, "WriteTimeHex", "Write time in hex"),
            ToolFunction(0x0F03, "ReadAsciiTime", "Read time in ASCII"),
            ToolFunction(0x1003, "SetVector", "Set system vector"),
            ToolFunction(0x1103, "GetVector", "Get system vector"),
            ToolFunction(0x1203, "SetHeartBeat", "Install heartbeat task"),
            ToolFunction(0x1303, "DelHeartBeat", "Remove heartbeat task"),
            ToolFunction(0x1403, "ClrHeartBeat", "Clear heartbeat queue"),
            ToolFunction(0x1503, "SysFailMgr", "System failure manager"),
            ToolFunction(0x1603, "GetAddr", "Get address of tool function"),
            ToolFunction(0x1703, "ReadMouse", "Read mouse position"),
            ToolFunction(0x1803, "InitMouse", "Initialize mouse"),
            ToolFunction(0x1903, "SetMouse", "Set mouse mode"),
            ToolFunction(0x1A03, "HomeMouse", "Home mouse position"),
            ToolFunction(0x1B03, "ClearMouse", "Clear mouse"),
            ToolFunction(0x1C03, "ClampMouse", "Set mouse clamp values"),
            ToolFunction(0x1D03, "GetMouseClamp", "Get mouse clamp values"),
            ToolFunction(0x1E03, "PosMouse", "Position mouse"),
            ToolFunction(0x1F03, "ServeMouse", "Service mouse interrupt"),
            ToolFunction(0x2003, "GetNewID", "Get new user ID"),
            ToolFunction(0x2103, "DeleteID", "Delete user ID"),
            ToolFunction(0x2203, "StatusID", "Get user ID status"),
            ToolFunction(0x2303, "IntSource", "Get interrupt source"),
            ToolFunction(0x2403, "FWEntry", "Firmware entry"),
            ToolFunction(0x2503, "GetTick", "Get tick count"),
            ToolFunction(0x2603, "PackBytes", "Pack byte array"),
            ToolFunction(0x2703, "UnPackBytes", "Unpack byte array"),
            ToolFunction(0x2803, "Munger", "String manipulation"),
            ToolFunction(0x2903, "GetIRQEnable", "Get IRQ enable mask"),
            ToolFunction(0x2A03, "SetIRQEnable", "Set IRQ enable mask"),
            ToolFunction(0x2B03, "PowerOff", "Power off system"),
            ToolFunction(0x2D03, "SetInterruptState", "Set interrupt state"),
            ToolFunction(0x2E03, "GetInterruptState", "Get interrupt state"),
            ToolFunction(0x2F03, "GetIntStateRecSize", "Get state record size"),
            ToolFunction(0x3003, "ReadMouse2", "Read mouse position (extended)"),
            ToolFunction(0x3103, "GetCodeResConverter", "Get code resource converter"),
            ToolFunction(0x3203, "GetROMResource", "Get ROM resource"),
            ToolFunction(0x3303, "ReleaseROMResource", "Release ROM resource"),
            ToolFunction(0x3403, "ConvSeconds", "Convert seconds"),
            ToolFunction(0x3503, "SysBeep", "System beep"),
            ToolFunction(0x3603, "AddToQueue", "Add to queue"),
            ToolFunction(0x3703, "DeleteFromQueue", "Delete from queue"),
            ToolFunction(0x3803, "SetInterruptPriority", "Set interrupt priority"),
            ToolFunction(0x3903, "GetDBR", "Get data bank register"),
            ToolFunction(0x3A03, "SetAbsClamp", "Set absolute clamp"),
            ToolFunction(0x3B03, "GetAbsClamp", "Get absolute clamp"),
            ToolFunction(0x3C03, "SysBeep2", "System beep (extended)"),
        ],
    ),

    ToolSet(
        number=0x04,
        name="QuickDraw II",
        short_name="QDN",
        description="Graphics drawing and port management",
        functions=[
            ToolFunction(0x0104, "QDBootInit", "Boot initialization"),
            ToolFunction(0x0204, "QDStartUp", "Start up QuickDraw"),
            ToolFunction(0x0304, "QDShutDown", "Shut down QuickDraw"),
            ToolFunction(0x0404, "QDVersion", "Get QuickDraw version"),
            ToolFunction(0x0504, "QDReset", "Reset QuickDraw"),
            ToolFunction(0x0604, "QDStatus", "Get QuickDraw status"),
            ToolFunction(0x0B04, "GetStandardSCB", "Get standard SCB"),
            ToolFunction(0x0C04, "InitColorTable", "Initialize color table"),
            ToolFunction(0x0D04, "SetColorTable", "Set color table"),
            ToolFunction(0x0E04, "GetColorTable", "Get color table"),
            ToolFunction(0x0F04, "SetColorEntry", "Set color entry"),
            ToolFunction(0x1004, "GetColorEntry", "Get color entry"),
            ToolFunction(0x1104, "SetSCB", "Set SCB"),
            ToolFunction(0x1204, "GetSCB", "Get SCB"),
            ToolFunction(0x1304, "SetAllSCBs", "Set all SCBs"),
            ToolFunction(0x1404, "ClearScreen", "Clear screen"),
            ToolFunction(0x1504, "SetMasterSCB", "Set master SCB"),
            ToolFunction(0x1604, "GetMasterSCB", "Get master SCB"),
            ToolFunction(0x1704, "OpenPort", "Open graphics port"),
            ToolFunction(0x1804, "InitPort", "Initialize port"),
            ToolFunction(0x1904, "ClosePort", "Close port"),
            ToolFunction(0x1A04, "SetPort", "Set current port"),
            ToolFunction(0x1B04, "GetPort", "Get current port"),
            ToolFunction(0x1C04, "SetPortLoc", "Set port location"),
            ToolFunction(0x1D04, "GetPortLoc", "Get port location"),
            ToolFunction(0x1E04, "SetPortRect", "Set port rect"),
            ToolFunction(0x1F04, "GetPortRect", "Get port rect"),
            ToolFunction(0x2004, "SetPortSize", "Set port size"),
            ToolFunction(0x8904, "MoveTo", "Move pen to position"),
            ToolFunction(0x8A04, "Move", "Move pen relative"),
            ToolFunction(0x8B04, "LineTo", "Draw line to position"),
            ToolFunction(0x8C04, "Line", "Draw line relative"),
        ],
    ),

    ToolSet(
        number=0x05,
        name="Desk Manager",
        short_name="DSKTN",
        description="Manages desk accessories",
        functions=[
            ToolFunction(0x0105, "DeskBootInit", "Boot initialization"),
            ToolFunction(0x0205, "DeskStartUp", "Start up Desk Manager"),
            ToolFunction(0x0305, "DeskShutDown", "Shut down Desk Manager"),
            ToolFunction(0x0405, "DeskVersion", "Get Desk Manager version"),
            ToolFunction(0x0505, "DeskReset", "Reset Desk Manager"),
            ToolFunction(0x0605, "DeskStatus", "Get Desk Manager status"),
            ToolFunction(0x0905, "SaveScrn", "Save screen"),
            ToolFunction(0x0A05, "RestScrn", "Restore screen"),
            ToolFunction(0x0B05, "InstallNDA", "Install NDA"),
            ToolFunction(0x0C05, "InstallCDA", "Install CDA"),
            ToolFunction(0x0D05, "ChooseCDA", "Choose CDA menu"),
            ToolFunction(0x0E05, "SetDAStrPtr", "Set DA string pointer"),
            ToolFunction(0x0F05, "GetDAStrPtr", "Get DA string pointer"),
            ToolFunction(0x1005, "OpenNDA", "Open NDA"),
            ToolFunction(0x1105, "CloseNDA", "Close NDA"),
            ToolFunction(0x1205, "SystemClick", "System click handler"),
            ToolFunction(0x1305, "SystemEdit", "System edit handler"),
            ToolFunction(0x1405, "SystemTask", "System task handler"),
            ToolFunction(0x1505, "SystemEvent", "System event handler"),
            ToolFunction(0x1605, "GetNumNDAs", "Get number of NDAs"),
            ToolFunction(0x1705, "CloseNDAByWinPtr", "Close NDA by window"),
            ToolFunction(0x1805, "CloseAllNDAs", "Close all NDAs"),
            ToolFunction(0x1905, "FixAppleMenu", "Fix Apple menu"),
            ToolFunction(0x1A05, "AddToRunQ", "Add to run queue"),
            ToolFunction(0x1B05, "RemoveFromRunQ", "Remove from run queue"),
            ToolFunction(0x1C05, "RemoveCDA", "Remove CDA"),
            ToolFunction(0x1D05, "RemoveNDA", "Remove NDA"),
            ToolFunction(0x1E05, "GetDeskAccInfo", "Get desk accessory info"),
            ToolFunction(0x1F05, "CallDeskAcc", "Call desk accessory"),
            ToolFunction(0x2005, "GetDeskGlobal", "Get desk global"),
            ToolFunction(0x2105, "SetDeskGlobal", "Set desk global"),
        ],
    ),

    ToolSet(
        number=0x06,
        name="Event Manager",
        short_name="EMN",
        description="Manages events and user input",
        functions=[
            ToolFunction(0x0106, "EMBootInit", "Boot initialization"),
            ToolFunction(0x0206, "EMStartUp", "Start up Event Manager"),
            ToolFunction(0x0306, "EMShutDown", "Shut down Event Manager"),
            ToolFunction(0x0406, "EMVersion", "Get Event Manager version"),
            ToolFunction(0x0506, "EMReset", "Reset Event Manager"),
            ToolFunction(0x0606, "EMStatus", "Get Event Manager status"),
            ToolFunction(0x0906, "DoWindows", "Do windows"),
            ToolFunction(0x0A06, "GetNextEvent", "Get next event"),
            ToolFunction(0x0B06, "EventAvail", "Check event available"),
            ToolFunction(0x0C06, "GetMouse", "Get mouse position"),
            ToolFunction(0x0D06, "Button", "Check button state"),
            ToolFunction(0x0E06, "StillDown", "Check button still down"),
            ToolFunction(0x0F06, "WaitMouseUp", "Wait for mouse up"),
            ToolFunction(0x1006, "TickCount", "Get tick count"),
            ToolFunction(0x1106, "GetDblTime", "Get double-click time"),
            ToolFunction(0x1206, "GetCaretTime", "Get caret blink time"),
            ToolFunction(0x1306, "SetSwitch", "Set switch event"),
            ToolFunction(0x1406, "PostEvent", "Post event"),
            ToolFunction(0x1506, "FlushEvents", "Flush events"),
            ToolFunction(0x1606, "GetOSEvent", "Get OS event"),
            ToolFunction(0x1706, "OSEventAvail", "Check OS event available"),
            ToolFunction(0x1806, "SetEventMask", "Set event mask"),
            ToolFunction(0x1906, "FakeMouse", "Fake mouse event"),
            ToolFunction(0x1A06, "SetAutoKeyLimit", "Set auto-key limit"),
            ToolFunction(0x1B06, "GetKeyTranslation", "Get key translation"),
            ToolFunction(0x1C06, "SetKeyTranslation", "Set key translation"),
        ],
    ),

    ToolSet(
        number=0x0B,
        name="Integer Math",
        short_name="IMN",
        description="Integer arithmetic operations",
        functions=[
            ToolFunction(0x010B, "IMBootInit", "Boot initialization"),
            ToolFunction(0x020B, "IMStartUp", "Start up Integer Math"),
            ToolFunction(0x030B, "IMShutDown", "Shut down Integer Math"),
            ToolFunction(0x040B, "IMVersion", "Get Integer Math version"),
            ToolFunction(0x050B, "IMReset", "Reset Integer Math"),
            ToolFunction(0x060B, "IMStatus", "Get Integer Math status"),
            ToolFunction(0x090B, "Multiply", "16-bit multiply"),
            ToolFunction(0x0A0B, "SDivide", "Signed divide"),
            ToolFunction(0x0B0B, "UDivide", "Unsigned divide"),
            ToolFunction(0x0C0B, "LongMul", "32-bit multiply"),
            ToolFunction(0x0D0B, "LongDivide", "32-bit divide"),
            ToolFunction(0x0E0B, "FixRatio", "Fixed-point ratio"),
            ToolFunction(0x0F0B, "FixMul", "Fixed-point multiply"),
            ToolFunction(0x100B, "FracMul", "Fractional multiply"),
            ToolFunction(0x110B, "FixDiv", "Fixed-point divide"),
            ToolFunction(0x120B, "FracDiv", "Fractional divide"),
            ToolFunction(0x130B, "FixRound", "Fixed-point round"),
            ToolFunction(0x140B, "FracSqrt", "Fractional square root"),
            ToolFunction(0x150B, "FracCos", "Fractional cosine"),
            ToolFunction(0x160B, "FracSin", "Fractional sine"),
            ToolFunction(0x170B, "FixATan2", "Fixed-point arctangent"),
            ToolFunction(0x180B, "HiWord", "Get high word"),
            ToolFunction(0x190B, "LoWord", "Get low word"),
            ToolFunction(0x1A0B, "Long2Fix", "Long to fixed-point"),
            ToolFunction(0x1B0B, "Fix2Long", "Fixed-point to long"),
            ToolFunction(0x1C0B, "Fix2Frac", "Fixed to fractional"),
            ToolFunction(0x1D0B, "Frac2Fix", "Fractional to fixed"),
            ToolFunction(0x1E0B, "Fix2X", "Fixed to extended"),
            ToolFunction(0x1F0B, "Frac2X", "Fractional to extended"),
            ToolFunction(0x200B, "X2Fix", "Extended to fixed"),
            ToolFunction(0x210B, "X2Frac", "Extended to fractional"),
            ToolFunction(0x220B, "Int2Hex", "Integer to hex string"),
            ToolFunction(0x230B, "Long2Hex", "Long to hex string"),
            ToolFunction(0x240B, "Hex2Int", "Hex string to integer"),
            ToolFunction(0x250B, "Hex2Long", "Hex string to long"),
            ToolFunction(0x260B, "Int2Dec", "Integer to decimal string"),
            ToolFunction(0x270B, "Long2Dec", "Long to decimal string"),
            ToolFunction(0x280B, "Dec2Int", "Decimal string to integer"),
            ToolFunction(0x290B, "Dec2Long", "Decimal string to long"),
        ],
    ),

    ToolSet(
        number=0x0D,
        name="RAM Disk",
        short_name="RDN",
        description="RAM disk driver",
        functions=[
            ToolFunction(0x010D, "RAMBootInit", "Boot initialization"),
            ToolFunction(0x020D, "RAMStartUp", "Start up RAM Disk"),
            ToolFunction(0x030D, "RAMShutDown", "Shut down RAM Disk"),
            ToolFunction(0x040D, "RAMVersion", "Get RAM Disk version"),
            ToolFunction(0x050D, "RAMReset", "Reset RAM Disk"),
            ToolFunction(0x060D, "RAMStatus", "Get RAM Disk status"),
            ToolFunction(0x0A0D, "DoProtocolConverter", "Do protocol converter"),
            ToolFunction(0x0B0D, "SetRAMDiskSize", "Set RAM disk size"),
            ToolFunction(0x0C0D, "GetRAMDiskSize", "Get RAM disk size"),
        ],
    ),
]


# ============================================================================
# Tool Number Constants from Source
# ============================================================================

# Tool set number constants (as used in source code)
TLN = 0x01    # Tool Locator
MMN = 0x02    # Memory Manager
MTN = 0x03    # Miscellaneous Tools
QDN = 0x04    # QuickDraw II
DSKTN = 0x05  # Desk Manager
EMN = 0x06    # Event Manager
IMN = 0x0B    # Integer Math
RDN = 0x0D    # RAM Disk

# Function number constants from Firmware.Equates.aii
RTHFN = 0x0D   # Read Time Hex (Misc Tools)
WTHFN = 0x0E   # Write Time Hex
RATFN = 0x0F   # Read ASCII Time
DPCN = 0x0A    # Do Protocol Converter (RAM Disk)
SRDSZN = 0x0B  # Set RAM Disk Size
GRDSZN = 0x0C  # Get RAM Disk Size
FMEMN = 0x1B   # Free Memory (Memory Manager)
TMEMN = 0x1D   # Total Memory
ACTFN = 0x06   # Active (Event Manager)
GNEFN = 0x0A   # Get Next Event
EAFN = 0x0B    # Event Available
LONGMUL = 0x0C     # Long Multiply (Integer Math)
LONGDIV = 0x0D     # Long Divide
LONG2DEC = 0x27    # Long to Decimal
DEC2LONG = 0x29    # Decimal to Long
SVESCRNFN = 0x09   # Save Screen (Desk Manager)
RSTSCRNFN = 0x0A   # Restore Screen
SETHEART = 0x1203  # Set Heartbeat (Misc Tools)
DELHEART = 0x1303  # Delete Heartbeat
INSTALLCDA = 0x0F05  # Install CDA (Desk Manager)


# ============================================================================
# Build Lookup Tables
# ============================================================================

TOOLS_BY_NUMBER: dict[int, ToolSet] = {t.number: t for t in TOOL_SETS}
FUNCTIONS_BY_NUMBER: dict[int, ToolFunction] = {}

for tool in TOOL_SETS:
    for func in tool.functions:
        FUNCTIONS_BY_NUMBER[func.number] = func


# ============================================================================
# Public API
# ============================================================================

def get_tool(number: int) -> Optional[ToolSet]:
    """Get tool set definition by number.

    Args:
        number: Tool number (1-255).

    Returns:
        ToolSet if known, None otherwise.
    """
    return TOOLS_BY_NUMBER.get(number)


def get_function(number: int) -> Optional[ToolFunction]:
    """Get function definition by full number.

    Args:
        number: Full function number (e.g., $0902).

    Returns:
        ToolFunction if known, None otherwise.
    """
    return FUNCTIONS_BY_NUMBER.get(number)


def get_function_name(number: int) -> str:
    """Get function name or formatted number.

    Args:
        number: Full function number.

    Returns:
        Function name or "$XXXX" format.
    """
    func = get_function(number)
    if func:
        return func.name
    return f"${number:04X}"


def decode_tool_call(number: int) -> str:
    """Decode a tool call number to human-readable string.

    Args:
        number: Full function number.

    Returns:
        Description like "NewHandle (Memory Manager $0902)".
    """
    func = get_function(number)
    if func:
        tool = get_tool(func.tool_number)
        tool_name = tool.name if tool else f"Tool ${func.tool_number:02X}"
        return f"{func.name} ({tool_name} ${number:04X})"

    tool_num = number & 0xFF
    func_idx = (number >> 8) & 0xFF
    tool = get_tool(tool_num)
    if tool:
        return f"Function ${func_idx:02X} of {tool.name}"
    return f"${number:04X}"


def get_all_tools() -> list[ToolSet]:
    """Get all defined tool sets.

    Returns:
        List of all ToolSet definitions.
    """
    return list(TOOL_SETS)


def get_functions_for_tool(tool_number: int) -> list[ToolFunction]:
    """Get all functions for a tool number.

    Args:
        tool_number: Tool number.

    Returns:
        List of ToolFunction definitions.
    """
    tool = get_tool(tool_number)
    if tool:
        return tool.functions
    return []
