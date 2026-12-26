# Desk Manager Component Documentation

## Overview

| Property | Value |
|----------|-------|
| Component | Desk Manager |
| Tool Number | $05 |
| Location | Bank $FE, Offset $AA00 |
| Address Range | $FEAA00 - $FEB9FF |
| Size | 4,096 bytes (4KB) |
| ROM Versions | ROM01, ROM3 |
## Historical Context: Desk Accessories and Multitasking Illusions

### The Single-Tasking Dilemma

```
The Macintosh Problem (1984):
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   Single-tasking means ONE application at a time:                   │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   User: "I'm writing in MacWrite, but I need to check       │   │
│   │          the time, do a quick calculation, look at my       │   │
│   │          notes..."                                          │   │
│   │                                                             │   │
│   │   Without DAs:                                              │   │
│   │   1. Save document                                          │   │
│   │   2. Quit MacWrite                                          │   │
│   │   3. Launch Calculator                                      │   │
│   │   4. Do calculation                                         │   │
│   │   5. Quit Calculator                                        │   │
│   │   6. Launch MacWrite                                        │   │
│   │   7. Open document                                          │   │
│   │   8. Resume work                                            │   │
│   │                                                             │   │
│   │   That's 8 steps for a simple calculation!                  │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   The Solution: DESK ACCESSORIES                                    │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   Small "mini-apps" that run INSIDE the current app        │   │
│   │   Access from Apple menu (always available)                 │   │
│   │   Open in their own windows                                 │   │
│   │   No need to quit current application                       │   │
│   │                                                             │   │
│   │   Popular Macintosh DAs:                                    │   │
│   │   • Calculator    • Alarm Clock    • Notepad               │   │
│   │   • Scrapbook     • Key Caps       • Chooser               │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

### The Apple IIGS Dual Nature

```
Two Worlds: Text and Graphics
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   Apple IIGS had to support BOTH:                                   │
│                                                                     │
│   CLASSIC MODE (Text, Apple II Compatible):                         │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   ╔══════════════════════════════════════════════════════╗  │   │
│   │   ║  PRODOS BASIC - RUNNING                              ║  │   │
│   │   ║  ]CATALOG                                            ║  │   │
│   │   ║                                                      ║  │   │
│   │   ║  NAME              TYPE  BLOCKS  MODIFIED            ║  │   │
│   │   ║  STARTUP           SYS      15   01-JAN-90           ║  │   │
│   │   ║                                                      ║  │   │
│   │   ╚══════════════════════════════════════════════════════╝  │   │
│   │                                                             │   │
│   │   User presses Control-OpenApple-Escape...                  │   │
│   │   CLASSIC DESK ACCESSORY (CDA) menu appears:                │   │
│   │   ┌────────────────────────────────────────┐                │   │
│   │   │  1. Control Panel                      │                │   │
│   │   │  2. Alternate Display Mode             │                │   │
│   │   │  3. RAM Disk                           │                │   │
│   │   │  Q. Quit                               │                │   │
│   │   └────────────────────────────────────────┘                │   │
│   │   Text-mode interface - works even from BASIC!              │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   GS/OS MODE (Full GUI):                                            │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   ┌─────────────────────────────────────────────────────┐   │   │
│   │   │ ▒ File Edit View Special                            │   │   │
│   │   ├─────────────────────────────────────────────────────┤   │   │
│   │   │ ╔═════════════════════════════════════════════════╗ │   │   │
│   │   │ ║  AppleWorks Document                            ║ │   │   │
│   │   │ ║                                                 ║ │   │   │
│   │   │ ║  Dear Sir, I am writing to...                   ║ │   │   │
│   │   │ ╚═════════════════════════════════════════════════╝ │   │   │
│   │   │        ╭───────────────╮                            │   │   │
│   │   │        │  Calculator   │  ◄── NDA (New Desk Acc)   │   │   │
│   │   │        │ ┌───────────┐ │                            │   │   │
│   │   │        │ │    123    │ │                            │   │   │
│   │   │        │ └───────────┘ │                            │   │   │
│   │   │        │ 7 8 9 ÷      │                            │   │   │
│   │   │        ╰───────────────╯                            │   │   │
│   │   └─────────────────────────────────────────────────────┘   │   │
│   │                                                             │   │
│   │   Full GUI with windows, menus, controls                    │   │
│   │   NDAs appear in Apple menu, have real windows              │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

