# Desk Manager Documentation (Tool #05)

| Property | Value |
|----------|-------|
| Component | Desk Manager Documentation (Tool #05) |
| Tool Number | $05 |
| Location | Bank $FE |
| Address Range | $FEAA00 - $FEB9FF |
| Size | 4,096 bytes |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/Desk/` |


> **Note:** This file contains ROM-level details. For the complete unified documentation, see [docs/api/toolbox/DESK_MANAGER.md](../../../api/toolbox/DESK_MANAGER.md).

Source: `GSToolbox/Desk/`
ROM Location: Banks $FD-$FE (Toolbox)
Version: 3.0
Tool Number: $05

## Overview

The Desk Manager handles Desk Accessories (DAs) for the Apple IIGS, supporting both Classic Desk Accessories (CDAs) that run in text mode and New Desk Accessories (NDAs) that run as windows in the desktop environment. It manages the Apple menu, DA installation, and DA execution.

### Key Features

1. **CDA support** - Text-mode accessories (Control-OpenApple-Escape)
2. **NDA support** - Graphical window accessories
3. **Apple menu** - Manages DA entries
4. **Run queue** - Periodic task scheduling
5. **Event routing** - Dispatch events to active NDAs

## DA Types

### Classic Desk Accessories (CDAs)

```
CDA Characteristics:
  - Run in text mode
  - Invoked by Control-OpenApple-Escape
  - Full screen access
  - Suspend current application
  - Located in */System/Desk.Accs/

CDA Structure:
  - Open routine
  - Close routine
  - Name for menu
```

### New Desk Accessories (NDAs)

```
NDA Characteristics:
  - Run in desktop windows
  - Selected from Apple menu
  - Coexist with application
  - Event-driven
  - Located in */System/Desk.Accs/

NDA Structure:
  - Open routine (creates window)
  - Close routine (destroys window)
  - Action routine (handles events)
  - Init routine (startup)
  - Period (for run queue)
  - Event mask
```

## NDA Record

```
NDA Record ($24 bytes):
  ┌────────────────────────────────────────┐
  │ o_NDAStatus    (2) - Status flags      │
  │ o_Open         (4) - Open routine      │
  │ o_Close        (4) - Close routine     │
  │ o_Action       (4) - Action routine    │
  │ o_Init         (4) - Init routine      │
  │ o_Period       (2) - Service period    │
  │ o_EventMask    (2) - Event mask        │
  │ o_LastServiced (4) - Last service time │
  │ o_WindowPtr    (4) - Window pointer    │
  │ o_Handle       (4) - NDA handle        │
  │ o_UserID       (2) - User ID           │
  └────────────────────────────────────────┘
```

## NDA Action Codes

```
Action Routine Messages:
  DAEventCode (1)      - Handle event
  DARunCode (2)        - Periodic run
  DACursorCode (3)     - Adjust cursor
  DAMenuCode (4)       - Menu selected
  DAUndoCode (5)       - Undo
  DACutCode (6)        - Cut
  DACopyCode (7)       - Copy
  DAPasteCode (8)      - Paste
  DAClearCode (9)      - Clear
  sysClickAction (10)  - System click
  optionalCloseAction (11) - Close request
  reOpenAction (12)    - Reopen request
```

## Run Queue

```
Run Queue Item:
  ┌────────────────────────────────────────┐
  │ o_NextItemPtr  (4) - Next in queue     │
  │ o_RunPeriod    (2) - Run period        │
  │ o_Signature    (2) - $A55A marker      │
  │ o_RunService   (4) - Last service      │
  │ o_RunEntry     (-) - Code entry        │
  └────────────────────────────────────────┘

Purpose:
  - Background task scheduling
  - Periodic NDA servicing
  - Timer-based callbacks
```

## Tool Calls

### Initialization

| Call | Number | Description |
|------|--------|-------------|
| DeskBootInit | $0105 | Boot-time initialization |
| DeskStartUp | $0205 | Application startup |
| DeskShutDown | $0305 | Application shutdown |
| DeskVersion | $0405 | Get version number |
| DeskReset | $0505 | Reset |
| DeskStatus | $0605 | Check if active |

### NDA Management

| Call | Number | Description |
|------|--------|-------------|
| InstallNDA | $0905 | Install NDA |
| RemoveNDA | $0A05 | Remove NDA |
| OpenNDA | $0B05 | Open NDA window |
| CloseNDA | $0C05 | Close NDA window |
| GetNumNDAs | $0D05 | Get NDA count |

### CDA Management

| Call | Number | Description |
|------|--------|-------------|
| InstallCDA | $0E05 | Install CDA |
| RemoveCDA | $0F05 | Remove CDA |
| ChooseCDA | $1005 | Display CDA menu |

### Apple Menu

| Call | Number | Description |
|------|--------|-------------|
| FixAppleMenu | $1105 | Update Apple menu |
| GetDeskAccInfo | $1205 | Get DA information |

### Run Queue

| Call | Number | Description |
|------|--------|-------------|
| AddToRunQ | $1305 | Add to run queue |
| RemoveFromRunQ | $1405 | Remove from queue |

### System

| Call | Number | Description |
|------|--------|-------------|
| SystemClick | $1505 | Handle system window click |
| CloseNDAbyWinPtr | $1605 | Close by window |
| GetDeskGlobal | $1705 | Get global |
| SetDeskGlobal | $1805 | Set global |

## CDA Menu Interface

```
CDA Menu Invocation:
  Control-OpenApple-Escape

Menu Display:
  - Text mode screen
  - Lists installed CDAs
  - Arrow key navigation
  - Return selects
  - Escape exits

Operation:
  1. Suspend current application
  2. Save screen state
  3. Display CDA menu
  4. Run selected CDA
  5. Restore screen state
  6. Resume application
```

## NDA Event Flow

```
Event Dispatch:
  1. TaskMaster gets event
  2. If front window is NDA:
     - Route to NDA Action routine
     - Pass event record
  3. NDA processes event
  4. Returns to TaskMaster

Event Mask:
  - Specifies which events NDA wants
  - Filters unwanted events
  - Standard event mask bits
```

## Apple Menu Management

```
FixAppleMenu:
  1. Clears existing DA entries
  2. Adds separator after "About"
  3. Inserts NDA menu items
  4. Sorts alphabetically

NDA Menu Items:
  - From NDA resource
  - Pascal string format
  - Unique menu item IDs
```

## Source Files

| File | Description |
|------|-------------|
| desk.asm | Desk Manager implementation |
| Desk.Equates.asm | Equates and structures |
| CDACalls.asm | CDA handling |
| CDAMenu.asm | CDA menu display |
| NDACalls.asm | NDA handling |
| desk.loader.asm | Loader segment |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| Window Manager | NDA windows |
| Menu Manager | Apple menu |
| Event Manager | Event routing |
| Scheduler | Run queue |
| Control Panel | System CDAs |

## References

- GSToolbox/Desk/
- Apple IIGS Toolbox Reference Volume 1