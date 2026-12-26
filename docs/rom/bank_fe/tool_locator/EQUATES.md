# Tool Locator Equates (Tool #01)

| Property | Value |
|----------|-------|
| Component | Tool Locator Equates (Tool #01) |
| ROM Versions | 3.0 ($0300) |
| Source Files | `GSToolbox/tl/tl.equates.asm`, `GSToolbox/tl/tl.asm` |
| Address Range | $FE0000 - $FE0FFF |
| Size | 4,096 bytes |


Source: `GSToolbox/tl/tl.equates.asm`, `GSToolbox/tl/tl.asm`
Version: 3.0 ($0300)

## Version and Identity

| Name | Value | Description |
|------|-------|-------------|
| TLVersionNumber | $0300 | Version 3.0 |
| TLUserID | $9001 | Memory Manager user ID |

## Boolean Constants

| Name | Value | Description |
|------|-------|-------------|
| TRUE | $FFFF | Boolean true |
| FALSE | $0000 | Boolean false |

## Error Codes

### Dispatch Errors

| Name | Value | Description |
|------|-------|-------------|
| NoError | $0000 | No error |
| BadTSNum | $0001 | Invalid tool set number |
| BadFuncNum | $0002 | Invalid function number |

### Tool Locator Errors ($01xx)

| Name | Value | Description |
|------|-------|-------------|
| BadVersionNum | $0110 | Tool version too old |
| MessNotFound | $0111 | Message not found in message center |
| xBadTSNum | $0111 | Invalid tool set number (extended) |
| xBadFuncNum | $0112 | Invalid function number (extended) |
| xNoMemory | $0113 | Memory allocation failed |

### Memory Manager Error

| Name | Value | Description |
|------|-------|-------------|
| MemFullError | $0201 | Memory full |

## Memory Attributes

| Name | Value | Description |
|------|-------|-------------|
| TLAttributes | attrNoSpec+attrLocked | Tool memory: locked but not fixed |

Memory allocated with TLAttributes uses top-down allocation (not fixed), so early allocations don't fragment the heap.

## System Vectors (Bank E1)

| Address | Name | Description |
|---------|------|-------------|
| $E10000 | RealDispatch | Primary system tool dispatch |
| $E10004 | (Dispatch+4) | Secondary dispatch (glue entry) |
| $E10008 | U_Dispatch | User tool dispatch |
| $E1000C | U_GluDispatch | User glue dispatch |
| $E11680 | MMWarmStart1 | Called after safe to patch tools |
| $E11684 | MMWarmStart2 | Called after all tools initialized |

## Table Pointers (Bank E1)

| Address | Name | Description |
|---------|------|-------------|
| $E103C8 | WAPTPtr | Work Area Pointer Table pointer |
| $E103CC | TPTPtr | Tool Pointer Table pointer |
| $E103D0 | U_WAPTPtr | User WAPT pointer |
| $E103D4 | U_TPTPtr | User TPT pointer |
| $E103D8 | DefaultTPTPtr | Default TPT pointer |

## Tool Pointer Table (TPT) Structure

```
TPT Layout:
+0: Long    Count (number of tools + 1)
+4: Long    Tool 1 FPT pointer (Tool Locator)
+8: Long    Tool 2 FPT pointer (Memory Manager)
...
+(n*4): Long  Tool n FPT pointer
```

## Function Pointer Table (FPT) Structure

```
FPT Layout:
+0: Long    Count (number of functions + 1)
+4: Long    Function 1 address - 1
+8: Long    Function 2 address - 1
...
+(n*4): Long  Function n address - 1
```

Note: Function addresses are stored minus 1 for RTL compatibility.

## Work Area Pointer Table (WAPT) Structure

```
WAPT Layout:
Array of 4-byte entries, one per tool
Each entry: Direct Page address or 0 (not started)
```

## ROM Tool Pointer Table

The ROM TPT contains pointers to built-in tools:

| Index | Tool | FPT Label |
|-------|------|-----------|
| 1 | Tool Locator | TLTable |
| 2 | Memory Manager | MMCallTable |
| 3 | Misc Tools | MTCallTable |
| 4 | QuickDraw | CallTable |
| 5 | Desk Manager | DACallTable |
| 6 | Event Manager | EMCallTable |
| 7 | Scheduler | SchedulerCallTable |
| 8 | Sound | SoundCallTable |
| 9 | ADB (FDB) | SKIFNCTBL |
| 10 | SANE | SaneCallTable |
| 11 | Integer Math | IMCallTable |
| 12 | Text Tools | TextCallTable |
| 13 | RAM Disk | RDCallTable |
| 14 | Window Manager | WindowCallTable |
| 15 | Menu Manager | MenuCallTable |
| 16 | Control Manager | ControlCallTable |
| 17 | Loader | DummyTable (disk only) |
| 18 | QDAux | DummyTable (disk only) |
| 19 | Print Manager | DummyTable (disk only) |
| 20 | LineEdit | LECallTable |
| 21 | Dialog Manager | DialogCallTable |
| 22 | Scrap Manager | ScrapCallTable |
| 23 | Standard File | DummyTable (disk only) |
| 24 | (reserved) | DummyTable |
| 25 | Note Synthesizer | DummyTable (disk only) |
| 26 | Note Sequencer | DummyTable (disk only) |
| 27 | Font Manager | FMCallTable |
| 28 | List Manager | ListCallTable |
| 29 | ACE | DummyTable (disk only) |
| 30-48 | (reserved) | DummyTable |

## Text State Record Structure

The Text State Record saves/restores complete text mode state.

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | s_StateReg | 1 | State register |
| $01 | s_80Col | 1 | 80-column state (bit 0 = text shadow) |
| $02 | s_NewVideo | 1 | NewVideo register |
| $03 | s_Text | 1 | Text mode softswitch |
| $04 | s_Mix | 1 | Mixed mode softswitch |
| $05 | s_Page2 | 1 | Page 2 softswitch |
| $06 | s_Hires | 1 | Hi-res mode softswitch |
| $07 | s_AltCharSet | 1 | Alternate character set |
| $08 | s_80Vid | 1 | 80-column video |
| $09 | s_Cursor | 2 | Cursor position |
| $0B | s_c3ROM | 1 | Slot 3 ROM state |
| $0C | s_OutputDevice | 6 | Output device info |
| $12 | s_OutGlobals | 4 | Output globals |
| $16 | s_InputDevice | 6 | Input device info |
| $1C | s_InGlobals | 4 | Input globals |
| $20 | s_ZeroPage | 256 | Saved zero page ($00-$FF) |
| $120 | s_TextBank0 | 1024 | Text page Bank 0 ($000400-$0007FF) |
| $520 | s_TextBank1 | 1024 | Text page Bank 1 ($010400-$0107FF) |
| $920 | s_TextBankE0 | 1024 | Text page Bank E0 ($E00400-$E007FF) |
| $D20 | s_TextBankE1 | 1024 | Text page Bank E1 ($E10400-$E107FF) |
| $1120 | SizeStateRecord | - | Total size: $1120 bytes (4384 bytes) |

## Message Record Structure

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | messNext | 4 | Handle to next message |
| $04 | messType | 2 | Message type |
| $06 | messData | var | Message-specific data |

## Message Types

| Type | Description |
|------|-------------|
| 1 | Pascal string list (Open/Print from Finder) |
| 2 | Desktop pattern |
| 3-5 | System reserved |
| 6 | Mouse position (Event Manager) |
| $11 | GS/OS string list (Open/Print from Finder) |

## Message Center Actions

| Action | Value | Description |
|--------|-------|-------------|
| Add | 1 | Add message to queue |
| Get | 2 | Get (copy) message from queue |
| Delete | 3 | Delete message from queue |

## OS Flags

| Bit | Name | Description |
|-----|------|-------------|
| 2 | PatchLoadedBit | Set after DeskShutdown, before first app |

Used to prevent old system disk patches from overwriting ROM tools.

## Tool Loading

### Tool Path Format

```
*/System/Tools/Tool###
```

Where ### is the 3-digit tool number (e.g., Tool017 for Loader).

### Tool User ID Format

```
$4TTT
```

Where TTT is the tool number. Example: Tool 17 = $4011.

### Version Number Format

```
Bits 15:    P = Prototype flag (ignored in comparisons)
Bits 14-12: f = Flag bits (required if requested)
Bits 11-8:  m = Major version
Bits 7-0:   v = Minor version
```

## Zero Page Usage

The Tool Locator uses zero page starting at offset 0:

| Offset | Name | Description |
|--------|------|-------------|
| ZP+0 | WAPTRef | WAPT pointer (4 bytes) |
| ZP+4 | TPTRef | TPT pointer (3 bytes) |
| ZP+7 | RetADR1 | Return address 1 (4 bytes) |
| ZP+10 | RetADR2 | Return address 2 (3 bytes) |

## Dispatch Call Convention

```
Calling sequence:
  1. Push parameters onto stack
  2. LDX #$TTFF  (TT=tool number, FF=function number)
  3. JSL $E10000 (system) or $E10008 (user)
  4. On return: A=error code, Carry=error flag
  5. WAP value returned in A (low) and Y (high)
```

## References

- GSToolbox/tl/tl.asm
- GSToolbox/tl/tl.equates.asm
- GSToolbox/tl/loading.asm
- GSToolbox/tl/MessageCenter.asm
- GSToolbox/tl/textstate.asm
- Apple IIGS Toolbox Reference Volume 1