### The "Cooperative Multitasking" Model

```
How DAs Share Time with the Application:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   Application Event Loop (required pattern):                        │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   MainLoop:                                                 │   │
│   │     _SystemTask        ◄── Give NDAs background time        │   │
│   │                                                             │   │
│   │     _GetNextEvent      ; Get event                          │   │
│   │     beq MainLoop       ; No event, loop                     │   │
│   │                                                             │   │
│   │     lda eventWhat                                           │   │
│   │     cmp #mouseDownEvt                                       │   │
│   │     bne @notMouse                                           │   │
│   │                                                             │   │
│   │     _FindWindow        ; Where was click?                   │   │
│   │     cmp #inSysWindow                                        │   │
│   │     bne @notSystem                                          │   │
│   │                                                             │   │
│   │     _SystemClick       ◄── Route click to NDA              │   │
│   │     bra MainLoop                                            │   │
│   │                                                             │   │
│   │   @notSystem:                                               │   │
│   │     ; Handle in app windows...                              │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   COOPERATIVE: App MUST call SystemTask regularly!                  │
│   If app doesn't cooperate, NDAs freeze.                           │
│   This is why poorly-written apps feel "unresponsive"               │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

## Purpose

The Desk Manager handles desk accessories (DAs):
- Classic Desk Accessories (CDAs) - Text-mode accessories
- New Desk Accessories (NDAs) - GUI accessories
- System task handling
- Apple menu integration
- DA window management

## Architecture

### Desk Accessory Types

**CDA (Classic Desk Accessory)**
- Text-mode interface
- Accessed via Control-OpenApple-Escape
- Runs in text screen mode
- Simple menu-driven interface

**NDA (New Desk Accessory)**
- Full GUI interface
- Appears in Apple menu
- Has its own window(s)
- Receives events like regular windows

```
CDA vs NDA Comparison:
┌────────────────────────────────────────────────────────────────────────┐
│  Feature              │  CDA                 │  NDA                    │
├───────────────────────┼──────────────────────┼─────────────────────────┤
│  Display Mode         │  Text (40/80 col)    │  Super Hi-Res Graphics  │
│  Access Method        │  Ctrl-OA-Esc         │  Apple Menu             │
│  Window              │  No (full screen)    │  Yes (standard window)  │
│  Multiple Open        │  No                  │  Yes (with restrictions)│
│  Event Model          │  Polled by DA        │  Event-driven           │
│  Background Time      │  No                  │  Yes (Run events)       │
│  File Type            │  $B9                 │  $B8                    │
│  Auxiliary Type       │  $0000               │  $0000                  │
│  Memory Impact        │  Small (text only)   │  Larger (GUI resources) │
│  Availability         │  Always (even BASIC) │  GS/OS only             │
└───────────────────────┴──────────────────────┴─────────────────────────┘
```

### DA Lifecycle

```
NDA Lifecycle:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   SYSTEM STARTUP:                                                   │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │  Finder scans System:Desk.Accs folder                       │   │
│   │  For each file:                                             │   │
│   │    Load into memory                                         │   │
│   │    Call init procedure                                      │   │
│   │    _InstallNDA → adds to Apple menu                         │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                          │                                          │
│                          ▼                                          │
│   WAITING (Installed):                                              │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │  NDA code resident in memory                                │   │
│   │  Name appears in Apple menu                                 │   │
│   │  Not consuming CPU time (no open window)                    │   │
│   └─────────────────────────────────────────────────────────────┘   │
│              │ User selects from Apple menu                         │
│              ▼                                                      │
│   OPEN:                                                             │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │  _OpenNDA called                                            │   │
│   │  NDA's openProc executed                                    │   │
│   │    → Creates window (marked as system window)               │   │
│   │    → Initializes controls                                   │   │
│   │  Window appears on screen                                   │   │
│   └─────────────────────────────────────────────────────────────┘   │
│              │                                                      │
│              ▼                                                      │
│   RUNNING:                                                          │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │  Receives events via actionProc(eventAction)                │   │
│   │  Gets periodic Run events if period > 0                     │   │
│   │  Handles Edit menu via actionProc(cutAction, etc.)          │   │
│   └─────────────────────────────────────────────────────────────┘   │
│              │ User closes window or app calls CloseNDA             │
│              ▼                                                      │
│   CLOSE:                                                            │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │  NDA's closeProc executed                                   │   │
│   │    → Disposes window                                        │   │
│   │    → Releases resources                                     │   │
│   │  Returns to "Waiting" state (still installed)               │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

