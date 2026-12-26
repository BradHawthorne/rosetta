"""Apple IIGS Toolbox Reference Data.

Centralized, authoritative source for toolbox tool numbers, names,
function definitions, and bank assignments.

This module consolidates toolbox data that was previously duplicated
across ai_context_analyzer.py and dependency_graph.py.
"""

from dataclasses import dataclass, field
from typing import Dict, List, Optional, Tuple


@dataclass
class ToolFunction:
    """Definition of a toolbox function."""
    number: int
    name: str
    description: str = ""
    param_count: int = 0
    result_size: int = 0  # Bytes returned on stack


@dataclass
class ToolDefinition:
    """Complete definition of a toolbox tool."""
    number: int
    name: str
    short_name: str  # Abbreviated name for UI
    primary_bank: str
    extension_banks: List[str] = field(default_factory=list)
    functions: Dict[int, ToolFunction] = field(default_factory=dict)
    dependencies: List[int] = field(default_factory=list)


# ============================================================================
# Toolbox Tool Definitions
# ============================================================================

TOOLS: Dict[int, ToolDefinition] = {
    0x01: ToolDefinition(
        number=0x01,
        name="Tool Locator",
        short_name="Tool Locator",
        primary_bank="FE",
        extension_banks=["FD"],
        dependencies=[],
        functions={
            0x01: ToolFunction(0x01, "TLBootInit", "Boot-time initialization"),
            0x02: ToolFunction(0x02, "TLStartUp", "Start up Tool Locator"),
            0x03: ToolFunction(0x03, "TLShutDown", "Shut down Tool Locator"),
            0x04: ToolFunction(0x04, "TLVersion", "Get version number"),
            0x05: ToolFunction(0x05, "TLReset", "Reset Tool Locator"),
            0x06: ToolFunction(0x06, "TLStatus", "Get status"),
            0x09: ToolFunction(0x09, "LoadTools", "Load multiple tools"),
            0x0A: ToolFunction(0x0A, "LoadOneTool", "Load a single tool"),
            0x0B: ToolFunction(0x0B, "UnloadOneTool", "Unload a single tool"),
            0x0C: ToolFunction(0x0C, "TLMountVolume", "Mount a volume"),
            0x0D: ToolFunction(0x0D, "TLTextMountVolume", "Text mount dialog"),
            0x0E: ToolFunction(0x0E, "GetFuncPtr", "Get function pointer"),
            0x0F: ToolFunction(0x0F, "GetWAP", "Get work area pointer"),
            0x10: ToolFunction(0x10, "SetWAP", "Set work area pointer"),
            0x11: ToolFunction(0x11, "GetTSPtr", "Get tool set pointer"),
            0x12: ToolFunction(0x12, "SetTSPtr", "Set tool set pointer"),
            0x13: ToolFunction(0x13, "GetBootVol", "Get boot volume name"),
            0x14: ToolFunction(0x14, "StartUpTools", "Start up multiple tools"),
            0x15: ToolFunction(0x15, "ShutDownTools", "Shut down multiple tools"),
            0x16: ToolFunction(0x16, "RestoreTextState", "Restore text state"),
            0x17: ToolFunction(0x17, "SaveTextState", "Save text state"),
            0x18: ToolFunction(0x18, "MessageCenter", "Message center dispatch"),
        },
    ),
    0x02: ToolDefinition(
        number=0x02,
        name="Memory Manager",
        short_name="Memory Mgr",
        primary_bank="FC",
        dependencies=[0x01],
        functions={
            0x01: ToolFunction(0x01, "MMBootInit", "Boot-time initialization"),
            0x02: ToolFunction(0x02, "MMStartUp", "Start up Memory Manager"),
            0x03: ToolFunction(0x03, "MMShutDown", "Shut down Memory Manager"),
            0x04: ToolFunction(0x04, "MMVersion", "Get version number"),
            0x05: ToolFunction(0x05, "MMReset", "Reset Memory Manager"),
            0x06: ToolFunction(0x06, "MMStatus", "Get status"),
            0x09: ToolFunction(0x09, "NewHandle", "Allocate new handle", 4, 4),
            0x0A: ToolFunction(0x0A, "DisposeHandle", "Dispose handle", 4, 0),
            0x0B: ToolFunction(0x0B, "DisposeAll", "Dispose all user handles"),
            0x0C: ToolFunction(0x0C, "PurgeHandle", "Purge handle"),
            0x0D: ToolFunction(0x0D, "PurgeAll", "Purge all purgeable handles"),
            0x0E: ToolFunction(0x0E, "GetHandleSize", "Get handle size", 4, 4),
            0x0F: ToolFunction(0x0F, "SetHandleSize", "Set handle size"),
            0x10: ToolFunction(0x10, "FindHandle", "Find handle for pointer"),
            0x11: ToolFunction(0x11, "FreeMem", "Get free memory size"),
            0x12: ToolFunction(0x12, "MaxBlock", "Get largest free block"),
            0x13: ToolFunction(0x13, "TotalMem", "Get total memory"),
            0x14: ToolFunction(0x14, "CheckHandle", "Verify handle validity"),
            0x15: ToolFunction(0x15, "CompactMem", "Compact memory"),
            0x18: ToolFunction(0x18, "HLock", "Lock handle"),
            0x19: ToolFunction(0x19, "HLockAll", "Lock all handles"),
            0x1A: ToolFunction(0x1A, "HUnlock", "Unlock handle"),
            0x1B: ToolFunction(0x1B, "HUnlockAll", "Unlock all handles"),
            0x1C: ToolFunction(0x1C, "SetPurge", "Set purge level"),
            0x1D: ToolFunction(0x1D, "SetPurgeAll", "Set purge level for all"),
            0x1F: ToolFunction(0x1F, "PtrToHand", "Copy pointer to new handle"),
            0x20: ToolFunction(0x20, "HandToPtr", "Copy handle to pointer"),
            0x21: ToolFunction(0x21, "HandToHand", "Copy handle to new handle"),
            0x22: ToolFunction(0x22, "BlockMove", "Copy memory block"),
            0x28: ToolFunction(0x28, "ReallocHandle", "Reallocate handle"),
            0x29: ToolFunction(0x29, "RestoreHandle", "Restore purged handle"),
            0x2E: ToolFunction(0x2E, "AddToOOMQueue", "Add to out-of-memory queue"),
            0x2F: ToolFunction(0x2F, "RemoveFromOOMQueue", "Remove from OOM queue"),
        },
    ),
    0x03: ToolDefinition(
        number=0x03,
        name="Misc Tools",
        short_name="Misc Tools",
        primary_bank="FE",
        extension_banks=["FC"],
        dependencies=[0x01, 0x02],
        functions={
            0x01: ToolFunction(0x01, "MTBootInit", "Boot-time initialization"),
            0x02: ToolFunction(0x02, "MTStartUp", "Start up Misc Tools"),
            0x03: ToolFunction(0x03, "MTShutDown", "Shut down Misc Tools"),
            0x09: ToolFunction(0x09, "WriteBRam", "Write battery RAM"),
            0x0A: ToolFunction(0x0A, "ReadBRam", "Read battery RAM"),
            0x0B: ToolFunction(0x0B, "WriteBParam", "Write battery parameter"),
            0x0C: ToolFunction(0x0C, "ReadBParam", "Read battery parameter"),
            0x0D: ToolFunction(0x0D, "ReadTimeHex", "Read time in hex"),
            0x0E: ToolFunction(0x0E, "WriteTimeHex", "Write time in hex"),
            0x0F: ToolFunction(0x0F, "ReadAsciiTime", "Read time as ASCII"),
            0x10: ToolFunction(0x10, "SetVector", "Set interrupt vector"),
            0x11: ToolFunction(0x11, "GetVector", "Get interrupt vector"),
            0x12: ToolFunction(0x12, "SetHeartBeat", "Set heartbeat task"),
            0x13: ToolFunction(0x13, "DelHeartBeat", "Delete heartbeat task"),
            0x14: ToolFunction(0x14, "ClrHeartBeat", "Clear all heartbeat tasks"),
            0x15: ToolFunction(0x15, "SysFailMgr", "System failure manager"),
            0x16: ToolFunction(0x16, "GetAddr", "Get address from table"),
            0x17: ToolFunction(0x17, "ReadMouse", "Read mouse position"),
            0x19: ToolFunction(0x19, "FWEntry", "Firmware entry point"),
            0x1A: ToolFunction(0x1A, "GetTick", "Get tick count"),
            0x1B: ToolFunction(0x1B, "PackBytes", "Pack byte array"),
            0x1C: ToolFunction(0x1C, "UnpackBytes", "Unpack byte array"),
            0x1D: ToolFunction(0x1D, "Munger", "String manipulation"),
            0x24: ToolFunction(0x24, "SetInterruptState", "Set interrupt state"),
            0x25: ToolFunction(0x25, "GetInterruptState", "Get interrupt state"),
            0x26: ToolFunction(0x26, "GetIntStateRecSize", "Get state record size"),
        },
    ),
    0x04: ToolDefinition(
        number=0x04,
        name="QuickDraw II",
        short_name="QuickDraw",
        primary_bank="FE",
        dependencies=[0x01, 0x02],
        functions={
            0x01: ToolFunction(0x01, "QDBootInit", "Boot-time initialization"),
            0x02: ToolFunction(0x02, "QDStartUp", "Start up QuickDraw"),
            0x03: ToolFunction(0x03, "QDShutDown", "Shut down QuickDraw"),
            0x04: ToolFunction(0x04, "QDVersion", "Get version number"),
            0x09: ToolFunction(0x09, "SetPort", "Set current port"),
            0x0A: ToolFunction(0x0A, "GetPort", "Get current port"),
            0x0B: ToolFunction(0x0B, "InitPort", "Initialize port"),
            0x0C: ToolFunction(0x0C, "OpenPort", "Open graphics port"),
            0x0D: ToolFunction(0x0D, "ClosePort", "Close graphics port"),
            0x38: ToolFunction(0x38, "DrawChar", "Draw a character"),
            0x39: ToolFunction(0x39, "DrawString", "Draw a string"),
            0x3A: ToolFunction(0x3A, "DrawCString", "Draw C string"),
        },
    ),
    0x05: ToolDefinition(
        number=0x05,
        name="Desk Manager",
        short_name="Desk Mgr",
        primary_bank="FE",
        dependencies=[0x01, 0x02, 0x04],
    ),
    0x06: ToolDefinition(
        number=0x06,
        name="Event Manager",
        short_name="Event Mgr",
        primary_bank="FE",
        dependencies=[0x01, 0x02, 0x09],
        functions={
            0x02: ToolFunction(0x02, "EMStartUp", "Start up Event Manager"),
            0x03: ToolFunction(0x03, "EMShutDown", "Shut down Event Manager"),
            0x06: ToolFunction(0x06, "GetNextEvent", "Get next event", 2, 2),
            0x07: ToolFunction(0x07, "EventAvail", "Check event available"),
            0x08: ToolFunction(0x08, "GetMouse", "Get mouse position"),
            0x09: ToolFunction(0x09, "Button", "Check mouse button"),
            0x0A: ToolFunction(0x0A, "StillDown", "Check button still down"),
            0x0B: ToolFunction(0x0B, "WaitMouseUp", "Wait for button release"),
            0x0C: ToolFunction(0x0C, "PostEvent", "Post an event"),
            0x0D: ToolFunction(0x0D, "FlushEvents", "Flush event queue"),
            0x0E: ToolFunction(0x0E, "GetCaretTime", "Get caret blink time"),
            0x0F: ToolFunction(0x0F, "SetEventMask", "Set event mask"),
            0x11: ToolFunction(0x11, "SetAutoKeyLimit", "Set auto-key limit"),
            0x14: ToolFunction(0x14, "GetKeyTranslation", "Get key translation"),
            0x15: ToolFunction(0x15, "SetKeyTranslation", "Set key translation"),
        },
    ),
    0x07: ToolDefinition(
        number=0x07,
        name="Scheduler",
        short_name="Scheduler",
        primary_bank="FC",
        dependencies=[0x01, 0x02],
    ),
    0x08: ToolDefinition(
        number=0x08,
        name="Sound Manager",
        short_name="Sound Mgr",
        primary_bank="FC",
        dependencies=[0x01, 0x02],
        functions={
            0x02: ToolFunction(0x02, "SoundStartUp", "Start up Sound Manager"),
            0x03: ToolFunction(0x03, "SoundShutDown", "Shut down Sound Manager"),
            0x09: ToolFunction(0x09, "FFStartSound", "Start free-form sound"),
            0x0A: ToolFunction(0x0A, "FFStopSound", "Stop free-form sound"),
            0x0B: ToolFunction(0x0B, "FFSoundStatus", "Get sound status"),
            0x0C: ToolFunction(0x0C, "FFGeneratorStatus", "Get generator status"),
            0x0D: ToolFunction(0x0D, "ReadRamBlock", "Read DOC RAM"),
            0x0E: ToolFunction(0x0E, "WriteRamBlock", "Write DOC RAM"),
            0x0F: ToolFunction(0x0F, "SetSoundMIRQV", "Set sound interrupt vector"),
            0x10: ToolFunction(0x10, "FFSoundDoneStatus", "Check sound done"),
            0x11: ToolFunction(0x11, "FFSetUpSound", "Set up sound parameters"),
            0x12: ToolFunction(0x12, "FFStartPlaying", "Start playing sound"),
            0x13: ToolFunction(0x13, "SetUserSoundIRQV", "Set user IRQ vector"),
            0x14: ToolFunction(0x14, "GetTableAddress", "Get wave table address"),
            0x15: ToolFunction(0x15, "GetSoundVolume", "Get sound volume"),
            0x16: ToolFunction(0x16, "SetSoundVolume", "Set sound volume"),
        },
    ),
    0x09: ToolDefinition(
        number=0x09,
        name="ADB Manager",
        short_name="ADB Mgr",
        primary_bank="FC",
        dependencies=[0x01, 0x02],
    ),
    0x0A: ToolDefinition(
        number=0x0A,
        name="SANE",
        short_name="SANE",
        primary_bank="FC",
        dependencies=[0x01, 0x02],
    ),
    0x0B: ToolDefinition(
        number=0x0B,
        name="Integer Math",
        short_name="Int Math",
        primary_bank="FE",
        dependencies=[0x01, 0x02],
    ),
    0x0C: ToolDefinition(
        number=0x0C,
        name="Text Tools",
        short_name="Text Tools",
        primary_bank="FE",
        dependencies=[0x01, 0x02],
    ),
    0x0E: ToolDefinition(
        number=0x0E,
        name="Window Manager",
        short_name="Window Mgr",
        primary_bank="FD",
        dependencies=[0x01, 0x02, 0x04, 0x06],
        functions={
            0x02: ToolFunction(0x02, "WindStartUp", "Start up Window Manager"),
            0x03: ToolFunction(0x03, "WindShutDown", "Shut down Window Manager"),
            0x09: ToolFunction(0x09, "NewWindow", "Create new window"),
            0x0A: ToolFunction(0x0A, "CloseWindow", "Close window"),
            0x0B: ToolFunction(0x0B, "DisposeWindow", "Dispose window"),
            0x0C: ToolFunction(0x0C, "SelectWindow", "Select window"),
            0x0D: ToolFunction(0x0D, "HideWindow", "Hide window"),
            0x0E: ToolFunction(0x0E, "ShowWindow", "Show window"),
            0x0F: ToolFunction(0x0F, "GetWRefCon", "Get reference constant"),
            0x10: ToolFunction(0x10, "SetWRefCon", "Set reference constant"),
            0x11: ToolFunction(0x11, "GetWKind", "Get window kind"),
            0x12: ToolFunction(0x12, "BeginUpdate", "Begin update"),
            0x13: ToolFunction(0x13, "EndUpdate", "End update"),
            0x14: ToolFunction(0x14, "FindWindow", "Find window at point"),
        },
    ),
    0x0F: ToolDefinition(
        number=0x0F,
        name="Menu Manager",
        short_name="Menu Mgr",
        primary_bank="FD",
        dependencies=[0x01, 0x02, 0x04, 0x0E],
        functions={
            0x02: ToolFunction(0x02, "MenuStartUp", "Start up Menu Manager"),
            0x03: ToolFunction(0x03, "MenuShutDown", "Shut down Menu Manager"),
            0x09: ToolFunction(0x09, "NewMenu", "Create new menu"),
            0x0A: ToolFunction(0x0A, "DisposeMenu", "Dispose menu"),
            0x0B: ToolFunction(0x0B, "InsertMenu", "Insert menu"),
            0x0C: ToolFunction(0x0C, "DeleteMenu", "Delete menu"),
            0x0D: ToolFunction(0x0D, "InsertMItem", "Insert menu item"),
            0x0E: ToolFunction(0x0E, "DeleteMItem", "Delete menu item"),
            0x13: ToolFunction(0x13, "MenuSelect", "Handle menu selection"),
            0x14: ToolFunction(0x14, "HiliteMenu", "Highlight menu"),
            0x15: ToolFunction(0x15, "DrawMenuBar", "Draw menu bar"),
        },
    ),
    0x10: ToolDefinition(
        number=0x10,
        name="Control Manager",
        short_name="Control Mgr",
        primary_bank="FD",
        dependencies=[0x01, 0x02, 0x04, 0x0E],
        functions={
            0x02: ToolFunction(0x02, "CtlStartUp", "Start up Control Manager"),
            0x03: ToolFunction(0x03, "CtlShutDown", "Shut down Control Manager"),
            0x09: ToolFunction(0x09, "NewControl", "Create new control"),
            0x0A: ToolFunction(0x0A, "DisposeControl", "Dispose control"),
            0x0B: ToolFunction(0x0B, "KillControls", "Kill all controls"),
            0x10: ToolFunction(0x10, "FindControl", "Find control at point"),
            0x11: ToolFunction(0x11, "TrackControl", "Track control"),
            0x12: ToolFunction(0x12, "MoveControl", "Move control"),
            0x13: ToolFunction(0x13, "DragControl", "Drag control"),
        },
    ),
    0x11: ToolDefinition(
        number=0x11,
        name="System Loader",
        short_name="Sys Loader",
        primary_bank="FC",
        dependencies=[0x01, 0x02],
    ),
    0x12: ToolDefinition(
        number=0x12,
        name="QuickDraw Aux",
        short_name="QDAux",
        primary_bank="FE",
        dependencies=[0x01, 0x02, 0x04],
    ),
    0x13: ToolDefinition(
        number=0x13,
        name="Print Manager",
        short_name="Print Mgr",
        primary_bank="FC",
        dependencies=[0x01, 0x02, 0x04],
    ),
    0x14: ToolDefinition(
        number=0x14,
        name="LineEdit",
        short_name="LineEdit",
        primary_bank="FC",
        dependencies=[0x01, 0x02, 0x04],
    ),
    0x15: ToolDefinition(
        number=0x15,
        name="Dialog Manager",
        short_name="Dialog Mgr",
        primary_bank="FC",
        dependencies=[0x01, 0x02, 0x04, 0x0E, 0x10, 0x14],
        functions={
            0x02: ToolFunction(0x02, "DialogStartUp", "Start up Dialog Manager"),
            0x03: ToolFunction(0x03, "DialogShutDown", "Shut down Dialog Manager"),
            0x09: ToolFunction(0x09, "NewModalDialog", "Create modal dialog"),
            0x0A: ToolFunction(0x0A, "NewModelessDialog", "Create modeless dialog"),
            0x0B: ToolFunction(0x0B, "CloseDialog", "Close dialog"),
            0x0C: ToolFunction(0x0C, "DisposeDialog", "Dispose dialog"),
            0x0D: ToolFunction(0x0D, "GetNewModalDialog", "Get new modal dialog"),
            0x0E: ToolFunction(0x0E, "GetNewModelessDialog", "Get new modeless dialog"),
            0x0F: ToolFunction(0x0F, "ModalDialog", "Run modal dialog loop"),
            0x10: ToolFunction(0x10, "IsDialogEvent", "Check if dialog event"),
            0x11: ToolFunction(0x11, "DialogSelect", "Handle dialog selection"),
        },
    ),
    0x16: ToolDefinition(
        number=0x16,
        name="Scrap Manager",
        short_name="Scrap Mgr",
        primary_bank="FC",
        dependencies=[0x01, 0x02],
    ),
    0x17: ToolDefinition(
        number=0x17,
        name="Standard File",
        short_name="Std File",
        primary_bank="FC",
        dependencies=[0x01, 0x02, 0x04, 0x15],
    ),
    0x18: ToolDefinition(
        number=0x18,
        name="Disk Utilities",
        short_name="Disk Util",
        primary_bank="FC",
        dependencies=[0x01, 0x02],
    ),
    0x19: ToolDefinition(
        number=0x19,
        name="Note Synthesizer",
        short_name="Note Synth",
        primary_bank="FD",
        dependencies=[0x01, 0x02, 0x08],
    ),
    0x1A: ToolDefinition(
        number=0x1A,
        name="Note Sequencer",
        short_name="Note Seq",
        primary_bank="FD",
        dependencies=[0x01, 0x02, 0x08, 0x19],
    ),
    0x1B: ToolDefinition(
        number=0x1B,
        name="Font Manager",
        short_name="Font Mgr",
        primary_bank="FC",
        dependencies=[0x01, 0x02, 0x04],
    ),
    0x1C: ToolDefinition(
        number=0x1C,
        name="List Manager",
        short_name="List Mgr",
        primary_bank="FC",
        dependencies=[0x01, 0x02, 0x04, 0x10],
    ),
    0x1D: ToolDefinition(
        number=0x1D,
        name="ACE",
        short_name="ACE",
        primary_bank="FC",
        dependencies=[0x01, 0x02],
    ),
    0x1E: ToolDefinition(
        number=0x1E,
        name="Resource Manager",
        short_name="Resource Mgr",
        primary_bank="FC",
        dependencies=[0x01, 0x02],
    ),
    0x1F: ToolDefinition(
        number=0x1F,
        name="MIDI Tools",
        short_name="MIDI Tools",
        primary_bank="FD",
        dependencies=[0x01, 0x02, 0x08],
    ),
    0x20: ToolDefinition(
        number=0x20,
        name="Video Overlay",
        short_name="Video Overlay",
        primary_bank="FD",
        dependencies=[0x01, 0x02, 0x04],
    ),
    0x21: ToolDefinition(
        number=0x21,
        name="TextEdit",
        short_name="TextEdit",
        primary_bank="FC",
        dependencies=[0x01, 0x02, 0x04, 0x10, 0x16],
    ),
    0x22: ToolDefinition(
        number=0x22,
        name="TCP/IP",
        short_name="TCP/IP",
        primary_bank="FC",
        dependencies=[0x01, 0x02],
    ),
    0x23: ToolDefinition(
        number=0x23,
        name="Animation",
        short_name="Animation",
        primary_bank="FD",
        dependencies=[0x01, 0x02, 0x04],
    ),
}


