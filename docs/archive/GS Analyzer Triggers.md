# GS Analyzer Triggers

## Overview

This document lists ROM and RAM addresses used as logic analyzer trigger points during Apple IIgs system software development. Engineers wrote known values to specific ROM addresses to create hardware breakpoints detectable by logic analyzers without halting the CPU.

## Document Purpose

During debugging, developers used logic analyzers (hardware tools that capture bus signals) to trace execution flow. By executing STA (store accumulator) instructions to ROM addresses, they created identifiable write cycles on the address/data bus that the logic analyzer could capture and trigger on.

This technique provided:
- Non-intrusive execution tracing
- Hardware-level breakpoints without stopping the CPU
- Timing analysis of system operations
- Memory allocation/deallocation tracking

## Document Format

Entries follow this pattern:
```
BB/AAAA  BB/AAAA  description
```

Where:
- First address = Location of the STA instruction in code
- Second address = ROM address being written to (trigger point)
- Description = What event this trigger indicates

## How It Works

The 65816's STA instruction to a ROM address generates a write cycle on the bus that has no effect on ROM contents (ROM is read-only). However, the logic analyzer sees:

1. The address bus shows the ROM address
2. The data bus shows the value being "written"
3. The write strobe signal goes active

The analyzer triggers when it detects this pattern, allowing developers to identify specific code execution points.

## ROM-Based Trigger Points

### Control Manager (Tool #15)
| Code Location | Trigger | Description |
|--------------|---------|-------------|
| $FD/9152 | $FD/9094 | CtlStartUp found DragRectPtr |
| $FD/9157 | $FD/9096 | CtlStartUp found DragRectPtr (high word) |

### Memory Manager (Tool #2)
| Code Location | Trigger | Description |
|--------------|---------|-------------|
| $FC/0635 | $FE/FFF8 | DisposeDebugLoc (block address low) |
| $FC/063B | $FE/FFFA | DisposeDebugLoc+2 (block address high) |
| $FC/056D | $FE/FFFC | NewDebugLoc (new allocation low) |
| $FC/0573 | $FE/FFFE | NewDebugLoc+2 (new allocation high) |

### Text Tools (Tool #28)
| Code Location | Trigger | Description |
|--------------|---------|-------------|
| $FE/C538 | $FF/0010 | Text Tools (ROM 3) exiting |

### QuickDraw (Tool #4)
| Code Location | Trigger | Description |
|--------------|---------|-------------|
| $FE/8906 | $FF/3000 | Decided to draw non-rectangularly |

### GS/OS Error Tracking (6.0.1d14+)
| Code Location | Trigger | Description |
|--------------|---------|-------------|
| (varies) | $FC/4242 | Exiting GS/OS call with nonzero error |

The trigger value $4242 ("BB" in ASCII) was chosen for easy visual recognition on logic analyzer displays.

## RAM-Based Trigger Points (Historical Reference Only)

**Note**: These addresses were valid only during specific debugging sessions. RAM addresses change each boot depending on memory configuration, loaded drivers, and system state.

### Video Keyboard (Accessibility)
| Code Location | Trigger | Description |
|--------------|---------|-------------|
| $0B/0080 | $FC/000E | Video Keyboard |
| $0B/07C9 | $FC/0080 | Called ReadMouse |
| $0B/084E | $FC/0000 | Video Keyboard |
| $0B/088D | $FC/0002 | Video Keyboard |

### Finder
| Code Location | Trigger | Description |
|--------------|---------|-------------|
| $1B/F181 | $FC/0002 | Called GetCtlValue |

### TextEdit (Tool #34)
| Code Location | Trigger | Description |
|--------------|---------|-------------|
| $0D/173A | $FE/1202 | TextEdit |
| $0D/179A | $FE/1202 | TextEdit |
| $0D/171F | $FE/1212 | TextEdit |
| $0D/1727 | $FE/1212 | TextEdit |

### QDAux (Tool #19)
| Code Location | Trigger | Description |
|--------------|---------|-------------|
| $05/5D60 | $FE/1234 | iDrawCursor |

### GSBug (System Debugger)
| Code Location | Trigger | Description |
|--------------|---------|-------------|
| $06/2259 | $FE/1234 | GSBug |
| $06/6A20 | $FE/DCBA | GSBug |
| $06/4B09 | $FF/1234 | GSBug |
| $06/2D4F | $FF/6789 | Called UserShutDown |

### SCSI Subsystem
| Code Location | Trigger | Description |
|--------------|---------|-------------|
| $02/9E40 | $FF/0400 | SCSI Manager entry |
| $02/9F45 | $FF/0402 | SCSI Manager exit |
| $03/B63B | $FF/0500 | SCSIHD.Driver entry |
| $03/B6DE | $FF/0502 | SCSIHD.Driver exit |
| $03/B6EF | $FF/0502 | SCSIHD.Driver exit (alternate path) |

### DOS 3.3 FST
| Code Location | Trigger | Description |
|--------------|---------|-------------|
| $04/2DFF | $FF/0500 | DOS 3.3 FST entry |
| $04/2E9C | $FF/0510 | DOS 3.3 FST second entry |

### GS/OS
| Code Location | Trigger | Description |
|--------------|---------|-------------|
| $00/AF9C | $FF/3000 | GS/OS |
| $00/AFF0 | $FF/3000 | GS/OS |

## Common Trigger Patterns

Developers used recognizable hex patterns for easy identification:
- $1234 - Ascending nibbles (common debug marker)
- $4242 - "BB" in ASCII
- $6789 - Ascending digits
- $DCBA - Descending nibbles

## Historical Context

- **Author**: Dave Lyons (Apple Computer, Inc.)
- **Created**: March 6, 1993 (from 1990 notes)

This document preserves engineering knowledge from the Apple II development team's debugging practices in the late 1980s and early 1990s.

## Cross-References

- **GSToolbox/Tool015/**: Control Manager (CtlStartUp triggers)
- **GSToolbox/Tool002/**: Memory Manager (allocation/dispose triggers)
- **GSToolbox/Tool028/**: Text Tools
- **GSToolbox/Tool004/**: QuickDraw (non-rectangular drawing)
- **GSToolbox/Tool019/**: QDAux (cursor drawing)
- **GSToolbox/Tool034/**: TextEdit
- **Debugger/**: GSBug system debugger
- **GS.OS/Drivers/SCSIHD.Driver/**: SCSI hard disk driver
- **GS.OS/FSTs/**: File System Translators (DOS 3.3 FST)
- **GS.OS/OS/**: GS/OS kernel
- **A.U.G/**: Video Keyboard accessibility utility

## Usage Notes

1. **For Historical Research**: These triggers document the debugging methodology used by Apple engineers.

2. **ROM Bank Layout**:
   - Bank $FC: Lower Toolbox ROM
   - Bank $FD: Upper Toolbox ROM
   - Bank $FE: Additional ROM space
   - Bank $FF: Firmware ROM

3. **Memory Manager Debugging**: The NewDebugLoc and DisposeDebugLoc triggers help trace memory allocation patterns and detect use-after-free or double-dispose bugs.

4. **Performance Analysis**: Entry/exit trigger pairs (like SCSI Manager $0400/$0402) allow measuring operation duration.

## Technical Notes

- Logic analyzers of the era included HP, Tektronix, and Gould products
- The 65816 can address 16MB through its 24-bit address space
- ROM addresses $FC0000-$FFFFFF are typical trigger targets
- RAM-based triggers require knowing the exact load address (varies per boot)
- The technique is non-intrusive - code executes at full speed