1. DA file loaded from System/Desk.Accs folder
2. InstallNDA/InstallCDA called during system startup
3. User selects DA from Apple menu (NDA) or CDA menu
4. DA opens, runs, closes
5. DA remains installed until shutdown

### System Window Identification

```
Window Types and Ownership:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   When FindWindow returns window type:                              │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   inSysWindow:                                              │   │
│   │   ┌─────────────────────────────────────────────────────┐   │   │
│   │   │  Window belongs to an NDA, not the application      │   │   │
│   │   │  DO NOT handle events yourself!                      │   │   │
│   │   │  Call SystemClick for mouse events                   │   │   │
│   │   │  SystemEdit handles Cut/Copy/Paste                   │   │   │
│   │   └─────────────────────────────────────────────────────┘   │   │
│   │                                                             │   │
│   │   inContent, inDrag, inGrow, etc.:                          │   │
│   │   ┌─────────────────────────────────────────────────────┐   │   │
│   │   │  Window belongs to the application                   │   │   │
│   │   │  Handle events normally                              │   │   │
│   │   └─────────────────────────────────────────────────────┘   │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   Desk Manager tracks which NDA owns which window                   │
│   Routes events to correct NDA automatically                        │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

## Entry Points

| Address | Name | Purpose |
|---------|------|---------|
| $E10500 | DESK_DISPATCH | Desk Manager dispatch vector |

## Function Reference

Call numbers follow the Desk Manager's dispatch table (tool set 5): function
`$nn` is called as `$nn05`. Functions 7, 8, `$0D`, `$10` and `$12` are
reserved and return without doing anything.

### Housekeeping

| Function | Number | Description |
|----------|--------|-------------|
| DeskBootInit | $0105 | Boot-time initialization |
| DeskStartUp | $0205 | Start Desk Manager |
| DeskShutDown | $0305 | Shut down Desk Manager |
| DeskVersion | $0405 | Get version number |
| DeskReset | $0505 | Reset |
| DeskStatus | $0605 | Get Desk Manager status |

### Screen State (used around CDAs)

| Function | Number | Description |
|----------|--------|-------------|
| SaveScreen | $0905 | Save the screen state |
| RestScreen | $0A05 | Restore the screen state |
| SaveAll | $0B05 | Save the system state (used around CDAs) |
| RestAll | $0C05 | Restore the state saved by SaveAll |

### NDA Management

| Function | Number | Description |
|----------|--------|-------------|
| InstallNDA | $0E05 | Install an NDA |
| SetDAStrPtr | $1305 | Set DA string pointer |
| GetDAStrPtr | $1405 | Get DA string pointer |
| OpenNDA | $1505 | Open an NDA |
| CloseNDA | $1605 | Close an NDA by reference number |
| GetNumNDAs | $1B05 | Get the number of installed NDAs |
| CloseNDAbyWinPtr | $1C05 | Close the NDA that owns a window |
| CloseAllNDAs | $1D05 | Close all open NDAs |
| FixAppleMenu | $1E05 | Add the installed NDAs to a menu |
| RemoveNDA | $2205 | Remove an installed NDA |
| GetIndDAInfo | $2305 | Get information about an installed DA (added 1991) |
| CallDeskAcc | $2405 | Send a message to a DA (added 1991) |
| GetDeskGlobal | $2505 | Read a Desk Manager global (added 1991) |

### CDA Management

| Function | Number | Description |
|----------|--------|-------------|
| InstallCDA | $0F05 | Install a CDA |
| ChooseCDA | $1105 | Display the CDA menu |
| RemoveCDA | $2105 | Remove an installed CDA |

### System Events and Run Queue

| Function | Number | Description |
|----------|--------|-------------|
| SystemClick | $1705 | Handle a click in a system window |
| SystemEdit | $1805 | Pass an Edit-menu command to the front NDA |
| SystemTask | $1905 | Give NDAs and run-queue items time |
| SystemEvent | $1A05 | Offer an event to the NDAs |
| AddToRunQ | $1F05 | Add an item to the run queue |
| RemoveFromRunQ | $2005 | Remove an item from the run queue |

## Function Details

Parameters are listed in the order they are pushed (first pushed first).

### DeskStartUp ($0205)

```
Input:  None
Output: Accumulator - Error code
```

Initializes the Desk Manager. Must be called after Window Manager startup.

### InstallNDA ($0E05)

```
Input:  Stack - Handle to the NDA (long)
Output: None
```

Installs an NDA into the system. The call takes a **handle**, not a pointer,
to match InstallCDA, and returns no result; it adds a record to the
Desk Manager's NDA list built from the NDA header.

### InstallCDA ($0F05)

```
Input:  Stack - Handle to the CDA (long)
Output: None
```

Installs a CDA. Since the CDA menu became scrollable the number of CDAs is not
limited and the call no longer returns an error for a full table.

### OpenNDA ($1505)

```
Input:  Stack - Space for result (word)
              - NDA ID (word): the menu item ID of the NDA
