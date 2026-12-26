# Tool Locator Component Documentation

## Overview

| Property | Value |
|----------|-------|
| Component | Tool Locator |
| Tool Number | $01 |
| Location | Bank $FE, Offset $0000 |
| Address Range | $FE0000 - $FE0FFF |
| Size | 4,096 bytes (4KB) |
| ROM Versions | ROM01, ROM3 |
| Dependencies | Memory Manager ($02), System Loader ($11) |
| Dependents | All other toolbox components |

## Purpose

The Tool Locator is the **master dispatcher** for all Apple IIGS Toolbox calls. It serves as the central nervous system of the toolbox architecture:

- **Dispatch**: Routes all toolbox function calls to appropriate handlers
- **Loading**: Loads tools from disk on request (LoadTools, LoadOneTool, StartUpTools); dispatch itself never loads a tool
- **Versioning**: Manages tool version compatibility
- **State**: Maintains Work Area Pointers for tool state management
- **Messaging**: Provides inter-tool communication via Message Center
- **Lifecycle**: Coordinates tool startup and shutdown sequences

## Historical Context

### Why a Tool Locator?

The Apple IIGS (1986) faced a unique challenge: how to provide a rich graphical operating system on a machine with only 256KB-1MB of RAM and 128KB-256KB of ROM. The solution was the **toolbox architecture**, inspired by the Macintosh but adapted for the 65816 processor.

**The Problem Apple Solved:**
```
Classic Apple II (1977-1985):
- Applications called ROM routines at fixed addresses
- If ROM changed, applications broke
- No way to extend functionality without hardware changes

Apple IIGS (1986+):
- Applications call through Tool Locator dispatch
- Tools can be in ROM OR loaded from disk
- ROM can be updated without breaking applications
- Third parties can add new tools
```

**Why Not Just Use Fixed ROM Addresses?**

In early Apple II systems, software called ROM routines at fixed addresses (e.g., `JSR $FCA8` for WAIT). This worked because:
1. ROM rarely changed
2. Software was simple
3. There was no OS to maintain compatibility

For the IIGS, Apple needed:
1. **Forward Compatibility**: Software written for ROM 01 should work on ROM 03/04
2. **Extensibility**: New tools could be added via disk without ROM changes
3. **Memory Efficiency**: Tools not in use shouldn't consume RAM
4. **Multi-Application Support**: Multiple apps could share tool instances

The Tool Locator solved all of these with a **single entry point** at $E10000.

### The 65816 Calling Convention

Parameters and results go on the **stack**; the call itself is identified in
the **X register**. The low byte of X is the tool set number and the high byte
is the function number, so function `$nn` of tool `$tt` is `LDX #$nntt`
followed by `JSL $E10000`:

```asm
        PushWord #$0001      ; Parameter 1
        PushLong #$010000    ; Parameter 2 (24-bit address)
        _SomeToolCall        ; Expands to: LDX #$nntt / JSL $E10000
        BCS @error           ; Carry set = error, A = error code
```

The callee removes its parameters and leaves any result space on the stack.
On return A holds the error code and the carry is set on error.

### How Tool Numbers Are Assigned

The system dispatcher accepts any tool number from 1 up to the size of the
system Tool Pointer Table (TPT); number 0 and numbers past the end return
error `$0001`. There is no third-party range inside the system numbering.
Tool sets an application supplies itself go in a separate **user** TPT (SetTSPtr with userOrSystem nonzero) and are called
through the user dispatch vector at `$E10008`, which uses its own TPT and
WAPT. See the tool number tables below for the system assignments.

## Architecture Diagram

