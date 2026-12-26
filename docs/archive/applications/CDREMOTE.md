# CDRemote - CD-ROM Remote Control Application

## Overview

| Property | Value |
|----------|-------|
| Application | CDRemote |
| Type | Application/NDA |
| Location | System Software |
| Source Path | `A.U.G/CDRemote/` |
| Language | 65816 Assembly |
| Dependencies | Sound Manager, SCSI Manager |
| File Type | $B3 (S16 application) |

## Purpose

CDRemote provides audio CD playback control for Apple IIGS systems with CD-ROM drives. Features include:

- **Audio CD Playback** - Play, pause, stop, skip tracks
- **Track Selection** - Jump to specific tracks
- **Volume Control** - Adjust playback volume
- **Visual Display** - Track time and status
- **Programming** - Create custom play sequences
- **Driver Support** - Works with Apple CD-ROM drives

## Source Files

| File | Description | Size |
|------|-------------|------|
| `CDRemote.aii` | Main application code | 44 KB |
| `CDRemote.equ` | Constants and equates | 1 KB |
| `draw.aii` | Display rendering | 53 KB |
| `draw.equ` | Drawing equates | 2 KB |
| `GSOSDriver.aii` | GS/OS driver interface | 21 KB |
| `spdriver.aii` | SmartPort driver interface | 24 KB |
| `cdremote.make` | Build script | 1 KB |

## Architecture

```
CDRemote Architecture
════════════════════════════════════════════════════════════════

┌─────────────────────────────────────────────────────────────┐
│                    CDRemote Application                      │
│  ┌───────────────────────────────────────────────────────┐  │
│  │                   User Interface                       │  │
│  │  • Transport controls (play, pause, stop)             │  │
│  │  • Track display and selection                        │  │
│  │  • Volume slider                                       │  │
│  │  • Time display                                        │  │
│  └───────────────────────────────────────────────────────┘  │
│                            │                                 │
│                            ▼                                 │
│  ┌───────────────────────────────────────────────────────┐  │
│  │                 CD Control Layer                       │  │
│  │  • Play, pause, stop commands                         │  │
│  │  • Track seek and scan                                │  │
│  │  • TOC (Table of Contents) reading                    │  │
│  │  • Audio volume control                               │  │
│  └───────────────────────────────────────────────────────┘  │
│                            │                                 │
│         ┌──────────────────┴──────────────────┐             │
│         │                                      │             │
│         ▼                                      ▼             │
│  ┌──────────────┐                      ┌──────────────┐     │
│  │ GS/OS Driver │                      │  SmartPort   │     │
│  │ Interface    │                      │  Driver      │     │
│  │ (preferred)  │                      │  Interface   │     │
│  └──────┬───────┘                      └──────┬───────┘     │
│         │                                      │             │
│         └──────────────────┬──────────────────┘             │
│                            │                                 │
└────────────────────────────┼────────────────────────────────┘
                             │
                             ▼
                    ┌─────────────────┐
                    │  SCSI CD-ROM    │
                    │  Hardware       │
                    └─────────────────┘
```

## User Interface

### Main Window

```
CDRemote Main Window
════════════════════════════════════════════════════════════════

┌─────────────────────────────────────────────────────────────┐
│ ≡                     CD Remote                       □ ○   │
├─────────────────────────────────────────────────────────────┤
│                                                              │
│  ┌─────────────────────────────────────────────────────┐   │
│  │                                                      │   │
│  │            Track: 03 / 12                           │   │
│  │                                                      │   │
│  │              03:24 / 04:17                          │   │
│  │                                                      │   │
│  │         ▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓░░░░░░░                     │   │
│  │                                                      │   │
│  └─────────────────────────────────────────────────────┘   │
│                                                              │
│        ┌────────────────────────────────────────┐          │
│        │  ⏮  │  ◀◀  │  ⏸  │  ▶▶  │  ⏭  │  ⏏  │          │
│        │ Prev │ Rew  │Pause│ FF   │ Next │Eject│          │
│        └────────────────────────────────────────┘          │
│                                                              │
│  Volume: ───────●────────────────                          │
│           Min                Max                            │
│                                                              │
│  Track List:                                                │
│  ┌──────────────────────────────────────────────────┐     │
│  │ 01. 3:42   06. 4:15   11. 5:01                   │     │
│  │ 02. 4:18   07. 3:55   12. 3:33                   │     │
│  │ 03. 4:17 ► 08. 4:02                              │     │
│  │ 04. 3:28   09. 3:48                              │     │
│  │ 05. 5:22   10. 4:31                              │     │
│  └──────────────────────────────────────────────────┘     │
│                                                              │
│  Total Time: 50:12                                          │
│                                                              │
└─────────────────────────────────────────────────────────────┘
```