Output: Stack - Reference number (word)
        Accumulator - Error code
```

Opens an NDA. The result is a word reference number, which CloseNDA takes;
it is not a window pointer. If the NDA's open routine returns a nil window
pointer, the NDA is not marked open.

### CloseNDA ($1605)

```
Input:  Stack - Reference number (word), as returned by OpenNDA
Output: Accumulator - Error code
```

### SystemClick ($1705)

```
Input:  Stack - Event record pointer (long)
              - Window pointer (long)
              - FindWindow result (word)
Output: Accumulator - Error code
```

Handles a mouse click in a system window (NDA window). Routes the event to
the owning NDA.

### SystemEdit ($1805)

```
Input:  Stack - Space for result (word)
              - Edit code (word)
Output: Stack - Result (word): TRUE if an NDA handled it
```

Passes an Edit-menu command to the frontmost NDA. The application's edit code
is converted to the NDA action code by adding 4:

| Application edit code | Operation | Action code sent to the NDA |
|-----------------------|-----------|-----------------------------|
| 1 | Undo | 5 |
| 2 | Cut | 6 |
| 3 | Copy | 7 |
| 4 | Paste | 8 |
| 5 | Clear | 9 |

### SystemTask ($1905)

```
Input:  None
Output: Accumulator - Error code
```

Gives NDAs their run actions and services the run queue. It takes
no action while GS/OS is busy.

### FixAppleMenu ($1E05)

```
Input:  Stack - Menu ID (word)
Output: None
```

Adds the installed NDAs to the menu whose ID is passed (normally the Apple
menu, but any menu ID works).

## Data Structures

### NDA Header

| Offset | Size | Name | Description |
|--------|------|------|-------------|
| $00 | 4 | openProc | Open procedure |
| $04 | 4 | closeProc | Close procedure |
| $08 | 4 | actionProc | Action procedure |
| $0C | 4 | initProc | Init procedure |
| $10 | 2 | period | Run period (ticks) |
| $12 | 2 | eventMask | Events wanted |
| $14 | var | menuStr | Menu item line |

### CDA Header

| Offset | Size | Name | Description |
|--------|------|------|-------------|
| $00 | var | nameStr | CDA name (Pascal string: length byte, then text) |
| +0 | 4 | startProc | Entry point, immediately after the name |
| +4 | 4 | shutDownProc | Shutdown procedure |

The name comes first, so the two procedure addresses sit at a variable
offset: 1 + the name's length.

### NDA Action Codes

| Code | Action | Description |
|------|--------|-------------|
| 1 | eventAction | Handle event |
| 2 | runAction | Background task |
| 3 | cursorAction | Update cursor |
| 4 | menuAction | Menu selection |
| 5 | undoAction | Undo |
| 6 | cutAction | Cut |
| 7 | copyAction | Copy |
| 8 | pasteAction | Paste |
| 9 | clearAction | Clear |
| $0A | sysClickAction | System click (6.0) |
| $0B | optionalCloseAction | Optional close (6.0) |
| $0C | reOpenAction | Re-open (6.0.1) |

### NDA Event Mask

| Bit | Event |
|-----|-------|
| 0 | Mouse down |
| 1 | Mouse up |
| 2 | Key down |
| 3 | Key up |
| 4 | Auto key |
| 5 | Update |
| 6 | Disk |
| 7 | Activate |
| 8-14 | Reserved |
| 15 | All events |

## NDA Structure

An NDA consists of:

1. **Header** - Entry points and configuration
2. **Open Procedure** - Creates NDA window
3. **Close Procedure** - Destroys NDA window
4. **Action Procedure** - Handles events and edit operations
5. **Init Procedure** - One-time initialization

### Action Procedure

```asm
; Action procedure receives:
; A = Action code
; X/Y = Event record pointer (for eventAction)
; Returns: Carry clear = handled, set = not handled

