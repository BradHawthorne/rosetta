# MediaCtl - Media Control Tool Application

## Overview

| Property | Value |
|----------|-------|
| Application | MediaCtl (Media Control) |
| Type | CDEV + NDA + Drivers |
| Location | System Software (multimedia) |
| Source Path | `A.U.G/MediaCtl/` |
| Language | 65816 Assembly, C |
| Dependencies | Media Control Tool ($26), SCSI Manager |
| File Type | Multiple components |

## Purpose

MediaCtl provides control and configuration for external media devices such as laserdisc players and industrial VCRs. Features include:

- **Device Control** - Play, pause, stop, seek
- **Frame Positioning** - Precise frame-accurate access
- **Chapter Navigation** - Jump to chapters/segments
- **Serial Communication** - RS-232 device control
- **Driver Framework** - Extensible driver architecture

## Source Structure

```
A.U.G/MediaCtl/
├── MediaCtlNDA/       # Control panel NDA
├── MediaCtlCDev/      # System preferences CDEV
├── AppleCDSC/         # Apple CD-SC driver
├── Pioneer2000/       # Pioneer LD-V2000 driver
├── P4200/             # Pioneer LD-V4200 driver
├── BuildEverything    # Master build script
└── Release Notes.MediaCtl
```

## Architecture

```
MediaCtl Architecture
════════════════════════════════════════════════════════════════

┌─────────────────────────────────────────────────────────────┐
│                    Application Layer                         │
│  ┌───────────────┐    ┌───────────────┐                     │
│  │ MediaCtl NDA  │    │ MediaCtl CDEV │                     │
│  │ (user control)│    │ (configuration)│                     │
│  └───────┬───────┘    └───────┬───────┘                     │
│          │                    │                              │
│          └────────────┬───────┘                             │
│                       │                                      │
├───────────────────────┼─────────────────────────────────────┤
│                       ▼                                      │
│         Media Control Tool ($26)                            │
│         • Unified device API                                │
│         • Command abstraction                               │
│         • Status reporting                                  │
│                       │                                      │
├───────────────────────┼─────────────────────────────────────┤
│                       ▼                                      │
│              Device Drivers                                  │
│  ┌──────────┐  ┌──────────┐  ┌──────────┐                  │
│  │ AppleCD  │  │ Pioneer  │  │ Pioneer  │                  │
│  │   SC     │  │  2000    │  │  4200    │                  │
│  │ Driver   │  │  Driver  │  │  Driver  │                  │
│  └────┬─────┘  └────┬─────┘  └────┬─────┘                  │
│       │             │             │                          │
├───────┼─────────────┼─────────────┼─────────────────────────┤
│       │             │             │                          │
│       ▼             ▼             ▼                          │
│     SCSI         RS-232        RS-232                       │
│    (CD-ROM)     (Serial)      (Serial)                      │
│       │             │             │                          │
└───────┼─────────────┼─────────────┼─────────────────────────┘
        │             │             │
        ▼             ▼             ▼
   ┌─────────┐  ┌──────────┐  ┌──────────┐
   │ CD-ROM  │  │ Laserdisc│  │ Laserdisc│
   │ Drive   │  │ LD-V2000 │  │ LD-V4200 │
   └─────────┘  └──────────┘  └──────────┘
```

## Supported Devices

### CD-ROM Drives

| Device | Interface | Driver |
|--------|-----------|--------|
| Apple CD-SC | SCSI | AppleCDSC |
| Apple CD-150 | SCSI | AppleCDSC |
| Apple CD-300 | SCSI | AppleCDSC |

### Laserdisc Players

| Device | Interface | Driver |
|--------|-----------|--------|
| Pioneer LD-V2000 | RS-232 | Pioneer2000 |
| Pioneer LD-V4200 | RS-232 | P4200 |
| Pioneer LD-V6000A | RS-232 | Pioneer2000 |
| Sony LDP-2000 | RS-232 | (compatible) |

## User Interface

### MediaCtl NDA

```
Media Control NDA
════════════════════════════════════════════════════════════════

┌─────────────────────────────────────────────────────────────┐
│ ≡                    Media Control                    □ ○   │
├─────────────────────────────────────────────────────────────┤
│                                                              │
│  Device: [Pioneer LD-V4200    ▼]                            │
│                                                              │
│  Status: Playing                                            │
│                                                              │
│  ┌─────────────────────────────────────────────────────┐   │
│  │  Frame:  12345 / 54000    Chapter:  3 / 12         │   │
│  │  Time:   00:05:24.12                                │   │
│  └─────────────────────────────────────────────────────┘   │
│                                                              │
│        ┌────────────────────────────────────────┐          │
│        │  ⏮  │  ◀◀  │  ⏸  │  ▶▶  │  ⏭  │  ⏏  │          │
│        │ Prev │ Rew  │Pause│ FF   │ Next │Eject│          │
│        └────────────────────────────────────────┘          │
│                                                              │
│  Go To:                                                     │
│    Frame:   [_______]  [ Go ]                              │
│    Chapter: [___]      [ Go ]                              │
│    Time:    [__:__:__] [ Go ]                              │
│                                                              │
│  Speed: ────────●──────────  1x                            │
│         -8x              8x                                 │
│                                                              │
└─────────────────────────────────────────────────────────────┘
```

