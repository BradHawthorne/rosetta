# SERIAL.aii -- Top-Level Orchestrator

| Property | Value |
|----------|-------|
| Component | SERIAL.aii -- Top-Level Orchestrator |
| Location | Bank $FF |
| Address Range | $FF0000 - $FF1C05 |
| Size | 7,174 bytes |


## Purpose

`SERIAL.aii` is the master assembly file for the Apple IIGS serial firmware. It does not contain driver logic itself; instead it defines the ROM segment layout, the jump table entry points, the `SETDBR` utility macro, and `INCLUDE`s all other source files in the correct order for assembly.

## Segment Layout

The firmware produces three distinct ROM segments, each targeting a specific address range:

```
Segment Name   ORG Address   Size       ROM Location
-----------    -----------   ----       -----------------------
C1SEG          $FFC100       256 bytes  Slot 1 peripheral ROM page
C2SEG          $FFC200       256 bytes  Slot 2 peripheral ROM page
SERIAL         $FF0000       4 KB       Main driver body (bank $FF)
```

### Why Three Segments?

The Apple IIGS maps slot peripheral ROM in 256-byte pages at $Cn00-$CnFF. Each slot page must be self-contained enough to respond to hardware probes (ID bytes, Pascal device signatures) and bootstrap into the full driver. The main driver at $FF0000 holds the shared logic for both ports.

```
Assembly Order:
                        ┌────────────────────┐
    SEG 'C1SEG'    ──►  │  C1XX_SERIAL PROC  │  port1.aii included here
    ORG $FFC100         │  (256 bytes)       │
                        └────────────────────┘
                        ┌────────────────────┐
    SEG 'C2SEG'    ──►  │  C2XX_SERIAL PROC  │  port2.aii included here
    ORG $FFC200         │  (256 bytes)       │
                        └────────────────────┘
                        ┌────────────────────┐
    SEG 'SERIAL'   ──►  │  SERIAL_DRVR PROC  │  Jump table + serialdrvr.aii
    ORG $FF0000         │  (padded to $1000) │
                        └────────────────────┘
```

## Jump Table ($FF0000)

The first 12 bytes of the SERIAL segment form a fixed jump table. All external callers (from the slot pages or from system vectors) enter the driver exclusively through these four entry points:

