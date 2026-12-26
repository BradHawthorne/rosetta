# Tool Locator Documentation (Tool #01)

| Property | Value |
|----------|-------|
| Component | Tool Locator Documentation (Tool #01) |
| Location | Bank $FE |
| Address Range | $FE0000 - $FE0FFF |
| Size | 4,096 bytes |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/tl/` |


Source: `GSToolbox/tl/`
ROM Location: Bank $FE (Toolbox Entry)
Version: 3.0

## Overview

The Tool Locator is the master dispatcher for all Apple IIGS toolbox calls. It manages tool loading, versioning, and call routing. Every toolbox call goes through the Tool Locator's dispatch mechanism.

### Key Features

1. **Unified Dispatch** - All tools accessed through single entry point ($E10000)
2. **Dynamic Loading** - Tools loaded on demand from disk or ROM
3. **Version Management** - Ensures compatible tool versions
4. **Message Center** - Inter-tool communication system
5. **Work Area Pointer Table** - Maps tools to their direct pages
6. **Text State Management** - Save/restore complete text mode state

## Architecture

### Dispatch Mechanism

```
Application Code
      │
      │  LDX #$TTFF          ; TT=tool, FF=function
      │  JSL $E10000         ; System dispatch
      │
      ▼
┌──────────────────────────────────────────────────────────────┐
│                    Tool Locator Dispatch                      │
│  $E10000 (RealDispatch)                                       │
│                                                               │
│  1. Extract tool number from X (high byte)                   │
│  2. Extract function number from X (low byte)                │
│  3. Validate tool number against TPT count                   │
│  4. Look up FPT pointer from TPT[tool_num]                   │
│  5. Validate function number against FPT count               │
│  6. Look up function address from FPT[func_num]              │
│  7. Load WAP value into A/Y                                  │
│  8. RTL to function (address stored as addr-1)               │
│                                                               │
└──────────────────────────────────────────────────────────────┘
      │
      ▼
Tool Function (with WAP in A/Y, X=call number)
```

### Table Structure

```
Tool Pointer Table (TPT)           Function Pointer Table (FPT)
┌────────────────────┐             ┌────────────────────┐
│ Count (tools+1)    │             │ Count (funcs+1)    │
├────────────────────┤             ├────────────────────┤
│ Tool 1 FPT ptr  ───┼────────────►│ Func 1 addr - 1    │
├────────────────────┤             ├────────────────────┤
│ Tool 2 FPT ptr     │             │ Func 2 addr - 1    │
├────────────────────┤             ├────────────────────┤
│ ...                │             │ ...                │
└────────────────────┘             └────────────────────┘

Work Area Pointer Table (WAPT)
┌────────────────────┐
│ Tool 1 WAP (4B)    │  Direct page or handle
├────────────────────┤
│ Tool 2 WAP (4B)    │
├────────────────────┤
│ ...                │
└────────────────────┘
```

## Initialization

### Boot Sequence (TLBootInit)

```
TLBootInit ($0101):
  1. Initialize Memory Manager ($0102)
  2. Call MMWarmStart1 vector
  3. Get tool count from ROM TPT
  4. Allocate WAPT (count * 4 bytes)
  5. Zero the WAPT
  6. Set up User WAPT (4 bytes initially)
  7. Call BootInit for each ROM tool ($0103+)
  8. Call MMWarmStart2 vector
  9. Call SetDefaultTPT
```

### SpecialInit (Bank $FE Entry)

Called by Fern (hardware init) in native mode:

```
SpecialInit:
  1. Copy dispatch jump table to $E10000
  2. Set TPTPtr to ROM_TPT
  3. Set U_TPTPtr to UserDummyTable
  4. Set strip vectors (ToBusyStrip)
  5. Set LLToolboxVector
  6. Call BootInit ($0101)
  7. Call RomToolHook (install ROM tools from lower banks)
```

## Tool Loading

### LoadTools

Loads multiple tools from a tool specification table.

```
Tool Spec Table:
  Word: Number of tools
  For each tool:
    Word: Tool number
    Word: Minimum version required
```

### LoadOneTool

Loads a single tool:

```
LoadOneTool(toolNum, minVersion):
  1. CheckVersion - Is tool already loaded with sufficient version?
     If yes: return success
  2. Try Restart - Is tool in memory as zombie?
     If yes: restart it, install FPT, verify version
  3. MakeToolPath - Create "*/System/Tools/Tool###"
  4. Check SpecialFlag (enough memory for normal load?)
  5. DoInitialLoad - Load via Loader tool
  6. SetTSPtr - Install FPT in TPT
  7. CheckVersion - Verify version meets minimum
```

### Version Checking

```
Version Number Format:
  Bit 15:    Prototype flag (ignored)
  Bits 14-12: Flag bits (required if requested)
  Bits 11-8:  Major version
  Bits 7-0:   Minor version

Comparison:
  - Flag bits must be present if requested
  - Major version compared first
  - Minor version compared if major equal
```

### UnloadOneTool

```
UnloadOneTool(toolNum):
  1. Call UserShutdown to make tool a zombie
  2. Install DummyTable in TPT
```

### SetDefaultTPT

Saves current TPT as default for UnloadTools:

```
SetDefaultTPT:
  1. Dispose old default TPT (if any)
  2. Allocate new default TPT (same size as real)
  3. Copy real TPT to default
  4. Store pointer in DefaultTPTPtr
```

## Message Center

The Message Center provides inter-tool communication via a linked list of messages stored in Memory Manager's WAP.

### Operations

| Action | Value | Description |
|--------|-------|-------------|
| Add | 1 | Add message (deletes existing of same type first) |
| Get | 2 | Copy message to caller's handle |
| Delete | 3 | Remove message from queue |

### Message Queue

```
Memory Manager WAP → First Message Handle
                           │
                     ┌─────▼─────┐
                     │ messNext  │───► Next message handle
                     │ messType  │     (or NULL)
                     │ messData  │
                     └───────────┘
```

### Special Cases

- Deleting message type 1 also deletes message type $11 (Finder compatibility)
- Message type 2 (desktop pattern) has size adjustment for Finder 1.0-1.2 bug

## Text State Management

### SaveTextState

Saves complete text mode state to a handle:

```
SaveTextState():
  1. Allocate SizeStateRecord bytes ($1120)
  2. Save softswitches (80col, text, mix, page2, hires, altchar, 80vid)
  3. Save NewVideo register
  4. Save cursor position
  5. Save slot 3 ROM state
  6. Save zero page ($00-$FF)
  7. Save I/O device info (input/output)
  8. Save text screens (4 banks × 1KB each)
  9. Force text mode on, shadowing enabled
  10. Return handle
```

### RestoreTextState

Restores text mode state from handle:

```
RestoreTextState(handle):
  1. If handle = NIL, return
  2. Restore softswitches
  3. Restore NewVideo register
  4. Restore cursor position
  5. Restore slot 3 ROM state
  6. Restore zero page
  7. Restore I/O device info
  8. Save screen holes (slots 1,2,4-7)
  9. Restore text screens
  10. Restore screen holes
  11. Dispose handle
```

Screen holes (I/O scratch RAM at $x78/$xF8) are preserved for slots other than 3.

## Tool Locator Calls

### Tool Management

| Call | Number | Description |
|------|--------|-------------|
| TLBootInit | $0101 | System boot initialization |
| TLStartUp | $0201 | Application startup |
| TLShutDown | $0301 | Application shutdown |
| TLVersion | $0401 | Get version number ($0300) |
| TLReset | $0501 | Reset all tools |
| TLStatus | $0601 | Get status (always TRUE) |

### Pointer Management

| Call | Number | Description |
|------|--------|-------------|
| GetTSPtr | $0901 | Get tool set FPT pointer |
| SetTSPtr | $0A01 | Install FPT in TPT |
| GetFuncPtr | $0B01 | Get function address |
| GetWAP | $0C01 | Get Work Area Pointer |
| SetWAP | $0D01 | Set Work Area Pointer |

### Tool Loading

| Call | Number | Description |
|------|--------|-------------|
| LoadTools | $0E01 | Load multiple tools |
| LoadOneTool | $0F01 | Load single tool |
| UnloadOneTool | $1001 | Unload tool |

### Volume Mounting

| Call | Number | Description |
|------|--------|-------------|
| TLMountVolume | $1101 | GUI volume mount dialog |
| TLTextMountVolume | $1201 | Text mode volume mount dialog |

### Text State

| Call | Number | Description |
|------|--------|-------------|
| SaveTextState | $1301 | Save text mode state |
| RestoreTextState | $1401 | Restore text mode state |

### Message Center

| Call | Number | Description |
|------|--------|-------------|
| MessageCenter | $1501 | Add/get/delete messages |
| MessageByName | $1701 | Get message by name |

### Additional

| Call | Number | Description |
|------|--------|-------------|
| SetDefaultTPT | $1601 | Save current TPT as default |
| StartupTools | $1801 | Startup multiple tools |
| ShutdownTools | $1901 | Shutdown multiple tools |

## Entry Points

### Bank $FE Vectors

| Offset | Target | Description |
|--------|--------|-------------|
| +$00 | SpecialInit | Hardware init entry |
| +$03 | InstallPeekerDA | Install peeker DA |
| +$06 | DAHandler | Desk accessory handler |
| +$09 | ATHReset | AppleTalk hard reset |
| +$0C | ATSReset | AppleTalk soft reset |
| +$0F | STool | ADB special entry |
| +$12 | AppleIIForever | Easter egg sound |

### Dispatch Entry Points (Bank $E1)

| Address | Name | Description |
|---------|------|-------------|
| $E10000 | Dispatch | System tool dispatch |
| $E10004 | GluDispatch | Glue dispatch (extra RTL) |
| $E10008 | U_Dispatch | User tool dispatch |
| $E1000C | U_GluDispatch | User glue dispatch |

## System vs User Tools

- **System Tools**: Installed in system TPT/WAPT, persist across applications
- **User Tools**: Installed in user TPT/WAPT, reset on application switch

User tools allow applications to install custom tool sets without affecting the system.

## Patch Protection

The Tool Locator prevents old system disk patches (1.0-3.1) from overwriting ROM tools 1 (Tool Locator) and 5 (Desk Manager):

```
if (PatchLoadedBit not set) and (toolNum == 1 or 5) and (UserOrSystem == 0):
    skip installation
```

This check is disabled after DeskShutdown sets the PatchLoadedBit.

## AppleIIForever Easter Egg

Calling the AppleIIForever vector ($FE0012) plays a sound:

```
AppleIIForever:
  1. Check if Sound Tool started
  2. If not, start with $2000 page
  3. Stop any current sound
  4. Increase volume (set bit 3 of $E100CA)
  5. Play two-part sound from $FF1000 and $FF1D00
```

## Source Files

| File | Description |
|------|-------------|
| tl.asm | Main Tool Locator source |
| tl.equates.asm | Equates and constants |
| tl.loader.asm | Standalone loader for RAM TL |
| loading.asm | LoadTools, LoadOneTool, UnloadOneTool |
| MessageCenter.asm | Message queue operations |
| textstate.asm | SaveTextState, RestoreTextState |
| mount.asm | Volume mounting dialogs |
| msgbyname.asm | MessageByName implementation |
| startstop.asm | StartupTools, ShutdownTools |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| Memory Manager | Allocates tool memory, WAP for messages |
| All Tools | Register via SetWAP, called via dispatch |
| System Loader | Loads tool segments from disk |
| GS/OS | Provides tool file access |
| Desk Manager | DeskShutdown sets PatchLoadedBit |

## References

- GSToolbox/tl/*.asm
- Apple IIGS Toolbox Reference Volume 1
- Apple IIGS Toolbox Reference Volume 3