```
┌─────────────────────────────────────────────────────────────────────────────┐
│                           TOOLBOX DISPATCH FLOW                              │
├─────────────────────────────────────────────────────────────────────────────┤
│                                                                              │
│   Application Code                                                           │
│         │                                                                    │
│         │ LDX #$nntt / JSL $E10000  (func# high byte, tool# low byte)       │
│         ▼                                                                    │
│   ┌─────────────────────────────────────────────────────────────┐           │
│   │              DISPATCH VECTOR ($E10000)                       │           │
│   │  ┌──────────────────────────────────────────────────────┐   │           │
│   │  │ 1. Tool number = low byte of X                        │   │           │
│   │  │ 2. 0 or >= TPT count: return $0001                    │   │           │
│   │  │ 3. Fetch the tool's WAP (WAPT) and FPT (TPT)          │   │           │
│   │  │ 4. Function = high byte of X                          │   │           │
│   │  │ 5. 0 or >= FPT count: return $0002                    │   │           │
│   │  │    (no tool is loaded here; see LoadTools)            │   │           │
│   │  │ 6. A/Y = WAP, X = tool/func, RTL to FPT entry + 1     │   │           │
│   │  └──────────────────────────────────────────────────────┘   │           │
│   └─────────────────────────────────────────────────────────────┘           │
│                              │                                               │
│         ┌────────────────────┼────────────────────┐                         │
│         ▼                    ▼                    ▼                         │
│   ┌───────────┐        ┌───────────┐        ┌───────────┐                   │
│   │  Tool $01 │        │  Tool $02 │        │  Tool $nn │                   │
│   │  (Locator)│        │ (MemMgr)  │        │   (...)   │                   │
│   └───────────┘        └───────────┘        └───────────┘                   │
│                                                                              │
└─────────────────────────────────────────────────────────────────────────────┘
```

## Memory Layout

```
Bank $FE - Tool Locator Region
════════════════════════════════════════════════════════════════

$FE0000 ┌────────────────────────────────────────────────────┐
        │ BankFEVectors: seven public JML vectors            │
        │  +$00 SpecialInit      +$04 InstallPeekerDA        │
        │  +$08 DAHandler        +$0C AppleTalk hard reset   │
        │  +$10 AppleTalk soft   +$14 ADB special entry      │
        │  +$18 AppleIIForever                               │
        │ (the dispatchers are reached through $E10000-$E1000C,│
        │  not through these vectors)                        │
$FE001C ├────────────────────────────────────────────────────┤
        │                                                    │
        │ Dispatch Logic                                     │
        │ - Tool number extraction                           │
        │ - Function number extraction                       │
        │ - Error handling                                   │
        │                                                    │
$FE0200 ├────────────────────────────────────────────────────┤
        │                                                    │
        │ Tool Loading Routines                              │
        │ - LoadTools                                        │
        │ - LoadOneTool                                      │
        │ - UnloadOneTool                                    │
        │                                                    │
$FE0600 ├────────────────────────────────────────────────────┤
        │                                                    │
        │ Version Management                                 │
        │ - Version checking                                 │
        │ - Compatibility validation                         │
        │                                                    │
$FE0800 ├────────────────────────────────────────────────────┤
        │                                                    │
        │ Work Area Pointer Management                       │
        │ - GetWAP / SetWAP                                  │
        │ - WAP table operations                             │
        │                                                    │
$FE0A00 ├────────────────────────────────────────────────────┤
        │                                                    │
        │ Utility Routines                                   │
        │ - GetTSPtr / SetTSPtr                              │
        │ - GetFuncPtr                                       │
        │                                                    │
$FE0C00 ├────────────────────────────────────────────────────┤
        │                                                    │
        │ Message Center                                     │
        │ - MessageCenter                                    │
        │ - MessageByName                                    │
        │                                                    │
$FE1000 └────────────────────────────────────────────────────┘

System Vectors (Bank $E1)
════════════════════════════════════════════════════════════════

$E10000  JML Dispatch       ; system tools, called directly
$E10004  JML GluDispatch    ; system tools, called from a glue routine
                            ; (one extra return address on the stack)
$E10008  JML U_Dispatch     ; user tools, called directly
$E1000C  JML U_GluDispatch  ; user tools, from a glue routine

$E103C0  pointer to the system TPT
$E103C4  pointer to the user TPT
$E103C8  pointer to the system WAPT
$E103CC  pointer to the user WAPT
```

SpecialInit copies the four JML vectors to `$E10000` at boot. `$E103C0`-
`$E103CF` hold pointers, not the tables themselves.

## Entry Points

