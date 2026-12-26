# ADB Manager Documentation (Tool #09)

| Property | Value |
|----------|-------|
| Component | ADB Manager Documentation (Tool #09) |
| Tool Number | $09 |
| Location | Banks $FD-$FE (Toolbox) |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/ADB/` |


Source: `GSToolbox/ADB/`
ROM Location: Banks $FD-$FE (Toolbox)
Version: 3.0
Tool Number: $09

## Overview

The ADB Manager (Apple Desktop Bus Manager) provides an interface to the Apple Desktop Bus hardware. It communicates with the Single-Chip-Microcontroller (SKI) which handles the actual ADB protocol, and manages device polling, SRQ handling, and keyboard/mouse integration.

### Key Features

1. **Device communication** - Send/receive ADB commands
2. **SRQ handling** - Service Request Queue polling
3. **Keyboard support** - Key codes and modifiers
4. **Mouse support** - Button and movement tracking
5. **Device registration** - Custom ADB handlers

## Hardware Architecture

### ADB Bus

```
ADB Bus Architecture:
  ┌─────────────────────────────────────────────────────────────┐
  │                      Apple IIGS                              │
  │  ┌──────────┐    ┌────────────┐    ┌──────────────────┐    │
  │  │   CPU    │◄──►│    SKI     │◄──►│   ADB Bus        │    │
  │  │          │    │ (GLU Chip) │    │   ┌─────────┐    │    │
  │  │          │    │            │    │   │Keyboard │    │    │
  │  └──────────┘    └────────────┘    │   └─────────┘    │    │
  │                                     │   ┌─────────┐    │    │
  │  $C026 = Command/Status            │   │  Mouse  │    │    │
  │  $C027 = Data                      │   └─────────┘    │    │
  └─────────────────────────────────────────────────────────────┘
```

### SKI Communication

```
SKI Protocol:
  1. Wait for CMDFULL clear
  2. Write command to $C026
  3. Wait for STATUSBIT set
  4. Read status from $C027
  5. Transfer data if needed
```

## Device Addresses

| Address | Default Device |
|---------|----------------|
| 0 | Host (reserved) |
| 1 | Primary keyboard |
| 2 | Mouse |
| 3 | Secondary keyboard |
| 4-7 | Additional devices |
| 8-15 | Relocatable |

## Tool Calls

### Initialization

| Call | Number | Description |
|------|--------|-------------|
| ADBBootInit | $0109 | Boot initialization |
| ADBStartUp | $0209 | Application startup |
| ADBShutDown | $0309 | Application shutdown |
| ADBVersion | $0409 | Get version number |
| ADBReset | $0509 | Reset |
| ADBStatus | $0609 | Check if active |

### Low-Level Access

| Call | Number | Description |
|------|--------|-------------|
| SendInfo | $0909 | Send ADB command with data |
| ReadADBDevice | $0A09 | Read from device register |
| SyncADBReceive | $0B09 | Synchronous read |
| AsyncADBReceive | $0C09 | Asynchronous read |

### Keyboard Support

| Call | Number | Description |
|------|--------|-------------|
| GetKeyInfo | $0D09 | Get keyboard state |
| ClearKeyInfo | $0E09 | Clear keyboard buffer |
| SetKeyInfo | $0F09 | Set keyboard state |
| ReadKeyMicroData | $1009 | Read keyboard micro |
| ReadKeyMicroMemory | $1109 | Read micro memory |

### Mouse Support

| Call | Number | Description |
|------|--------|-------------|
| GetMouseInfo | $1209 | Get mouse state |
| ClearMouseInfo | $1309 | Clear mouse data |
| SetMouseInfo | $1409 | Set mouse state |

### Device Management

| Call | Number | Description |
|------|--------|-------------|
| SetADBInfo | $1509 | Set completion routine |
| GetADBInfo | $1609 | Get device info |
| AbortADB | $1709 | Abort pending operation |
| ResetADB | $1809 | Reset entire bus |

## SRQ Handling

### Service Request Queue

```
SRQ Flow:
  1. Device asserts SRQ line
  2. SKI generates interrupt
  3. ADB handler polls devices
  4. Identifies requesting device
  5. Updates SRQ table
  6. Posts event if needed
```

### SRQ Polling

```
VBL Interrupt:
  - Check all active addresses
  - Talk to devices with SRQ
  - Clear SRQ after service
  - Update modifier/button state
```

## Keyboard Data

### Key Code Format

```
Key Event:
  Bit 7: 0 = key down, 1 = key up
  Bits 6-0: Key code

Example:
  $1E = 'A' key down
  $9E = 'A' key up
```

### Modifier Tracking

```
Modifier State Updated:
  - On any key event
  - Stored in KbdModifiers
  - Available via GetKeyInfo
```

## Mouse Data

### Mouse Movement

```
Mouse Delta:
  - Accumulated since last read
  - Scaled by mouse settings
  - Cleared after GetMouseInfo
```

### Button State

```
Button Bits:
  Bit 7: Button 0 (0=down)
  Bit 6: Button 1 (0=down)
```

## Completion Routines

### Async Completion

```
Completion Routine:
  Called when async operation completes
  Receives:
    - Command completed
    - Data buffer pointer
    - Actual length
    - Status code
```

## Source Files

| File | Description |
|------|-------------|
| adb.asm | Complete ADB Manager source |
| adb.equates | ADB constants |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| Event Manager | Keyboard/mouse events |
| Desk Manager | System event handling |
| Control Panel | Keyboard settings |
| Misc Tools | Interrupt vectors |

## References

- GSToolbox/ADB/adb.asm
- Apple IIGS Hardware Reference
- Apple Desktop Bus Specification