# ============================================================================
# Public API
# ============================================================================

def get_tool(tool_num: int) -> Optional[ToolDefinition]:
    """Get tool definition by number."""
    return TOOLS.get(tool_num)


def get_tool_name(tool_num: int, short: bool = False) -> str:
    """Get tool name by number.

    Args:
        tool_num: Tool number (0x01-0x23).
        short: If True, return abbreviated name.

    Returns:
        Tool name or "Tool $XX" if unknown.
    """
    tool = TOOLS.get(tool_num)
    if tool:
        return tool.short_name if short else tool.name
    return f"Tool ${tool_num:02X}"


def get_function_name(tool_num: int, func_num: int) -> str:
    """Get function name for a tool call.

    Args:
        tool_num: Tool number.
        func_num: Function number.

    Returns:
        Function name or "Function $XX" if unknown.
    """
    tool = TOOLS.get(tool_num)
    if tool and func_num in tool.functions:
        return tool.functions[func_num].name
    return f"Function ${func_num:02X}"


def decode_tool_call(tool_word: int) -> str:
    """Decode a toolbox call word to human-readable string.

    Args:
        tool_word: Combined tool/function word (high byte = tool, low byte = function).

    Returns:
        Formatted string like "Window Manager: WindShutDown ($0E03)"
    """
    tool_num = (tool_word >> 8) & 0xFF
    func_num = tool_word & 0xFF

    tool = TOOLS.get(tool_num)
    if tool:
        func = tool.functions.get(func_num)
        if func:
            return f"{tool.name}: {func.name} (${tool_word:04X})"
        return f"{tool.name}: Function ${func_num:02X} (${tool_word:04X})"

    return f"Tool ${tool_num:02X}: Function ${func_num:02X} (${tool_word:04X})"