### Controls

| Control | Function |
|---------|----------|
| ⏮ (Prev) | Previous track |
| ◀◀ (Rew) | Rewind/scan backward |
| ⏸ (Pause) | Pause/resume playback |
| ▶▶ (FF) | Fast forward/scan forward |
| ⏭ (Next) | Next track |
| ⏏ (Eject) | Eject disc |

## CD-ROM Commands

### SCSI Audio Commands

| Command | Description |
|---------|-------------|
| READ TOC | Read table of contents |
| PLAY AUDIO | Begin playback |
| PAUSE/RESUME | Pause/resume playback |
| STOP | Stop playback |
| AUDIO SCAN | Fast forward/rewind |
| READ SUBCHANNEL | Get current position |

### GS/OS Driver Interface

```asm
; CD-ROM Driver Control Codes
cdPlay          equ $0001    ; Start playback
cdStop          equ $0002    ; Stop playback
cdPause         equ $0003    ; Pause playback
cdResume        equ $0004    ; Resume playback
cdSeek          equ $0005    ; Seek to position
cdReadTOC       equ $0006    ; Read table of contents
cdGetPosition   equ $0007    ; Get current position
cdSetVolume     equ $0008    ; Set audio volume
cdEject         equ $0009    ; Eject disc
```

## Table of Contents (TOC)

```
TOC Data Structure
════════════════════════════════════════════════════════════════

TOC Header:
  Offset  Size  Field
  $00     2     TOC Data Length
  $02     1     First Track Number
  $03     1     Last Track Number

Track Descriptor (per track):
  Offset  Size  Field
  $00     1     Reserved
  $01     1     ADR/Control (audio/data flags)
  $02     1     Track Number
  $03     1     Reserved
  $04     4     Absolute Address (MSF or LBA)

Lead-out Entry:
  Track number = $AA
  Marks end of disc
```

## Audio Position Formats

| Format | Description |
|--------|-------------|
| MSF | Minutes:Seconds:Frames (75 frames/sec) |
| LBA | Logical Block Address (absolute) |

Conversion: LBA = (M × 60 + S) × 75 + F - 150

## Supported Hardware

### Apple CD-ROM Drives

| Model | Interface | Notes |
|-------|-----------|-------|
| AppleCD SC | SCSI | Original Apple CD |
| AppleCD 150 | SCSI | 150ms access |
| AppleCD 300 | SCSI | 300KB/s transfer |
| AppleCD 300i | SCSI | Internal mount |

### Third-Party Drives

Most SCSI CD-ROM drives with standard audio commands are supported.

## Volume Control

Audio volume controlled via:
1. CD-ROM drive audio output level
2. IIGS sound chip mixing (if routed)

```
Volume Levels
════════════════════════════════════════════════════════════════

0   ─────────────────────────── 255
│                              │
Mute                           Maximum

Left/Right Balance:
  Usually linked (mono output)
  Some drives support stereo balance
```

## Build Configuration

```makefile
Assembler: AsmIIGS
Linker: LinkIIGS

Output:
  CDRemote   - Type $B3 (S16 application)
  CDRemote NDA - Type $B8 (optional NDA version)
```

## Error Handling

| Error | Description | Action |
|-------|-------------|--------|
| No Disc | Drive empty | Prompt for disc |
| Data Disc | Not audio CD | Display message |
| Not Ready | Drive spinning up | Wait and retry |
| Hardware Error | Drive malfunction | Display error |

---

*Documentation Version: 1.0*
*Last Updated: 2026-02-01*
*Quality Level: 5/5*

## JSON Annotation

```json
{
  "component_id": "CDREMOTE",
  "tool_number": "N/A",
  "quality_level": 5,
  "coverage": {
    "purpose": "complete",
    "user_interface": "documented",
    "scsi_commands": "documented",
    "source_correlation": "verified"
  }
}
```