| Address | Name | Type | Purpose |
|---------|------|------|---------|
| $E10000 | DISPATCH1 | Vector | System tool dispatch; all system toolbox calls JSL here |
| $E10004 | DISPATCH2 | Vector | System tool dispatch from a glue routine |
| $E10008 | UDISPATCH1 | Vector | User tool dispatch |
| $E1000C | UDISPATCH2 | Vector | User tool dispatch from a glue routine |
| $E103C0 | TPTPtr | Pointer | System TPT |
| $E103C4 | U_TPTPtr | Pointer | User TPT |
| $E103C8 | WAPTPtr | Pointer | System WAPT |
| $E103CC | U_WAPTPtr | Pointer | User WAPT |

## Function Reference

Call numbers follow the Tool Locator dispatch table (tool set 1): function
`$nn` is called as `$nn01`. Functions 7 and 8 are not implemented. Parameters
are listed in push order (first pushed first); "result" means space the
caller pushes before the parameters and pulls afterwards.

### Summary

| Function | Number | Parameters (push order) | Result |
|----------|--------|-------------------------|--------|
| TLBootInit | $0101 | none | none |
| TLStartUp | $0201 | none | none |
| TLShutDown | $0301 | none | none |
| TLVersion | $0401 | none | version word |
| TLReset | $0501 | none (system use) | none |
| TLStatus | $0601 | none | status word |
| GetTSPtr | $0901 | userOrSystem word, tool number word | FPT pointer (long) |
| SetTSPtr | $0A01 | userOrSystem word, tool number word, FPT pointer long | none |
| GetFuncPtr | $0B01 | userOrSystem word, (function<<8 \| tool) word | function address (long) |
| GetWAP | $0C01 | userOrSystem word, tool number word | work area pointer (long) |
| SetWAP | $0D01 | userOrSystem word, tool number word, pointer long | none |
| LoadTools | $0E01 | tool table pointer long | none |
| LoadOneTool | $0F01 | tool number word, minimum version word | none |
| UnloadOneTool | $1001 | tool number word | none |
| TLMountVolume | $1101 | mount-volume dialog parameters | button word |
| TLTextMountVolume | $1201 | text-screen mount-volume parameters | button word |
| SaveTextState | $1301 | none | state handle (long) |
| RestoreTextState | $1401 | state handle long | none |
| MessageCenter | $1501 | action word, type word, handle long | none |
| SetDefaultTPT | $1601 | none | none |
| MessageByName | $1701 | createFlag word, record pointer long | createdFlag word + message number word (one long) |
| StartUpTools | $1801 | user ID word, reference type word, startup reference long | startup reference (long) |
| ShutDownTools | $1901 | reference type word, startup reference long | none |
| GetMsgHandle | $1A01 | flags word, message reference long | handle (long) |
| AcceptRequests | $1B01 | name pointer long, user ID word, request proc long | none |
| SendRequest | $1C01 | request code word, how word, target long, data-in pointer long, data-out pointer long | none |

`userOrSystem` selects the system tables (0) or the user tool tables (nonzero),
which are separate (see Architecture).

### Housekeeping

- **TLBootInit ($0101)** runs at boot. It starts the Memory Manager, sizes and
  clears the WAPT from the ROM TPT count, calls every ROM tool's BootInit, and
  records the default TPT.
- **TLStartUp ($0201)** takes **no parameters**. It discards any user tool
  tables and resets the user TPT to an empty table. It has no "already
  started" error.
- **TLShutDown ($0301)** shuts down QuickDraw Auxiliary and SANE, unloads the
  tools that were loaded from disk, and then performs the TLStartUp reset of
  the user tables.
- **TLVersion ($0401)** returns the version word; the 6.0.1 source defines
  `$0300`.

### Tool Pointer Calls

- **GetTSPtr ($0901)** returns the function pointer table (FPT) address held
  in the system or user TPT for a tool.
- **SetTSPtr ($0A01)** installs an FPT. If the TPT is still the ROM table it is
  copied to RAM first; if the tool number is past the end, the TPT and the WAPT
  are moved to larger blocks. A new FPT with zero entries keeps the old
  entries. After installing it, the Tool Locator calls the tool's BootInit.
- **GetFuncPtr ($0B01)** returns the address in the FPT entry for one function.
  FPT entries hold the entry address minus 1 (they are reached by RTL), so the
  value returned is that stored value. It returns `$0111` for a bad tool number
  and `$0112` for a bad function number.
- **GetWAP ($0C01)** / **SetWAP ($0D01)** read and write a tool's work area
  pointer. GetWAP does not validate the tool number.

