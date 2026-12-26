# GS Memory Map

## Overview

Memory map for the Apple IIgs, documenting the 24-bit address space ($00/0000 - $FF/FFFF) as used by ROM 01 and ROM 03 systems. Covers memory layout, hardware register locations, softswitch addresses, and system variable allocations.

## Document Purpose

This document serves as the authoritative reference for:

- **Hardware Registers**: All softswitch locations ($C000-$C0FF) and their read/write behaviors
- **Memory Regions**: Bank-by-bank breakdown of RAM, ROM, and I/O space
- **System Variables**: GS/OS globals, Desk Manager state, toolbox storage
- **Entry Points**: F8 ROM routines, firmware vectors, GS/OS system services
- **Compatibility**: Apple II/IIe legacy regions and their IIgs equivalents

## Document Format

The file uses a structured format with the following conventions:

```
BB/AAAA  type  LABEL  description
```

Where:
- `BB` = Bank number (00-FF)
- `AAAA` = Offset within bank (0000-FFFF)
- `type` = byte, word, long, jmp, entry, or range notation
- `LABEL` = Symbolic name (often matching equate files)
- Annotations prefixed with `;;` provide additional context

## Major Sections

### Bank $00 (Zero Bank)
- **$0000-$00FF**: Zero page - critical system variables, Monitor temps, I/O hooks
- **$0100-$01FF**: Hardware stack (page one)
- **$0200-$02FF**: Keyboard input buffer
- **$0300-$03CF**: User program space ("page three")
- **$03D0-$03FF**: System vectors (BRK, Reset, IRQ, ampersand hook)
- **$0400-$07FF**: 40-column text screen / lo-res graphics page 1
- **$0800-$BFFF**: Application memory managed by Memory Manager
- **$B9F0-$BFFF**: GS/OS globals and system stack
- **$C000-$CFFF**: I/O space (softswitches, slot ROMs)
- **$D000-$FFFF**: Language card area / ROM

### Bank $01 (Auxiliary Memory)
- **$0000-$01FF**: Auxiliary zero page and stack
- **$0400-$07FF**: 80-column text (alternate columns)
- **$2000-$9FFF**: Super hi-res shadow area (fast RAM)
- **$FC00-$FFFF**: GS/OS System Service vectors

### Banks $02-$7F (Fast RAM)
- Extended memory managed by Memory Manager
- Application code and data storage
- Maximum 8MB addressable

### Banks $E0-$E1 (Slow RAM)
- **$E0/0400-$07FF**: Displayed 40-column text (hardware reads here)
- **$E0/1D00-$1DFF**: Desk Manager state variables
- **$E0/2000-$BFFF**: System use
- **$E1/2000-$9CFF**: Super hi-res screen buffer (32K)
- **$E1/9D00-$9DFF**: Scan-line Control Bytes (SCBs)
- **$E1/9E00-$9FFF**: Color palettes (16 palettes x 16 colors)

### Banks $FC-$FF (ROM)
- Toolbox ROM (system tools)
- Firmware (Monitor, Applesoft, drivers)
- Hardware vectors

## Key Hardware Registers

| Address | Name | Description |
|---------|------|-------------|
| $C000 | KBD/CLR80COL | Keyboard data / clear 80STORE |
| $C019 | RDVBLBAR | Vertical blanking status (inverted on IIgs!) |
| $C022 | TBCOLOR | Text foreground/background colors |
| $C025 | KEYMODREG | Keyboard modifier flags |
| $C029 | NEWVIDEO | Super hi-res mode control |
| $C034 | CLOCKCTL | Clock control + border color |
| $C035 | SHADOW | RAM shadowing control |
| $C036 | CYAREG | Speed control (2.8MHz/1MHz) |
| $C03C-$C03F | DOC | Ensoniq sound chip interface |

## Historical Context

- **Author**: Dave Lyons (Apple Computer, Inc.)
- **Created**: January 25, 1993
- **Last Modified**: November 11, 1994
- **Classification**: Originally marked "APPLE CONFIDENTIAL" for internal engineering use
- **Copyright**: 1993-1994 Apple Computer, Inc.

This document was created during the System 6.0 development cycle and updated through 6.0.1. It represents the accumulated knowledge of the Apple II engineering team regarding IIgs memory architecture.

## Cross-References

- **GSFirmware/**: ROM firmware source code implementing many listed entry points
- **GS.OS/OS/**: GS/OS kernel implementing system service vectors
- **GSToolbox/Tool002/**: Memory Manager handling the managed memory regions
- **GS.OS/OS/DeviceDispatcher/**: Device dispatcher referenced in system globals
- **A.U.G/**: Applications using the documented memory regions

## Usage Notes

1. **For Driver Development**: The System Service vectors at $01/FC00+ are the proper interface for device drivers to access GS/OS services.

2. **For Compatibility Software**: The $00/0000-$00/BFFF region maintains extensive Apple II/IIe compatibility, with screen holes and I/O hooks at traditional addresses.

3. **For Graphics Programming**: Understanding the shadowing mechanism ($C035) is critical - writes to fast RAM can optionally update slow RAM for display.

4. **For Interrupt Handlers**: The MSLOT byte ($07F8) must be saved and restored to prevent corruption of slot ROM access.

5. **For Desk Accessories**: The Desk Manager state at $E0/1D00+ must be preserved when entering/exiting CDA code.

## Technical Notes

- The IIgs uses bank-switched architecture with the 65816's 24-bit addressing
- "Fast RAM" (banks $00-$7F) runs at 2.8 MHz; "Slow RAM" (banks $E0-$E1) runs at 1 MHz
- Shadowing automatically copies writes from fast to slow RAM for video display
- ROM 03 systems have 256K ROM; ROM 01 systems have 128K ROM
- The document includes addresses valid only during specific debug sessions (marked as historical reference)
