# Tool Locator Function Map (Tool #01)

| Property | Value |
|----------|-------|
| Component | Tool Locator Function Map (Tool #01) |
| Tool Number | $01 |
| Address Range | $FE0000 - $FE0FFF |
| Size | 4,096 bytes |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/tl/` |


Source: `GSToolbox/tl/`
Tool Number: $01
Version: 3.0

## Function Pointer Table (TLTable)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 1 | $0101 | BootInit | System boot initialization |
| 2 | $0201 | TLStartUp | Application startup |
| 3 | $0301 | TLShutDown | Application shutdown |
| 4 | $0401 | TLVersion | Get version number |
| 5 | $0501 | TLReset | Reset all tools |
| 6 | $0601 | TLStatus | Get status |
| 7 | $0701 | NotImp | Not implemented |
| 8 | $0801 | NotImp | Not implemented |
| 9 | $0901 | GetTSPtr | Get tool set pointer |
| 10 | $0A01 | SetTSPtr | Set tool set pointer |
| 11 | $0B01 | GetFuncPtr | Get function pointer |
| 12 | $0C01 | GetWAP | Get Work Area Pointer |
| 13 | $0D01 | SetWAP | Set Work Area Pointer |
| 14 | $0E01 | LoadTools | Load multiple tools |
| 15 | $0F01 | LoadOneTool | Load single tool |
| 16 | $1001 | UnloadOneTool | Unload tool |
| 17 | $1101 | TLMountVolume | Volume mount dialog (GUI) |
| 18 | $1201 | TLTextMountVolume | Volume mount dialog (text) |
| 19 | $1301 | SaveTextState | Save text mode state |
| 20 | $1401 | RestoreTextState | Restore text mode state |
| 21 | $1501 | MessageCenter | Message operations |
| 22 | $1601 | SetDefaultTPT | Save current TPT as default |
| 23 | $1701 | MessageByName | Get message by name |
| 24 | $1801 | StartupTools | Startup multiple tools |
| 25 | $1901 | ShutdownTools | Shutdown multiple tools |

## Bank $FE Entry Vectors

| Offset | Address | Label | Description |
|--------|---------|-------|-------------|
| +$00 | $FE0000 | SpecialInit | Hardware initialization entry |
| +$03 | $FE0003 | InstallPeekerDA | Install peeker desk accessory |
| +$06 | $FE0006 | DAHandler | Desk accessory handler |
| +$09 | $FE0009 | ATHReset | AppleTalk hard reset |
| +$0C | $FE000C | ATSReset | AppleTalk soft reset |
| +$0F | $FE000F | STool | ADB special entry |
| +$12 | $FE0012 | AppleIIForever | Easter egg sound player |

## Bank $E1 Dispatch Vectors

| Address | Label | Description |
|---------|-------|-------------|
| $E10000 | Dispatch | System tool dispatch entry |
| $E10004 | GluDispatch | Glue dispatch (auto-pop) |
| $E10008 | U_Dispatch | User tool dispatch entry |
| $E1000C | U_GluDispatch | User glue dispatch |

## Main Source File Functions (tl.asm)

### Initialization

| Label | Description |
|-------|-------------|
| SpecialInit | Copy dispatch vectors, init TPT/WAPT pointers |
| BootInit | Initialize MM, allocate WAPT, call tool BootInits |
| SetUpUserWAPT | Allocate and initialize user WAPT |

### Dispatch

| Label | Description |
|-------|-------------|
| TheDispatcher | Main dispatch routine (Dispatch/GluDispatch) |
| TheU_Dispatcher | User dispatch routine (U_Dispatch/U_GluDispatch) |
| UserEntry | Common entry after stack setup |
| BadToolNumber | Error handler for invalid tool number |
| BadFunctionNumber | Error handler for invalid function number |
| AnRTL | Return point (RTL instruction) |

### Startup/Shutdown

| Label | Description |
|-------|-------------|
| TLStartUp | Reset user pointers, shutdown tools |
| TLShutDown | Call QDAuxShutDown, SANEShutDown, UnloadTools |
| TLReset | Reset all tools, call TLShutdown |

### Status

| Label | Description |
|-------|-------------|
| TLVersion | Return $0300 |
| TLStatus | Return TRUE ($FFFF) |

### Pointer Operations

| Label | Description |
|-------|-------------|
| GetTSPtr | Get FPT pointer from TPT |
| SetTSPtr | Install FPT in TPT, grow tables if needed |
| GetFuncPtr | Get function address from FPT |
| GetWAP | Get WAP value for tool |
| SetWAP | Set WAP value for tool |
| ResetTPTPtr | Copy NewTPTRef to master pointer |
| GrowTables | Expand TPT and WAPT for new tool |

### Tables

| Label | Description |
|-------|-------------|
| ROM_TPT | ROM Tool Pointer Table (48 entries) |
| TLTable | Tool Locator FPT |
| DummyTable | Empty FPT (count = 0) |
| UserDummyTable | Empty user TPT (count = 1) |

### Utilities

| Label | Description |
|-------|-------------|
| TLNewHandle | Allocate handle with TLAttributes |
| TLGetMem | Allocate handle with custom attributes |
| AppleIIForever | Easter egg sound player |

## Loading Functions (loading.asm)

### Main Routines

| Label | Description |
|-------|-------------|
| LoadTools | Load tools from spec table |
| LoadOneTool | Load single tool by number |
| UnloadOneTool | Unload tool, install dummy table |
| UnloadTools | Restore default TPT, zombie unused tools |

### Helper Routines

| Label | Description |
|-------|-------------|
| LoadThisTool | Core loading logic |
| CheckVersion | Verify tool version meets minimum |
| MakeToolPath | Create "*/System/Tools/Tool###" path |
| DoInitialLoad | Call Loader's InitialLoad |
| GetSpecialFlag | Check if special memory needed |
| SetDefaultTPT | Save TPT as default |
| SetupForUnload | Setup stack/direct page for unload |
| CleanupForUnload | Cleanup after unload |
| UnloadThisTool | Unload single tool, install dummy |
| MakeIDNum | Create tool user ID ($4TTT) |
| ReportIfMissing | Show missing tool dialog |

## Message Center Functions (MessageCenter.asm)

| Label | Description |
|-------|-------------|
| MessageCenter | Main entry (add/get/delete) |
| addMessage | Add message to queue |
| getMessage | Copy message to caller's handle |
| delMessage | Delete message from queue |
| cloneMessage | Clone message to new handle |
| getFirst | Get first message handle |
| setNewFirst | Update first message pointer |
| findMessage | Find message by type |
| deref | Dereference handle |

## Text State Functions (textstate.asm)

| Label | Description |
|-------|-------------|
| SaveTextState | Save complete text mode state |
| RestoreTextState | Restore text mode state |
| SaveTheScreen | Copy 4 text banks to handle |
| RepTheScreen | Copy handle to 4 text banks |
| SaveScreenHoles | Push screen holes to stack |
| RestoreScreenHoles | Pop screen holes from stack |

## Mount Volume Functions (mount.asm)

| Label | Description |
|-------|-------------|
| TLMountVolume | GUI volume mount dialog |
| TLTextMountVolume | Text mode volume mount dialog |

## Startup/Shutdown Tools (startstop.asm)

| Label | Description |
|-------|-------------|
| StartupTools | Call StartUp for tool list |
| ShutdownTools | Call ShutDown for tool list |

## Message By Name (msgbyname.asm)

| Label | Description |
|-------|-------------|
| MessageByName | Find message by name string |

## Call Conventions

### Standard Tool Call

```
Input:
  X = $TTFF (TT = tool number, FF = function number)
  Stack = parameters (tool-specific)

Output:
  A = error code (0 = success)
  Carry = error flag (set if error)
  A (low), Y (high) = WAP value (for function use)
  Stack = results (tool-specific)
```

### GetTSPtr

```
Input:
  Push result space (4 bytes)
  Push UserOrSystem (word): 0=system, $8000=user
  Push TSNum (word): tool number

Output:
  Pop ToolPointer (long): FPT address
```

### SetTSPtr

```
Input:
  Push UserOrSystem (word): 0=system, $8000=user
  Push TSNum (word): tool number
  Push FTablePtr (long): FPT address
```

### GetWAP / SetWAP

```
GetWAP Input:
  Push result space (4 bytes)
  Push UserOrSystem (word)
  Push TSNum (word)
GetWAP Output:
  Pop WAP (long)

SetWAP Input:
  Push WAP (long)
  Push UserOrSystem (word)
  Push TSNum (word)
```

### LoadTools

```
Input:
  Push ToolTablePtr (long)
    Points to:
      Word: number of tools
      For each: Word toolNum, Word minVersion
```

### MessageCenter

```
Input:
  Push Action (word): 1=add, 2=get, 3=delete
  Push Type (word): message type
  Push Handle (long): message handle
```

### SaveTextState

```
Input: (none)
Output:
  Pop StateHandle (long)
```

### RestoreTextState

```
Input:
  Push StateHandle (long)
```

## Memory Map Summary

```
Bank $E1:
  $E10000 ┌─────────────────────────────────────┐
          │ Dispatch Vectors (16 bytes)         │
  $E10010 ├─────────────────────────────────────┤
          │ Strip Vectors                       │
  $E103C8 ├─────────────────────────────────────┤
          │ Table Pointers (WAPTPtr, TPTPtr,   │
          │ U_WAPTPtr, U_TPTPtr, DefaultTPTPtr)│
  $E11680 ├─────────────────────────────────────┤
          │ MMWarmStart1                        │
  $E11684 ├─────────────────────────────────────┤
          │ MMWarmStart2                        │
          └─────────────────────────────────────┘

Bank $FE:
  $FE0000 ┌─────────────────────────────────────┐
          │ Entry Vectors (SpecialInit, etc.)   │
  $FE0015 ├─────────────────────────────────────┤
          │ Tool Locator Code                   │
          │ (Dispatch, tables, functions)       │
          └─────────────────────────────────────┘
```

## Notes

1. **Function addresses** in FPT are stored as `address - 1` for RTL compatibility.

2. **Tool numbers** 1-13 are ROM-resident; 17+ are disk-loaded.

3. **BootInit** (function 1) is called at system startup; applications call StartUp (function 2).

4. **User tools** use separate TPT/WAPT, allowing per-application tool sets.

5. **SetTSPtr** automatically grows TPT and WAPT when installing a higher-numbered tool.

6. **UnloadTools** is called during TLShutDown to restore default TPT and zombie disk tools.

## References

- GSToolbox/tl/*.asm
- Apple IIGS Toolbox Reference Volume 1
- Apple IIGS Toolbox Reference Volume 3