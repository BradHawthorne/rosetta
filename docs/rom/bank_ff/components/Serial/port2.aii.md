# port2.aii - Slot 2 Peripheral ROM Page (Printer Port / SCC Channel A)

| Property | Value |
|----------|-------|
| Component | port2.aii - Slot 2 Peripheral ROM Page (Printer Port / SCC Channel A) |
| Location | Bank $FF |
| Address Range | $FF0000 - $FF1C05 |
| Size | 7,174 bytes |


## Overview

This file implements the 256-byte ROM page at `$C200-$C2FF` for the Apple IIGS Slot 2 serial port (Printer Port). It is structurally near-identical to `port1.aii` but targets **SCC Channel A**, accessed via hardware offset `$3B` (i.e., `SCCCMD` at `$C038`, `SCCDATA` at `$C03A`).

The key difference from port1 is the inclusion of **InitSerialPB**, a routine that re-initializes the SCC and conditionally re-enables receive interrupts. This was placed in the Slot 2 page because the main driver in bank `$FF` ran out of space, and the Slot 2 page had room available (the GetStat routine lives in port1's page only).

## Memory Layout

```
$C200 ┌──────────────────────────────────────────────────┐
      │ BASIC Entry Points                               │
      │  $C200: PR#2 init (SEP V, branch to ENTR2)      │
      │  $C205: IN#2 input (SEC, skip to ENTR2)         │
      │  $C207: PR#2 output (CLC, CLV, branch to ENTR2) │
$C20B ├──────────────────────────────────────────────────┤
      │ Pascal 1.1 DIB                                   │
      │  Signature $01, Type $31 (serial device)        │
$C214 ├──────────────────────────────────────────────────┤
      │ EXTEND2 - Extended Interface Entry              │
$C226 ├──────────────────────────────────────────────────┤
      │ ENTR2 - Common BASIC Handler                    │
$C236 ├──────────────────────────────────────────────────┤
      │ RSTSTATE2 - State Restoration                   │
$C248 ├──────────────────────────────────────────────────┤
      │ Pascal Entry Points                              │
      │  P2INIT / P2READ / P2WRITE / P2STATUS           │
$C264 ├──────────────────────────────────────────────────┤
      │ SETSTATE2 - Native Mode + Fast Speed Switch     │
$C294 ├──────────────────────────────────────────────────┤
      │ InitSerialPB - SCC Init + Interrupt Re-enable   │
      │  (Unique to Port 2 - placed here for space)     │
$C296 ├──────────────────────────────────────────────────┤
      │ C2XXSEG - RAM Forbid/Permit Stubs               │
$C29D ├──────────────────────────────────────────────────┤
      │ C2XX Utilities                                   │
      │  Bank switch, ProDOS dispatch, error handler    │
$C2D8 ├──────────────────────────────────────────────────┤
      │ Jump Vectors (fixed addresses)                  │
      │  QSETVECTOR2 ($C2D8): JMP xqsetup              │
      │  QPASVECTOR2 ($C2DB): JMP xqpascal             │
$C2E0 ├──────────────────────────────────────────────────┤
      │ Boot Space (RAM disk boot code)                 │
$C2F9 ├──────────────────────────────────────────────────┤
      │ Signature/ID Area                                │
      │  $C2F9-FC: Four zero bytes                      │
      │  $C2FD: ID byte ($00)                           │
      │  $C2FE-FF: Firmware version                     │
$C300 └──────────────────────────────────────────────────┘
```

| Address Range | Content |
|---------------|---------|
| `$C200-$C20A` | BASIC entry points (PR#2 init, IN#2, PR#2 output) |
| `$C20B-$C213` | Pascal 1.1 DIB (signature, device type, dispatch offsets) |
| `$C214-$C225` | Extended interface entry (EXTEND2) |
| `$C226-$C235` | ENTR2 common BASIC handler |
| `$C236-$C247` | RSTSTATE2 state restoration |
| `$C248-$C263` | Pascal entry points (P2INIT/READ/WRITE/STATUS + handler) |
| `$C264-$C293` | SETSTATE2 (native mode + fast speed switch) |
| `$C294-$C295` | InitSerialPB (SCC init + interrupt re-enable) |
| `$C296-$C29C` | RAM forbid/permit (C2XXSEG) |
| `$C29D-$C2D7` | C2XX utilities (bank switch, ProDOS, error handler) |
| `$C2D8-$C2DD` | Jump vectors (QSETVECTOR2, QPASVECTOR2) |
| `$C2E0-$C2F8` | Boot space (RAM disk boot code) |
| `$C2F9-$C2FF` | Signature/ID bytes and firmware version |

## Entry Points and Interfaces

### BASIC (PR#2 / IN#2)

- **$C200** (Begin_C2): Sets V flag via `SEP`, branches to ENTR2. PR#2 initialization entry.
- **$C205**: Sets Carry (input mode), uses BCC-skip trick to fall through.
- **$C207**: Clears Carry (output mode), clears V, branches to ENTR2.

ENTR2 loads `X=$C2` and calls `NewBasVec` in bank `$FF`. The X register universally identifies this as the Printer port throughout the driver.

### Pascal 1.1 Protocol

Identical structure to port1. Offsets at `$C20B-$C213` with signature `$01`, type `$31`. The INY-chain encodes functions with Y starting at `$20`:

- P2INIT: Y = $24
- P2READ: Y = $23
- P2WRITE: Y = $22
- P2STATUS: Y = $21

The common handler calls `NewPasVec` in bank `$FF`.

### Extended Interface

At offset EXTEND2, claims `$C800` expansion space (writes `$C2` to `mslot`), then calls `NewExtVec` in bank `$FF`. Carry preserved via ROL/PLP/LSR pattern.

## Speed Management ("Tenspeed")

### SetState2

Functionally identical to SetState1 in port1.aii:

1. `CLC` / `XCE` to enter native mode
2. Saves and forces `CYAREG` bit 7 (2.8 MHz fast mode)
3. Saves and clears `STATEREG` bits 4-6 (main memory access)
4. Clears `ApTalkFlag+$C2` (releases port 2 from AppleTalk)
5. Forces 8-bit M/X via `SEP #$30`

### RstState2

Identical to RstState1: restores speed, banking, and emulation mode. Note the comment "And A is destroyed" -- the accumulator is not preserved across the state restoration (return value must be in carry or other register).

## InitSerialPB - Unique to Port 2

This routine is the primary structural difference from port1.aii. It was placed here "for space reasons" -- the main serial driver segment was full, but the Slot 2 ROM page had bytes to spare (port1 uses that space for GetStat instead).

### Call Flow

```
  Control Panel / Extended Interface
          │
          │ Parameter change (baud rate, format, etc.)
          ▼
    ┌─────────────────┐
    │  InitSerialPB   │  (Slot 2 ROM page, $C294)
    └────────┬────────┘
             │
             │ 1. Save X (device index)
             ▼
    ┌─────────────────┐
    │  InitSerial     │  (Bank $FF driver)
    │                 │  - Read screenhole storage
    │                 │  - Program SCC WR3/WR4/WR5
    │                 │  - Set baud rate, format, parity
    └────────┬────────┘
             │
             │ 2. Restore X
             │ 3. Read sermode2,X flags
             ▼
    ┌─────────────────┐
    │ BfrngMask test  │  Buffered I/O enabled?
    └────────┬────────┘
             │
       ┌─────┴─────┐
       │           │
  bit 6=0      bit 6=1
       │           │
       ▼           ▼
    (skip)    ┌─────────────────┐
              │  EnableInt      │  Re-enable SCC Rx interrupts
              └─────────────────┘
             │
             ▼
         Return
```

### Function

1. Saves X register (device index / hardware offset)
2. Calls `InitSerial` to reprogram the SCC with current settings from screenhole storage (baud rate, data format, parity, handshaking via WR3/WR4/WR5 registers)
3. Restores X register
4. Reads `sermode2,X` flags for this port
5. Tests `BfrngMask` (bit 6): is buffered I/O mode enabled?
6. If buffering is active, calls `EnableInt` to re-enable SCC receive interrupts

### Use Case

Called after serial parameters are changed (e.g., baud rate update via the Control Panel or Extended interface) to re-apply hardware settings without losing the buffered reception mode. Without this, changing parameters would leave the SCC interrupts disabled, causing buffered input to stop.

Contains the author signature bytes `'MSA'` (Michael S. Askins).

## RAM Forbid/Permit (C2XXSEG at $C296)

Two entry points for managing the shared `$C800-$CFFF` expansion ROM space:

- `$C296`: `JSL ramforbid` / `RTS` - Locks the expansion space for slot 2
- `$C29B`: `JSL rampermit` / `RTS` - Releases the lock

## C2XX Utilities ($C29D+)

- **C2XX**: Bank-switching trampoline using `PEI`/`PLB`/`JML [execaddr]`
- **C2XXRET**: Returns to native mode and does `RTL`
- **C2ERROR**: Returns error code `$FF` (ierrorcode) in X via `RTL`
- **C2PRODOS**: Calls ProDOS MLI in native mode, handles errors via V flag

## Jump Vectors ($C2D8)

Fixed addresses for external callers:

- **QSETVECTOR2** ($C2D8): `JMP xqsetup` - Serial port parameter configuration
- **QPASVECTOR2** ($C2DB): `JMP xqpascal` - Pascal protocol dispatch

## Boot Space ($C2E0)

RAM disk boot code: identical to port1's boot space. Switches to 16-bit native mode, sets buffer at `$E11100`, command `$0600`, jumps to `ramdispatch`.

## Signature Area ($C2F9-$C2FF)

- `$C2F9-$C2FC`: Four zero bytes (formerly `'ATLK'` AppleTalk signature)
- `$C2FD`: ID byte (`$00`)
- `$C2FE-$C2FF`: Firmware version word (from VERSION equate in SERIAL.aii)

## Differences from port1.aii

| Aspect | port1.aii (Slot 1) | port2.aii (Slot 2) |
|--------|-------------------|-------------------|
| Port name | Modem | Printer |
| SCC Channel | B | A |
| Hardware offset | `$3C` | `$3B` |
| X register ID | `$C1` | `$C2` |
| mslot value | `$C1` | `$C2` |
| ApTalkFlag index | `+$C1` | `+$C2` |
| Unique routine | GetStat (reads RR0) | InitSerialPB (SCC init + interrupt re-enable) |
| Pascal Y base | `$10` | `$20` |

## Relationship to Other Files

- **SERIAL.aii**: Parent file that INCLUDEs this source within a `C2SEG` segment directive
- **equates.aii**: Defines all hardware addresses, constants (`BfrngMask`, `sermode2`, etc.)
- **serialdrvr.aii**: The bank `$FF` driver containing `NewBasVec`, `NewPasVec`, `NewExtVec`, `InitSerial`, `EnableInt`, and all serial I/O logic
- **port1.aii**: Nearly identical twin for Slot 1 (Modem port), with GetStat instead of InitSerialPB