### MediaCtl CDEV

```
Media Control Settings
════════════════════════════════════════════════════════════════

┌─────────────────────────────────────────────────────────────┐
│                    Media Control Settings                    │
├─────────────────────────────────────────────────────────────┤
│                                                              │
│  Device Configuration:                                      │
│                                                              │
│  Device Type: [Laserdisc Player  ▼]                        │
│  Model:       [Pioneer LD-V4200  ▼]                        │
│  Connection:  [Serial Port 1     ▼]                        │
│                                                              │
│  Serial Settings:                                           │
│    Baud Rate: [4800  ▼]                                    │
│    Data Bits: [8     ▼]                                    │
│    Parity:    [None  ▼]                                    │
│    Stop Bits: [1     ▼]                                    │
│                                                              │
│  ☑ Auto-detect device at startup                           │
│  ☐ Enable still-frame mode                                 │
│                                                              │
│              [ Test ]  [ Apply ]  [ Cancel ]               │
│                                                              │
└─────────────────────────────────────────────────────────────┘
```

## Media Control Commands

### Transport Control

| Command | Description |
|---------|-------------|
| Play | Start playback |
| Pause | Pause playback |
| Stop | Stop playback |
| Fast Forward | High-speed forward |
| Rewind | High-speed reverse |
| Eject | Eject disc |

### Navigation

| Command | Description |
|---------|-------------|
| Seek Frame | Go to specific frame |
| Seek Chapter | Go to chapter |
| Seek Time | Go to time code |
| Step Forward | Advance one frame |
| Step Reverse | Go back one frame |

### Status Queries

| Query | Returns |
|-------|---------|
| Current Frame | Frame number |
| Current Chapter | Chapter number |
| Current Time | Time code (HH:MM:SS.FF) |
| Disc Status | Playing/Paused/Stopped |
| Disc Type | CLV/CAV/CD |

## Driver Interface

### Driver Entry Points

```c
// Driver structure
typedef struct {
    Word    version;        // Driver version
    Word    flags;          // Capability flags
    ProcPtr init;           // Initialize driver
    ProcPtr command;        // Send command
    ProcPtr status;         // Get status
    ProcPtr close;          // Close driver
} MediaDriver;
```

### Command Codes

| Code | Command |
|------|---------|
| $0001 | mcPlay |
| $0002 | mcPause |
| $0003 | mcStop |
| $0004 | mcSeekFrame |
| $0005 | mcSeekChapter |
| $0006 | mcSeekTime |
| $0007 | mcStepForward |
| $0008 | mcStepReverse |
| $0009 | mcFastForward |
| $000A | mcRewind |
| $000B | mcEject |
| $000C | mcGetStatus |

## Build Configuration

```makefile
# From BuildEverything

# MediaCtl NDA
Assembler: AsmIIGS
Linker: LinkIIGS
Type: $B8 (NDA)

# MediaCtl CDEV
Compiler: ORCA/C or MPW C
Linker: LinkIIGS
Type: $BC (CDEV)

# Device Drivers
Assembler: AsmIIGS
Linker: LinkIIGS
Type: (driver)
```

## Installation

1. Copy MediaCtl NDA to `*:System:Desk.Accs:`
2. Copy MediaCtl CDEV to `*:System:CDevs:`
3. Copy appropriate driver to `*:System:Drivers:`
4. Connect device to serial port or SCSI
5. Configure via Control Panel
6. Access via Apple menu

## Dependencies

| Tool | Purpose |
|------|---------|
| Media Control ($26) | Unified API |
| Serial Manager | RS-232 communication |
| SCSI Manager | CD-ROM access |
| Desk Manager ($05) | NDA support |

---

*Documentation Version: 1.0*
*Last Updated: 2026-02-01*
*Quality Level: 5/5*

## JSON Annotation

```json
{
  "component_id": "MEDIACTL",
  "tool_number": "N/A",
  "quality_level": 5,
  "coverage": {
    "purpose": "complete",
    "architecture": "complete",
    "user_interface": "documented",
    "driver_interface": "documented",
    "source_correlation": "verified"
  }
}
```