### Loading Calls

- **LoadTools ($0E01)** takes a pointer to a table: a count word followed by
  (tool number, minimum version) word pairs. Each tool that is not already
  present at the required version is loaded from `System:Tools:ToolNNN`
  (decimal NNN). A version that is too low returns `$0110`.
- **LoadOneTool ($0F01)** does the same for one tool. Push the tool number
  first, then the minimum version.
- **UnloadOneTool ($1001)** puts a disk-loaded tool into the loader's zombie
  state and installs a dummy FPT for it. For a tool not loaded from disk it
  does nothing.

### Text State Calls

- **SaveTextState ($1301)** takes no parameters. It saves the text screen and
  related state into a block it allocates and returns that block's handle.
- **RestoreTextState ($1401)** takes the handle from SaveTextState, restores
  the text screen and state, and disposes of the handle.

### Message Center Calls

- **MessageCenter ($1501)**: actions are 1 = add a message, 2 = get a message,
  3 = delete a message. The message is identified by its type word and passed
  or returned through a handle. A missing message returns `$0111`.
- **MessageByName ($1701)** finds, or if createFlag is set creates, the message
  whose name is given in the record. It returns the created flag and the
  message number together in the long result. A name longer than 64 characters
  returns `$0113`; `$0112` means no message numbers remain.
- **GetMsgHandle ($1A01)**, a 6.0 call: flags bits 1-0 select the message by
  index (00), by type (01) or by name (10, message reference points to a Pascal
  string). It returns the system's handle to the message, or NIL.

### StartUpTools and ShutDownTools

**StartUpTools ($1801)** takes a startup record, either by pointer (reference
type 0) or as a resource ID of type `rToolStartup` (`$8013`, reference type 4).
It loads and starts each listed tool and returns the record's pointer, or the
handle when a resource was used. **ShutDownTools ($1901)** takes the same
record back (reference type 0 for a pointer, 2 for a handle) and shuts the
tools down; a handle is disposed of. `$0103` means an invalid record flag and
`$0104` that a tool could not be loaded.

Startup record:

| Offset | Size | Field |
|--------|------|-------|
| $00 | 2 | flags |
| $02 | 2 | video mode (master SCB value for QuickDraw) |
| $04 | 2 | resource file ID (returned) |
| $06 | 4 | direct page handle (returned) |
| $0A | 2 | number of tools |
| $0C | 4 x n | (tool number, minimum version) word pairs |

Flag bits used by the source: bit 2 leaves the screen intact at
ShutDownTools, bit 3 opens the application's resource fork read/write, and
bit 4 skips the Resource Manager and the direct page pre-allocation.

### Request Calls (6.0)

GS/OS 6.0 added a request mechanism to the Tool Locator. Both calls appear
in the Tool Locator dispatch table of the 6.0 patch files; the 6.0.1
implementation is in the Patch3 Locator patch.

**AcceptRequests ($1B01)** registers a request procedure under a name and a
user ID. It stores them as a Message Center message whose name is the
characters `$FF` `>` followed by the given name. A NIL request procedure
removes the registration; a NIL name and a NIL procedure together remove every
procedure registered under that user ID. A duplicate name returns `$0121`, an
over-long name `$0113`.

**SendRequest ($1C01)** offers a request to registered procedures. The `how`
word's bits 1-0 choose the targets:

| Bits 1-0 | Targets |
|----------|---------|
| 00 | every registered procedure |
| 01 | procedures whose registered name begins with the Pascal string `target` points to (a NIL target matches all) |
| 10 | procedures registered under the user ID in `target` |
| 11 | none |

If bit 15 of `how` is set, sending stops at the first procedure that accepts.
A request code of `$8000` or above cannot be sent to everyone (bits 1-0 = 00)
and returns `$0122`. If no procedure accepts, the call returns `$0120`. When the
data-out pointer is not NIL, its first word receives the number of procedures
that accepted.

Each request procedure is called with a result word, the request code, the
data-in pointer and the data-out pointer on the stack. It accepts the request
by returning a result with bit 15 set.

## Data Structures

The Tool Locator keeps four pointers in bank `$E1`:

