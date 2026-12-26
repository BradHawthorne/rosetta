# GS SysBeep2 Codes

## Overview

This document defines the sound event codes used by the SysBeep2 toolbox call, introduced in Apple IIgs System 6.0. SysBeep2 replaced the original SysBeep with a richer sound-event system supporting user-configurable sounds through the Sound control panel.

## Document Purpose

SysBeep2 provides a mechanism for applications and the system to play contextual audio feedback. Rather than a single beep, different events can trigger different sounds, and users can customize which sound plays for each event type.

## Document Format

Each entry follows this pattern:
```
   XXXX  symbolName    description
```

Where:
- `XXXX` = Hexadecimal sound event code (0000-3FFF usable range)
- `symbolName` = The constant name used in source code
- `v` prefix = Event triggers visual indication (border flash) if enabled
- `+` prefix = Event appears in Sound control panel popup menu

## Parameter Structure

The 16-bit parameter word passed to SysBeep2 is structured as:
- **Bit 15 (sbSilence, $8000)**: Inhibit standard beep when no sound assigned
- **Bit 14 (sbDefer, $4000)**: Defer sound until next GetNextEvent call
- **Bits 13-0**: The actual sound event code ($0000-$3FFF)

## Key Sound Event Codes

### Alert Events ($0000-$000F)
| Code | Name | Description |
|------|------|-------------|
| $0000 | sbAlertStage0 | Alert dialog stage 0 (least severe) |
| $0001 | sbAlertStage1 | Alert dialog stage 1 |
| $0002 | sbAlertStage2 | Alert dialog stage 2 |
| $0003 | sbAlertStage3 | Alert dialog stage 3 (most severe) |
| $0004 | sbOutsideWindow | Click outside modal dialog |
| $0005 | sbOperationComplete | Operation finished notification |
| $0008 | sbBadKeypress | Key press rejected |
| $0009 | sbBadInputValue | Input validation failed |
| $000A | sbInputFieldFull | Text field at character limit |
| $000B | sbOperationImpossible | Action cannot be performed |
| $000C | sbOperationFailed | Operation attempted but failed |

### System Events ($0010-$003F)
| Code | Name | Description |
|------|------|-------------|
| $0011 | sbGSOStoP8 | Switching to ProDOS 8 |
| $0012 | sbP8toGSOS | Returning to GS/OS |
| $0013 | sbDiskInserted | Disk inserted in drive |
| $0014 | sbDiskEjected | Disk ejected from drive |
| $0015 | sbSystemShutdown | System shutdown beginning |
| $0030 | sbDiskRequest | "Please insert disk" prompt |
| $0031 | sbSystemStartup | System boot chime |
| $0032 | sbSystemRestart | Soft restart |
| $0033 | sbBadDisk | Unrecognized disk inserted |
| $0034 | sbKeyClick | Keyboard key click |

### Finder Events ($0040-$004F)
| Code | Name | Description |
|------|------|-------------|
| $0040 | sbWhooshOpen | Folder opening (zoom animation) |
| $0041 | sbWhooshClosed | Window closing (zoom animation) |
| $0042 | sbFillTrash | Items moved to Trash |
| $0043 | sbEmptyTrash | Trash emptied |

### Alert Window Sounds ($0050-$005F)
| Code | Name | Description |
|------|------|-------------|
| $0050 | sbAlertWindow | Generic alert appearance |
| $0052 | sbAlertStop | Stop alert (serious problem) |
| $0053 | sbAlertNote | Note alert (informational) |
| $0054 | sbAlertCaution | Caution alert (warning) |

### Screen Saver Events ($0060-$006F)
| Code | Name | Description |
|------|------|-------------|
| $0060 | sbScreenBlanking | Screen saver activating |
| $0061 | sbScreenUnblanking | Screen saver deactivating |

### Application Events ($0100+)
| Code | Name | Description |
|------|------|-------------|
| $0100 | sbYouHaveMail | Email arrival notification |

### Error Window Codes ($0E00-$0EFF)
| Code | Name | Description |
|------|------|-------------|
| $0Exx | sbErrorWindowBase | GS/OS errors 0000-00FF |
| $0EFF | sbErrorWindowOther | GS/OS errors 0100-FFFF |

### Third-Party Allocations
| Range | Allocation |
|-------|------------|
| $0F80-$0FFF | A2PRO allocation (visual indication enabled) |
| $1000-$1FFF | Third-party general events |
| $1E00-$1FFF | A2PRO allocation |
| $7F00-$7FFF | A2PRO allocation |

## Historical Context

- **Author**: Dave Lyons (Apple Computer, Inc.)
- **Created**: September 3, 1993 (from System 6.0.1 interfaces)
- **Last Modified**: March 30, 1995 (A2PRO allocations)
- **A2PRO Contact**: Tim Tobin / Lunatic Bruce E'Sex (a2pro@genie.geis.com)

A2PRO (Apple II Programmers) was a group on GEnie (General Electric Network for Information Exchange) that served as a third-party code allocation authority for the Apple IIgs community.

## Cross-References

- **GSToolbox/Tool038/**: MiscTool source containing SysBeep2 implementation
- **A.U.G/ControlPanel/Sound/**: Sound control panel (configures event sounds)
- **GSToolbox/Tool021/**: Dialog Manager (uses alert stage sounds)
- **GSToolbox/Tool006/**: Event Manager (handles sbDefer flag)
- **A.U.G/Finder/**: Finder (uses whoosh and trash sounds)

## Usage Notes

1. **Visual Indication**: Events marked with `v` flash the screen border when the "give visual indication of sound" accessibility option is enabled in the Sound control panel.

2. **sbSilence Flag**: Use this when a sound is optional/non-critical. Without it, the system plays the default beep if no custom sound is assigned.

3. **sbDefer Flag**: Use for sounds triggered at interrupt time or during time-critical operations. The sound queues and plays when the Event Manager processes events.

4. **Sound Control Panel**: Only codes marked with `+` appear in the user-facing Sound control panel popup. Other codes are valid but not user-configurable in the stock configuration.

5. **Sound Resources**: Custom sounds are assigned via rSoundSample resources (type $8024). The Sound control panel maps event codes to resource IDs.

## Technical Notes

- SysBeep2 is Tool #38 (MiscTool), function $0C38
- The original SysBeep only beeped the Ensoniq DOC chip
- Sound playback uses the Ensoniq ES5503 DOC wavetable synthesizer
- The $2000-$3FFF range remained unallocated through the end of IIgs development
- Bit 13 was reserved for potential future use as a flag but never repurposed