| Offset | Label | Target | Interface |
|--------|-------|--------|-----------|
| $FF0000 | `QSETUP` | `BasicQ` | BASIC I/O (PR#n / IN#n) |
| $FF0003 | `PASCAL` | `PascalQ` | Pascal device protocol |
| $FF0006 | `EXTDISPATCH` | `ExtDispatchQ` | Extended (advanced) API |
| $FF0009 | `ATDEQ` | `ATDeQ` | AppleTalk interrupt dequeue |

Each entry is a 3-byte `JMP` instruction to the corresponding handler defined in `serialdrvr.aii`.

### Calling Convention

The slot pages (port1/port2) switch to native mode, set fast speed, then `JSL` to one of the `NewBasVec` / `NewPasVec` / `NewExtVec` entry labels. Those labels are `ENTRY` points exported from the SERIAL segment and resolve to the jump table targets.

## The SETDBR Macro

```asm
MACRO   SETDBR &NewDBRVal
    PHB                     ; Save current Data Bank Register
    PEA &NewDBRVal          ; Push desired bank as 16-bit value
    PLB                     ; Pull low byte into DBR
    PLB                     ; Pull high byte (discarded, restores stack)
ENDM
```

This macro temporarily changes the 65816 Data Bank Register without disturbing A, X, or Y. It is used throughout the driver whenever code in bank $FF needs to access data in other banks (e.g., bank $E1 storage or I/O space). The caller must later `PLB` to restore the original DBR from the stack.

Note: The `PEA` pushes a 16-bit value. The first `PLB` loads the low byte into DBR (the desired bank), and the second `PLB` removes the high byte, leaving the stack balanced. The original DBR was saved by `PHB` at the top.

## Include Order and Dependencies

```
SERIAL.aii
    │
    ├── ::Firmware.macros.aii     Shared macro library (OPCODE, FillTo, etc.)
    │                             Included FIRST -- defines assembler macros
    │
    ├── equates.aii               Hardware constants, screenhole map, SCC
    │                             registers, baud tables, Battery RAM layout
    │                             Included SECOND -- all subsequent code
    │                             references these symbols
    │
    ├── [C1SEG] port1.aii         Slot 1 ROM page (modem port)
    │                             IMPORT: NewExtVec, NewBasVec, NewPasVec, FFDevLbl
    │                             ENTRY:  GetStat
    │
    ├── [C2SEG] port2.aii         Slot 2 ROM page (printer port)
    │                             IMPORT: NewExtVec, NewBasVec, NewPasVec,
    │                                     EnableInt, InitSerial
    │                             ENTRY:  InitSerialPB
    │
    └── [SERIAL] serialdrvr.aii   Main driver body (~3500 lines)
                                  IMPORT: GetStat, InitSerialPB
                                  Defines all jump table targets and
                                  the complete serial I/O implementation
```

Cross-segment references use `IMPORT`/`ENTRY` directives. The linker resolves these to absolute long addresses for `JSL`/`JMP` instructions.

## Build Output

After assembly + link + MakeBinIIgs, the three output binaries are:

| Binary | Source Segment | Contents |
|--------|---------------|----------|
| `C1xx.bin` | C1SEG | 256-byte slot 1 ROM image |
| `C2xx.bin` | C2SEG | 256-byte slot 2 ROM image |
| `Serial.bin` | SERIAL | ~4 KB main driver image |

These are later combined by `BuildFFROM` into the final ROM image.

## Version Tracking

The file defines `VERSION EQU $1020` near the top, stored as the last two bytes of each slot page ($CnFE-$CnFF). The revision history documents development from Alpha 1.00 (Feb 1986) through Release Rev 02 Beta 3 (Feb 1987), covering the complete evolution from Apple //c serial code to the IIGS implementation.

## Key Design Decisions

1. **Single-source, multi-segment**: One assembly pass produces all three ROM images, ensuring cross-segment symbol resolution is automatic.

2. **FillTo $1000**: The SERIAL segment is padded to exactly 4096 bytes, guaranteeing a fixed size for ROM image concatenation.

3. **Processor state at entry**: All three segments begin with `LONGA OFF` / `LONGI OFF`, establishing 8-bit accumulator and index register widths as the default assembly context. The slot pages handle the emulation-to-native mode transition before calling into the SERIAL segment.

## SCC Hardware Reference

The Z8530 Serial Communications Controller provides two independent channels:

| Register | Port 1 (Ch B) | Port 2 (Ch A) | Access |
|----------|---------------|---------------|--------|
| Command | $C039 | $C038 | Write: select register, Read: RR0 |
| Data | $C03B | $C03A | Read/Write serial data |

### Key SCC Registers

| Register | Description |
|----------|-------------|
| WR0 | Command register (reset, point to other regs) |
| WR1 | Interrupt enables |
| WR3 | Rx control (bits/char, Rx enable) |
| WR4 | Tx/Rx parameters (stop bits, parity, clock mode) |
| WR5 | Tx control (bits/char, Tx enable, RTS, DTR) |
| WR12/13 | Baud rate divisor (low/high) |
| RR0 | Status (Rx ready, Tx empty, DCD, CTS) |
| RR1 | Special status (parity, overrun, framing errors) |

### Register Shadow Storage ($E1158E)

The driver maintains RAM copies of write-only SCC registers to allow read-modify-write operations:

```
$E1158E: WR3 shadows  [Port1, Port2]
$E11590: WR4 shadows  [Port1, Port2]
$E11592: WR5 shadows  [Port1, Port2]
$E11594: Baud divisor shadows [Port1, Port2]
```

## Cross-References

| File | Relationship |
|------|-------------|
| `equates.aii` | SCC register addresses, screenhole layout, baud tables |
| `serialdrvr.aii` | Complete driver implementation (~3500 lines) |
| `port1.aii` / `port2.aii` | Slot ROM pages with Pascal/BASIC/Extended entry |
| `Serial.md` | Component overview with JSON annotations |
| `BuildFFROM` | Combines outputs into final ROM image |