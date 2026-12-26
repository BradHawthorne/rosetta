# GSInfo - Apple IIgs System Reference Documents

## Overview

The `GSInfo` directory contains **9 plain-text reference documents** maintained by Dave Lyons (Apple II Engineering) from 1991 to 1995. These are not source code files but rather internal engineering reference tables documenting the Apple IIgs system architecture, hardware registers, and globally-assigned identifiers.

These documents served as the canonical reference for Apple engineers and authorized third-party developers. They track allocations to prevent conflicts between different system components and third-party software.

## Files

| File | Lines | Description |
|------|-------|-------------|
| `GS Memory Map` | 1,411 | Complete address map from $00/0000 through ROM space ($FF/FFFF) |
| `GS SysBeep2 Codes` | 105 | Sound event codes for the SysBeep2 toolbox call ($0000-$3FFF) |
| `GS Battery RAM` | 87 | Battery-backed RAM locations $59-$FF (ReadBParam/WriteBParam) |
| `GS Resource Types` | 84 | Globally-defined resource type numbers ($8001-$C003) |
| `GS Request Codes` | 73 | SendRequest request codes for inter-process communication |
| `GS Analyzer Triggers` | 54 | ROM store addresses used for logic analyzer debugging |
| `GS Message Type List` | 40 | MessageCenter statically-assigned message type numbers |
| `GS Scrap Types` | 39 | Clipboard scrap type numbers for inter-application data exchange |
| `GS Supervisory Driver IDs` | 33 | Supervisory driver ID assignments |

**Total: 1,926 lines of reference documentation**

## Key Themes

### Address Space Architecture
The Apple IIgs uses a 24-bit address space (16 MB) organized into 256 banks of 64 KB each:
- **Bank $00**: Zero page, stack, text/hires screens, ProDOS/GS/OS globals, softswitches, ROM
- **Bank $01**: Auxiliary RAM, GS/OS System Service vectors at $01/FC00
- **Banks $02-$7F**: Fast RAM managed by Memory Manager
- **Banks $80-$DF**: Not decoded by hardware (except TransWarpGS at $BC)
- **Banks $E0-$E1**: Slow RAM (video buffers, system vectors, toolbox tables)
- **Banks $F0-$F7**: ROM disk space (third-party)
- **Banks $F8-$FB**: ROMTOOLS expansion area
- **Banks $FC-$FF**: ROM image (256K on ROM 3, 128K on ROM 1)

### Allocation Authorities
- **Apple Engineering**: Primary allocator for all system identifiers
- **Apple DTS (Developer Technical Support)**: Resource types $C000-$CFFF
- **Foundation developers (Marc Wolfgram et al)**: Resource types $D000-$D7FF
- **A2PRO (Tim Tobin / Lunatic Bruce E'Sex)**: Various ranges allocated March 1995

### Third-Party Coordination
Several documents show the mechanism for preventing identifier collisions:
- Resource types, scrap types, and request codes all have reserved third-party ranges
- MessageByName provides dynamic allocation for message types ($8000-$FFFF)
- Supervisory Driver IDs are sequentially assigned upon request

### System Versions Referenced
- **ROM 01**: Original Apple IIgs ROM (128K, $FE/0000-$FF/FFFF)
- **ROM 03**: Upgraded ROM (256K, $FC/0000-$FF/FFFF) with more tools in ROM
- **System 5.0/5.0.3**: Earlier GS/OS versions
- **System 6.0**: Codename "SpongeBoy"
- **System 6.0.1**: Codename "SpongeMan" (latest release documented)

## Cross-References

- **Memory Map** references: GSFirmware (serial, SmartPort, AppleTalk equates), GS.OS (device dispatcher, loader, cache), GSToolbox (QuickDraw, Event Manager, Memory Manager, Sound, Misc Tools)
- **Request Codes** reference: Finder, Scrap Manager, QDAux, Desk Manager
- **SysBeep2 Codes** reference: Sound control panel, AlertWindow, ErrorWindow, NotifyProc
- **Analyzer Triggers** reference: GSBug debugger, Memory Manager, QuickDraw, SCSI drivers

## Historical Context

These documents represent Apple's internal tracking system for the IIgs platform. The March 1995 allocations to A2PRO (an Apple II user group/publication) indicate that even after Apple had effectively ceased IIgs development, community developers were still being granted official allocations for their projects.