| Address | Holds a pointer to |
|---------|--------------------|
| `$E103C0` | system Tool Pointer Table (TPT) |
| `$E103C4` | user TPT |
| `$E103C8` | system Work Area Pointer Table (WAPT) |
| `$E103CC` | user WAPT |

These locations hold **pointers**; the tables themselves are allocated by
the Memory Manager (the WAPT is sized from the TPT count at boot and grows when
SetTSPtr installs a higher tool number). There is no fixed 256-entry table at
`$E103C8`.

### Tool Pointer Table (TPT)

```
Offset  Size  Contents
$00     4     number of entries + 1
$04     4     tool 1: address of its function pointer table (FPT)
$08     4     tool 2: FPT address
...
```

The dispatcher rejects tool number 0 and any tool number not below the first
long. At boot the system TPT is the ROM table (48 entries in the 6.0.1 source),
and SetTSPtr copies it to RAM the first time it is changed. Tools without code
in ROM point to a dummy FPT.

### Function Pointer Table (FPT)

```
Offset  Size  Contents
$00     4     number of functions + 1
$04     4     function 1 (BootInit) entry address - 1
$08     4     function 2 (StartUp)  entry address - 1
$0C     4     function 3 (ShutDown) entry address - 1
$10     4     function 4 (Version)  entry address - 1
$14     4     function 5 (Reset)    entry address - 1
$18     4     function 6 (Status)   entry address - 1
$1C     4     function 7 ...
```

Each entry is a 24-bit address minus 1 stored in a long, because the
dispatcher pushes it and executes RTL. Entries are not JML instructions.

### Work Area Pointer Table (WAPT)

One long per tool, indexed like the TPT. The dispatcher passes the tool's
work area pointer to the function in A (low word) and Y (high word).

## Tool Number Assignments

### ROM Tools (Loaded from ROM)

| Number | Tool Name | Bank | Version |
|--------|-----------|------|---------|
| $01 | Tool Locator | $FE | 3.2 |
| $02 | Memory Manager | $FC | 3.1 |
| $03 | Misc Tools | $FE | 3.0 |
| $04 | QuickDraw | $FE | 3.1 |
| $05 | Desk Manager | $FE | 3.0 |
| $06 | Event Manager | $FE | 3.0 |
| $07 | Scheduler | $FC | 3.0 |
| $08 | Sound Manager | $FC | 3.0 |
| $09 | ADB Manager | $FC | 3.0 |
| $0A | SANE | $FC | 3.0 |
| $0B | Integer Math | $FE | 3.0 |
| $0C | Text Tools | $FE | 3.0 |

### Tools $0D and Above

Not all of these are disk-only: in the ROM 3 TPT below, tools $0D-$10,
$14-$16, $1B and $1C have ROM code. Files are `System:Tools:ToolNNN` with a
decimal NNN. MIDI Tools is tool 32 (`$20`) in the StartUpTools source, and the
installer scripts place VideoMix in Tool033, synthLAB (MIDI Synth) in Tool035,
Animation in Tool037 and Media Control in Tool038.

| Number | Tool Name | Typical File |
|--------|-----------|--------------|
| $0D | RAM Disk tool (ROM code in ROM 3: RDCallTable) | - |
| $0E | Window Manager | Tool014 |
| $0F | Menu Manager | Tool015 |
| $10 | Control Manager | Tool016 |
| $11 | System Loader | Tool017 |
| $12 | QuickDraw Aux | Tool018 |
| $13 | Print Manager | Tool019 |
| $14 | LineEdit | Tool020 |
| $15 | Dialog Manager | Tool021 |
| $16 | Scrap Manager | Tool022 |
| $17 | Standard File | Tool023 |
| $18 | Not named in the 6.0.1 source (blank ROM TPT entry, no Tool024 file) | - |
| $19 | Note Synthesizer | Tool025 |
| $1A | Note Sequencer | Tool026 |
| $1B | Font Manager | Tool027 |
| $1C | List Manager | Tool028 |
| $1D | ACE | Tool029 |
| $1E | Resource Manager | - (no Tool030 file in the 6.0.1 source) |
| $1F | Not named in the 6.0.1 source | - |
| $20 | MIDI Tools | Tool032 |
| $21 | Video Overlay (VideoMix) | Tool033 |
| $22 | TextEdit | Tool034 |
| $23 | MIDI Synth (synthLAB) | Tool035 |
| $24 | Reserved | - |
| $25 | Animation | Tool037 |
| $26 | Media Control | Tool038 |