def get_tool_bank(tool_num: int) -> Optional[str]:
    """Get primary bank for a tool."""
    tool = TOOLS.get(tool_num)
    return tool.primary_bank if tool else None


def tool_in_bank(tool_num: int, bank: str) -> bool:
    """Check if a tool has any code (main or extension) in the given bank."""
    tool = TOOLS.get(tool_num)
    if not tool:
        return False
    if tool.primary_bank == bank:
        return True
    return bank in tool.extension_banks


def get_tool_dependencies(tool_num: int) -> List[int]:
    """Get list of tools that a tool depends on."""
    tool = TOOLS.get(tool_num)
    return tool.dependencies if tool else []


def get_all_tools() -> List[ToolDefinition]:
    """Get all defined tools."""
    return list(TOOLS.values())


# Legacy compatibility - dictionaries matching old format
TOOL_NAMES: Dict[int, str] = {num: t.short_name for num, t in TOOLS.items()}
TOOL_BANKS: Dict[int, str] = {num: t.primary_bank for num, t in TOOLS.items()}
TOOL_DEPENDENCIES: Dict[int, List[int]] = {num: t.dependencies for num, t in TOOLS.items()}
TOOL_EXTENSIONS: Dict[int, List[str]] = {num: t.extension_banks for num, t in TOOLS.items()}