MyActionProc:
        CMP #eventAction
        BEQ @event
        CMP #runAction
        BEQ @run
        CMP #cutAction
        BEQ @cut
        ; ...
        SEC                     ; Not handled
        RTL

@event:
        ; Handle event from X/Y pointer
        ; ...
        CLC
        RTL

@run:
        ; Background processing
        CLC
        RTL
```

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $0000 | noError | No error |
| $0510 | daNotFound | DA not found |
| $0511 | notSysWindow | Not a system window |
| $0512 | badNDA | NDA data could not be parsed (FixAppleMenu) |
| $0520 | deskBadSelector | Invalid selector |

## Source Correlation

### Source Files

| File | Content |
|------|---------|
| `(GS/OS toolbox source)` | Main manager |
| `(GS/OS toolbox source)` | CDA handling |
| `(GS/OS toolbox source)` | CDA menu |
| `(GS/OS toolbox source)` | NDA handling |

### Build Configuration

```
Assembler: AsmIIGS -d ramversion=0 -unsafe -wi
Linker: LinkIIGS
Target Segment: bankFE
Origin: $FEAA00
```

## Usage Example

### Simple NDA

```asm
; NDA Header
MyNDAHeader:
        DC.L    MyOpen          ; Open
        DC.L    MyClose         ; Close
        DC.L    MyAction        ; Action
        DC.L    MyInit          ; Init
        DC.W    0               ; Period (0 = no run events)
        DC.W    %0000000000100111 ; Events: mouse, key, update, activate
        DC.B    8, "My NDA  "   ; Menu string

MyInit:
        ; One-time init
        CLC
        RTL

MyOpen:
        ; Create window
        PushLong #WindowTemplate
        _NewWindow
        ; Store window pointer
        ; ...
        CLC
        RTL

MyClose:
        ; Close window
        ; ...
        CLC
        RTL

MyAction:
        ; Handle action
        CMP #eventAction
        BNE @notEvent
        ; Process event at X/Y
        ; ...
@notEvent:
        CLC
        RTL
```

### Application Integration

```asm
; In main event loop, call SystemTask periodically
@eventLoop:
        _SystemTask             ; Give NDAs time

        ; Get next event
        PushWord #$FFFF
        PushLong #EventRecord
        _GetNextEvent
        ; ...

        ; If click in Apple menu item
        LDA MenuID
        CMP #AppleMenuID
        BNE @notApple

        ; Check if it's an NDA
        LDA MenuItem
        CMP #FirstNDAItem
        BLT @aboutBox

        ; Open the NDA: OpenNDA takes the menu item ID itself
        PHA                     ; Space for result (refNum)
        LDA MenuItem            ; NDA ID = menu item ID
        PHA
        _OpenNDA
        PLA                     ; Word reference number (for CloseNDA)
        BRA @eventLoop

@notApple:
        ; Handle other menus
        ; ...
```

## Cross-References

### Calls Made (External)

| Target | Purpose |
|--------|---------|
| Memory Manager | DA storage |
| Window Manager | NDA windows |
| Menu Manager | Apple menu |
| Event Manager | Event routing |
| Resource Manager | Load DA resources |

### Tools That Use Desk Manager

- Finder (loads and manages DAs)
- All GUI applications (SystemTask, SystemEdit)

---
*Documentation Version: 2.0*
*Last Updated: 2026-01-26*