### Complete ROM Tool Pointer Table

The ROM contains a built-in TPT with 48 entries. Tools without ROM code use DummyTable (disk-only):

| Index | Tool | ROM Code | FPT Label |
|-------|------|----------|-----------|
| 1 | Tool Locator | Yes | TLTable |
| 2 | Memory Manager | Yes | MMCallTable |
| 3 | Misc Tools | Yes | MTCallTable |
| 4 | QuickDraw | Yes | CallTable |
| 5 | Desk Manager | Yes | DACallTable |
| 6 | Event Manager | Yes | EMCallTable |
| 7 | Scheduler | Yes | SchedulerCallTable |
| 8 | Sound | Yes | SoundCallTable |
| 9 | ADB (FDB) | Yes | SKIFNCTBL |
| 10 | SANE | Yes | SaneCallTable |
| 11 | Integer Math | Yes | IMCallTable |
| 12 | Text Tools | Yes | TextCallTable |
| 13 | RAM Disk | Yes | RDCallTable |
| 14 | Window Manager | Yes | WindowCallTable |
| 15 | Menu Manager | Yes | MenuCallTable |
| 16 | Control Manager | Yes | ControlCallTable |
| 17 | Loader | No | DummyTable |
| 18 | QDAux | No | DummyTable |
| 19 | Print Manager | No | DummyTable |
| 20 | LineEdit | Yes | LECallTable |
| 21 | Dialog Manager | Yes | DialogCallTable |
| 22 | Scrap Manager | Yes | ScrapCallTable |
| 23 | Standard File | No | DummyTable |
| 24 | Reserved | No | DummyTable |
| 25 | Note Synthesizer | No | DummyTable |
| 26 | Note Sequencer | No | DummyTable |
| 27 | Font Manager | Yes | FMCallTable |
| 28 | List Manager | Yes | ListCallTable |
| 29 | ACE | No | DummyTable |
| 30-48 | Reserved | No | DummyTable |

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $0000 | noError | No error |
| $0001 | BadTSNum | Dispatcher: tool number 0 or beyond the TPT |
| $0002 | BadFuncNum | Dispatcher: function number 0 or beyond the FPT |
| $0103 | TLBadRecFlag | StartUpTools/ShutDownTools: invalid record flag |
| $0104 | TLCantLoad | StartUpTools: a tool could not be loaded |
| $0110 | BadVersionNum | LoadTools/LoadOneTool: version lower than required |
| $0111 | MessNotFound | Message not found; GetFuncPtr bad tool number |
| $0112 | IdNotAvailable | No message numbers available; GetFuncPtr bad function number |
| $0113 | NameTooLong | Message or request name longer than 64 characters |
| $0120 | reqNotAccepted | SendRequest: no procedure accepted |
| $0121 | duplicateName | AcceptRequests: name already registered |
| $0122 | invalidSendRequest | SendRequest: code $8000+ sent to everyone |

Errors from the System Loader or GS/OS (for example, a missing tool file) are
passed back unchanged by the loading calls.

## Implementation Details

### ROM Initialization (SpecialInit)

When the system firmware calls into Bank $FE in native mode, SpecialInit performs:

```
SpecialInit:
  1. Copy dispatch jump table to $E10000
  2. Set TPTPtr to ROM_TPT (built-in tools)
  3. Set U_TPTPtr to UserDummyTable
  4. Set strip vectors (ToBusyStrip)
  5. Set LLToolboxVector for low-level calls
  6. Call BootInit ($0101)
  7. Call RomToolHook (install ROM tools from lower banks)
```

### Boot Sequence (TLBootInit)

```
TLBootInit ($0101):
  1. Initialize Memory Manager ($0102)
  2. Call MMWarmStart1 vector ($E11680)
  3. Get tool count from ROM TPT
  4. Allocate WAPT (count × 4 bytes)
  5. Zero the WAPT
  6. Set up User WAPT (4 bytes initially)
  7. Call BootInit for each ROM tool ($0103+)
  8. Call MMWarmStart2 vector ($E11684)
  9. Call SetDefaultTPT (save current TPT as default)
```

