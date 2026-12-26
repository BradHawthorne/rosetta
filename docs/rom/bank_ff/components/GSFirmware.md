# GSFirmware — Apple IIGS ROM Firmware

| Property | Value |
|----------|-------|
| Component | GSFirmware — Apple IIGS ROM Firmware |
| Location | Bank $FF |
| Address Range | $FF0000 - $FFFFFF |
| Size | 65,536 bytes |


## Overview

GSFirmware contains the low-level firmware for the Apple IIGS, occupying **bank $FF** (64KB) of the 65C816 address space. This source code builds only the firmware bank; the toolbox ROM (banks $FC-$FE) is built separately by GSToolbox.

**Note on ROM sizes**: ROM 03 (production) used 128KB (banks $FE-$FF). A 256KB variant (banks $FC-$FF) adds room for additional toolbox code. The GSFirmware source builds only bank $FF in both cases.

The firmware provides foundation services available before any operating system loads:

- **Boot and Initialization** — Power-on self-test, memory sizing, device enumeration
- **ROM Monitor** — Interactive debugger with disassembler and mini-assembler
- **Control Panel** — Built-in system configuration desk accessory
- **Interrupt Handling** — Master interrupt dispatcher for all hardware sources
- **Device Drivers** — Storage (SmartPort, 3.5" disk, Disk II) and serial (SCC, AppleTalk)
- **Applesoft BASIC** — Complete BASIC interpreter for compatibility with Apple II software
- **Slot Firmware** — Virtual slot ROM images for built-in peripherals (80-column, mouse, serial, disk)

## ROM Architecture

The Apple IIGS uses a WDC 65C816 processor with a 24-bit address bus. A 256KB ROM variant occupies four 64KB banks (256KB total):

```
65816 Address Space (16 MB):
┌─────────────────────────────────────────────────────────────────────┐
│ Bank $00-$01  │ RAM (main/aux), I/O, Language Card                  │
│ Bank $02-$7F  │ Additional RAM (up to 8 MB)                         │
│ Bank $80-$DF  │ Mirror of $00-$5F (for Apple II compatibility)      │
│ Bank $E0-$E1  │ Slow RAM (video, I/O shadows, system variables)     │
│ Bank $F0-$FB  │ Reserved                                            │
│ Bank $FC      │ Toolbox ROM — Tool dispatch tables, tool code       │
│ Bank $FD      │ Toolbox ROM — Additional tool code                  │
│ Bank $FE      │ Toolbox ROM — Entry point, tool code (GSToolbox/)   │
│ Bank $FF      │ Firmware ROM — Drivers, Monitor, BASIC (this dir)   │
└─────────────────────────────────────────────────────────────────────┘

256KB ROM File Layout:
┌─────────────────────────────────────────────────────────────────────┐
│ File Offset   │ Bank    │ Contents                                  │
├───────────────┼─────────┼───────────────────────────────────────────┤
│ $00000-$0FFFF │ $FC     │ Toolbox: dispatch tables, tool code       │
│ $10000-$1FFFF │ $FD     │ Toolbox: additional tool code             │
│ $20000-$2FFFF │ $FE     │ Toolbox: entry point at $FE0000           │
│ $30000-$3FFFF │ $FF     │ Firmware: drivers, Monitor, Applesoft     │
└─────────────────────────────────────────────────────────────────────┘
```

## Bank $FF Memory Map

The firmware modules are assembled separately and overlaid at specific addresses by the BuildFFROM script:

```
$FF0000 ┌────────────────────────────────────────────┐
        │ Serial Driver Code                         │
$FF0009 ├────────────────────────────────────────────┤
        │ (reserved)                                 │
$FF1C06 ├────────────────────────────────────────────┤
        │ AppleTalk Patch Code                       │
        ├────────────────────────────────────────────┤
        │ (reserved)                                 │
$FF3400 ├────────────────────────────────────────────┤
        │ AD 3.5" Disk Driver                        │  ← AD3.5Driver/
        │   Floppy read/write with MFM/GCR encoding  │
        │   Track format, seek, motor control        │
$FF5600 ├────────────────────────────────────────────┤
        │ SmartPort Protocol Converter               │  ← SmartPort/
        │   Unified block device interface           │
        │   CBus serial protocol for 3.5" drives     │
        │   RAM/ROM disk dispatch                    │
$FF6400 ├────────────────────────────────────────────┤
        │ Diagnostics (Power-On Self Test)           │  ← Diagnostics/
        │   RAM test, ROM checksum, I/O tests        │
        │   LED/speaker feedback for POST failures   │
$FF7600 ├────────────────────────────────────────────┤
        │ Monitor                                    │  ← Monitor/
        │   ROM Monitor / debugger                   │
        │   65816 disassembler + mini-assembler      │
        │   Control Panel desk accessory             │
        │   Interrupt Manager                        │
        │   Battery RAM / clock interface            │
        │   80-column video firmware ($C800-$CFFF)   │
        │   Slot arbitration                         │
        │   Autostart ROM ($F800 equivalents)        │
$FFC100 ├────────────────────────────────────────────┤
        │ Serial Port 1 Slot ROM ($C100 image)       │  ← Serial/
$FFC200 ├────────────────────────────────────────────┤
        │ Serial Port 2 Slot ROM ($C200 image)       │  ← Serial/
$FFC500 ├────────────────────────────────────────────┤
        │ SmartPort Slot 5 ROM ($C500 image)         │  ← SmartPort/
$FFC600 ├────────────────────────────────────────────┤
        │ Disk II Slot 6 ROM ($C600 image)           │  ← SmartPort/
$FFC700 ├────────────────────────────────────────────┤
        │ AppleTalk Slot 7 ROM ($C700 image)         │  ← ATALK/
$FFD000 ├────────────────────────────────────────────┤
        │ Applesoft BASIC Interpreter (12 KB)        │  ← Applesoft/
        │   Complete Microsoft BASIC                 │
        │   Floating-point math                      │
        │   Hi-Res graphics (Woz code)               │
$FFFFFE ├────────────────────────────────────────────┤
        │ NMI/RESET/IRQ Vectors                      │
$FFFFFF └────────────────────────────────────────────┘
```

## Slot ROM Architecture

The Apple II assigns each expansion slot a 256-byte "identification page" at $Cn00-$CnFF. The IIGS provides built-in firmware for "virtual" slots:

| Address | Slot | Internal Firmware | Module |
|---------|------|-------------------|--------|
| $C100 | 1 | Serial Port 1 | Serial/ |
| $C200 | 2 | Serial Port 2 | Serial/ |
| $C300 | 3 | 80-column text | Monitor/ |
| $C400 | 4 | Mouse | Monitor/ |
| $C500 | 5 | SmartPort (disk I/O) | SmartPort/ |
| $C600 | 6 | Disk II boot | SmartPort/ |
| $C700 | 7 | AppleTalk | ATALK/ |

The Slot Arbiter (in Monitor/) manages selection between internal firmware and external cards.

## Firmware Modules

### AD3.5Driver/

The Apple Disk 3.5" Driver handles the internal 3.5" floppy drive using the IWM (Integrated Woz Machine) controller:

- **800KB ProDOS format** with MFM encoding
- **Track seeking** with velocity profiling for reduced seek noise
- **Read/write** with CRC error detection and retry
- **Format** command for blank disk initialization

Size: ~8.5KB | Address: $FF3400-$FF55FF

### Applesoft/

Complete Applesoft BASIC interpreter (Microsoft 5-byte floating-point):

- **Full Apple II compatibility** — all statements and functions
- **Hi-Res graphics** — HPLOT, DRAW, XDRAW (original Woz code)
- **Lo-Res graphics** — PLOT, HLIN, VLIN, COLOR
- **IIgs enhancements** — 80-column aware, enhanced keyboard

Size: ~12KB | Address: $FFD000-$FFFFFE

### ATALK/

AppleTalk networking firmware for the built-in LocalTalk port:

- **Slot 7 ROM** ($C700) — AppleTalk identification bytes and entry points
- **Patch code** — Runtime patches applied at $FF1C06

Size: ~256 bytes | Address: $FFC700 + patches

### Diagnostics/

Power-On Self Test (POST) executed during cold boot:

- **RAM test** — Pattern write/read verification
- **ROM checksum** — Verify firmware integrity
- **I/O tests** — Keyboard, disk, video controller
- **Failure reporting** — LED blinks, speaker tones for diagnostics

Size: ~4.5KB | Address: $FF6400-$FF75FF

### Monitor/

The largest firmware module (~35KB), providing system foundation services:

- **ROM Monitor** — Memory examine/modify, breakpoints, register display
- **65816 Disassembler** — Full instruction set with REP/SEP tracking
- **Mini-Assembler** — Interactive single-line 65816 assembler
- **Control Panel** — System preferences (display, sound, slots, clock)
- **Interrupt Manager** — Master IRQ dispatcher for all hardware sources
- **Battery RAM** — 256-byte persistent configuration storage
- **80-Column Video** — $C800-$CFFF firmware for text display
- **Slot Arbiter** — Internal/external slot ROM selection
- **Autostart ROM** — Reset handler, boot sequence, classic $F800 entry points

Size: ~35KB | Address: $FF7600-$FFFFFF

### Serial/

Serial communications driver for the Zilog SCC (Z8530):

- **Ports 1 and 2** — Printer and modem port support
- **Slot 1/2 ROM** — $C100/$C200 identification pages
- **SCC initialization** — Baud rate, parity, flow control

Size: ~512 bytes | Address: $FF0000-$FF0008 + $FFC100-$FFC2FF

### SmartPort/

Unified block device interface for all storage:

- **CBus Protocol** — Serial communication with external 3.5" drives (UniDisk, AppleDisk)
- **Disk II support** — Traditional 5.25" floppy via GCR encoding
- **RAM Disk** — Expanded memory as virtual block device
- **ROM Disk** — Read-only storage from ROM
- **Slot 5/6 ROM** — $C500 (SmartPort) and $C600 (Disk II boot) pages

Size: ~3.5KB | Address: $FF5600-$FF63FF + $FFC500-$FFC6FF

## Build Process

The BuildFFROM script orchestrates firmware compilation:

```
Source Files (.aii)
        │
        ▼
┌─────────────────┐
│    AsmIIGS      │  65816 macro assembler
│    (per module) │
└────────┬────────┘
         │
         ▼
┌─────────────────┐
│    LinkIIGS     │  Linker with ORG directives
└────────┬────────┘
         │
         ▼
┌─────────────────┐
│   MakeBinIIGS   │  Extract raw binary
└────────┬────────┘
         │
         ▼
┌─────────────────────────────────────────┐
│              BuildFFROM                  │
│                                         │
│  1. filliigs — Create zeroed 64KB image │
│  2. overlayiigs — Place each .bin at:   │
│       serial.bin      → $0000           │
│       atpatch.bin     → $1C06           │
│       AD35drvr.bin    → $3400           │
│       SmartPort.bin   → $5600           │
│       diag.bin        → $6400           │
│       monitor.bin     → $7600           │
│       C1xx.bin        → $C100           │
│       C2xx.bin        → $C200           │
│       C5xx.bin        → $C500           │
│       c7xx.bin        → $C700           │
│       Applesoft.bin   → $D000           │
│  3. Combine with Bank $FE (Toolbox ROM) │
│  4. TSCsum — Insert ROM checksum        │
└────────┬────────────────────────────────┘
         │
         ▼
┌─────────────────┐
│  rom.fe.and.ff  │  Final 128KB ROM image
└─────────────────┘
```

**Note**: The final image has bank $FF at byte offset 0 and bank $FE at offset $10000. This reversed order exists because the hardware inverts address line A16 when accessing ROM.

## Shared Files

### Firmware.macros.aii

Common macro definitions used across all firmware modules:

- `DATA8`, `DATA16`, `DATA32` — Data definition macros
- `IND16`, `IND24` — Indirect addressing helpers
- `LONGADDR` — 24-bit address construction
- `FillTo` — Pad output to specific address

### Firmware.Equates.aii

Hardware constants and memory addresses:

- I/O register addresses ($C000-$C0FF)
- ROM/RAM boundaries
- IWM controller equates
- SCC register definitions

## Annotation Status

All 7 firmware modules are documented:

| Module | Status | Files | Lines |
|--------|--------|-------|-------|
| AD3.5Driver | Complete | 8 source + 8 .md | ~2,500 |
| Applesoft | Complete | 2 source + 2 .md | ~6,900 |
| ATALK | Complete | 2 source + 1 .md | ~350 |
| Diagnostics | Complete | 6 source + 7 .md | ~2,800 |
| Monitor | Complete | 19 source + 19 .md | ~19,750 |
| Serial | Complete | 6 source + 5 .md | ~1,800 |
| SmartPort | Complete | 8 source + 5 .md | ~3,500 |

**Total: ~37,600 lines of firmware source code**

## Key Design Patterns

### 1. Dual-Mode Operation
Many routines work in both emulation (6502) and native (65816) modes. The interrupt handler saves and restores the E (emulation) bit, switching to native mode internally for 16-bit operations.

### 2. Bank $E1 Persistent Storage
Battery RAM buffers, interrupt vectors, and configuration data live in bank $E1 (persistent slow RAM). Routines use `JSR DBTOE1` to switch the data bank register when accessing this area.

### 3. Screenhole Storage
State that must survive across calls (device counts, retry counters) is stored in "screenhole" memory at $E10FB0 — RAM not used for display that persists across context switches.

### 4. FillTo Padding
ROM layout uses `FillTo` directives to align subsystems to specific addresses, ensuring fixed entry points for external callers and ProDOS/GS.OS compatibility.

### 5. Inline Parameter Protocol
SmartPort and ProDOS use "bytes after JSR" convention — command bytes and parameter pointers follow the JSR instruction in memory. Firmware reads them by pulling the return address from the stack.

### 6. Interrupt Priority
The interrupt manager tests sources in priority order: SCC (lowest latency for AppleTalk), VGC scan line, Ensoniq sound, VBL, mouse, quarter-second, ADB data, keyboard, 1-second, external.

## Historical Context

- **Cortland**: Original Apple IIGS development codename
- **ROM 03**: Last production ROM, shipped with System 6.0 in 1992
- **IWM**: Integrated Woz Machine — Apple's custom floppy disk controller, named for Steve Wozniak
- **SWIM**: Super Woz Integrated Machine — the IWM successor

## Cross-References

| Component | Relationship |
|-----------|--------------|
| GS.OS/ | Operating system loads via SmartPort boot |
| GSToolbox/ | Toolbox ROM in bank $FE, built separately |
| Debugger/ | GSBug can hook firmware interrupt vectors |

## Files in This Directory

| File | Description |
|------|-------------|
| BuildFFROM | Master ROM build script |
| BuildFFROM.md | Build script documentation |
| Firmware.macros.aii | Shared macro definitions |
| Firmware.macros.aii.md | Macros documentation |
| Firmware.Equates.aii | Hardware constants (unannotated) |
| AD3.5Driver/ | Apple Disk 3.5" floppy driver |
| Applesoft/ | Applesoft BASIC interpreter |
| ATALK/ | AppleTalk networking firmware |
| Diagnostics/ | Power-On Self Test |
| Monitor/ | ROM Monitor + Control Panel + interrupts |
| Serial/ | Serial port (SCC) driver |
| SmartPort/ | Block device interface |