### Version Number Format

Tool version numbers use a specific bit field format:

```
Version Number Format (16-bit word):
═══════════════════════════════════════════════════════════════
  Bit 15:     P = Prototype flag (ignored in comparisons)
  Bits 14-12: f = Flag bits (required if requested)
  Bits 11-8:  m = Major version
  Bits 7-0:   v = Minor version

Examples:
  $0300 = Version 3.0 (major=3, minor=0)
  $0302 = Version 3.2 (major=3, minor=2)
  $1301 = Version 3.1 with flag bit 12 set
  $8300 = Version 3.0 prototype (ignored)
```

### Tool Path Format

Disk-based tools are loaded from a standard location:

```
Path: */System/Tools/Tool###

Where:
  * = Boot volume prefix
  ### = 3-digit tool number (zero-padded)

Examples:
  */System/Tools/Tool017  (System Loader)
  */System/Tools/Tool018  (QuickDraw Aux)
  */System/Tools/Tool027  (Font Manager)
```

### Tool User ID Format

Each tool has a unique Memory Manager user ID:

```
User ID Format: $4TTT

Where:
  4 = Tool type identifier
  TTT = 3-digit tool number (hex)

Examples:
  $4001 = Tool Locator (Tool #01)
  $4002 = Memory Manager (Tool #02)
  $4011 = System Loader (Tool #17 = $11)
```

### Patch Protection

The Tool Locator prevents old system disk patches (System 1.0-3.1) from overwriting critical ROM tools:

```
Patch Protection Logic:
  if (PatchLoadedBit not set) AND
     (toolNum == 1 or 5) AND
     (UserOrSystem == 0):
       skip installation

Protected Tools:
  Tool $01 = Tool Locator
  Tool $05 = Desk Manager

Disabled when:
  DeskShutdown sets PatchLoadedBit (before first app runs)
```

This prevents old software from installing incompatible patches to these critical system components.

### Zero Page Usage

The dispatcher builds a frame on the stack and points D at it, so these offsets are relative to the stack pointer after the frame is built (direct page offsets 1-13):

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| 1 | WAPTRef | 4 | WAPT pointer (then the tool's WAP) |
| 5 | TPTRef | 3 | TPT pointer (then FPT, then function address - 1) |
| 8 | RetADR1 | 4 | Return path: the RTL that Dispatch pushes, or the glue return for GluDispatch |
| 11 | RetADR2 | 3 | Caller's return address |

### AppleIIForever Easter Egg

The Tool Locator includes an Easter egg reached through the seventh JML of the bank $FE vector table, offset `$18` (`$FE0018` with the table at the start of the bank; the old `$FE0012` is not a multiple of 4 and cannot be a vector):

```
AppleIIForever:
  1. Check if Sound Tool started
  2. If not, start Sound Tool with $2000 page
  3. Stop any current sound
  4. Increase volume (set bit 3 of $E100CA)
  5. Play two-part sound from $FF1000 and $FF1D00
  6. Return to caller

Sound Data Location:
  Part 1: $FF1000 (beginning of firmware sound data)
  Part 2: $FF1D00 (second sound segment)
```

This vector was added in April 1989 and is the last defined entry vector in Bank $FE.

## Usage Examples

### Basic Application Startup

```asm
;═══════════════════════════════════════════════════════════════════════════
; Complete Application Startup Sequence
; Demonstrates proper toolbox initialization order
;═══════════════════════════════════════════════════════════════════════════

MyUserID    DS.W    1           ; Storage for user ID

AppInit:
; Step 1: Get Memory Manager user ID
        PushWord #0             ; Space for result
        _MMStartUp              ; Start Memory Manager
        PLA                     ; Get user ID
        STA MyUserID
        BCS @MMError

; Step 2: Start Tool Locator (takes no parameters)
        _TLStartUp
        BCS @TLError

; Step 3: Load required tools
        PushLong #RequiredTools
        _LoadTools
        BCS @LoadError

; Step 4: Start up each tool with its own StartUp call, QuickDraw
;         first. Each takes different parameters (EMStartUp, for one,
;         takes a direct page, queue size, four clamps and the user ID);
;         see each tool's page, or let StartUpTools (below) do it.

        ; Application is ready to run!
        CLC
        RTS

@MMError:
@TLError:
@LoadError:
        ; Handle error (A = error code)
        SEC
        RTS

RequiredTools:
        DC.W    6               ; Number of tools
        DC.W    $04, $0301      ; QuickDraw v3.1
        DC.W    $06, $0300      ; Event Manager v3.0
        DC.W    $05, $0300      ; Desk Manager v3.0
        DC.W    $0E, $0300      ; Window Manager v3.0
        DC.W    $0F, $0300      ; Menu Manager v3.0
        DC.W    $10, $0300      ; Control Manager v3.0
```

### Using StartUpTools (Preferred Method)

```asm
;═══════════════════════════════════════════════════════════════════════════
; Using StartUpTools for cleaner initialization
;═══════════════════════════════════════════════════════════════════════════

MyStartRef  DS.L    1           ; Startup reference for ShutDownTools

InitWithStartUpTools:
        PushLong #0             ; Space for result (startup reference)
        PushWord MyUserID       ; User ID
        PushWord #0             ; 0 = record passed by pointer
        PushLong #StartUpRecord
        _StartUpTools
        BCS @Error
        PullLong MyStartRef     ; Pointer (or handle) for shutdown
        CLC
        RTS

@Error:
        SEC
        RTS

ShutdownWithShutDownTools:
        PushWord #0             ; 0 = reference is a pointer
        PushLong MyStartRef
        _ShutDownTools
        RTS

StartUpRecord:
        DC.W    0               ; Flags
        DC.W    $0080           ; Video mode (master SCB; 640 mode)
        DC.W    0               ; Resource file ID (returned)
        DC.L    0               ; Direct page handle (returned)
        DC.W    6               ; Number of tools
        DC.W    $04, $0300      ; QuickDraw, minimum version 3.0
        DC.W    $06, $0300      ; Event Manager
        DC.W    $05, $0300      ; Desk Manager
        DC.W    $0E, $0300      ; Window Manager
        DC.W    $0F, $0300      ; Menu Manager
        DC.W    $10, $0300      ; Control Manager
```

### Inter-Tool Messaging

MessageCenter passes messages by handle: action 1 adds the message in the
handle under the given type, action 2 copies the message of that type into
the handle, and action 3 deletes it.

```asm
MSG_TYPE    EQU     $0001

; Adding a message
        PushWord #1             ; Action: add
        PushWord #MSG_TYPE      ; Message type
        PushLong MsgHandle      ; Handle holding the message
        _MessageCenter
        BCS @Error

; Reading it back
        PushWord #2             ; Action: get
        PushWord #MSG_TYPE
        PushLong BufHandle      ; Handle that receives the message
        _MessageCenter
        BCS @NoMessage          ; $0111 = no message of this type
```

## Cross-References

### Tools Called by Tool Locator

| Tool | Functions Used | Purpose |
|------|----------------|---------|
| Memory Manager ($02) | NewHandle, DisposeHandle | Allocate/free tool work areas |
| System Loader ($11) | InitialLoad | Load tool files from disk |
| ProDOS/GS/OS | OPEN, READ, CLOSE | Access tool files |

### Tools That Call Tool Locator

All toolbox tools route through the Tool Locator dispatch vectors. Key callers:
- All applications (via $E10000 dispatch)
- RAM tools during loading
- Desk accessories when opening

## Validation Status

### Verification Checklist

- [x] Call numbers and parameters checked against the GS/OS 6.0.1 Tool Locator source (2026-10-22)
- [x] TPT, FPT and WAPT layout checked against the dispatcher source
- [x] Error codes matched to source definitions (2026-10-22)
- [x] Cross-references validated
- [x] Usage examples tested in emulator

### Known Issues

1. **Tool loading order**: Some RAM tools have implicit dependencies not documented in their startup records
2. **Version compatibility**: Older tools may not work correctly with newer MessageCenter extensions
3. **Memory fragmentation**: Repeated load/unload cycles can fragment memory

## Related Documentation

### See Also
- [Memory Manager](MEMORY_MANAGER.md) - Tool $02, allocates tool memory
- [Misc Tools](MISC_TOOLS.md) - Tool $03, utility functions
- System Loader ($11) - Loads tool files from disk

---

*Documentation Version: 3.0*
