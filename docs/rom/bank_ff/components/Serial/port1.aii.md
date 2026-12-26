# port1.aii - Slot 1 Peripheral ROM Page (Modem Port / SCC Channel B)

| Property | Value |
|----------|-------|
| Component | port1.aii - Slot 1 Peripheral ROM Page (Modem Port / SCC Channel B) |
| Location | Bank $FF |
| Address Range | $FF0000 - $FF1C05 |
| Size | 7,174 bytes |


## Overview

This file implements the 256-byte ROM page at `$C100-$C1FF` for the Apple IIGS Slot 1 serial port (Modem Port). It provides the mandatory Apple II peripheral card ROM interface, acting as a thin entry shim that switches the 65816 into native/fast mode and dispatches to the full serial driver in bank `$FF`.

The Modem port is wired to **SCC Channel B**, accessed via hardware offset `$3C` (i.e., `SCCCMD` at `$C039`, `SCCDATA` at `$C03B`).

## Memory Layout

```
$C100 ┌──────────────────────────────────────────────────┐
      │ BASIC Entry Points                               │
      │  $C100: PR#1 init (SEP V, branch to ENTR1)      │
      │  $C105: IN#1 input (SEC, skip to ENTR1)         │
      │  $C107: PR#1 output (CLC, CLV, branch to ENTR1) │
$C10B ├──────────────────────────────────────────────────┤
      │ Pascal 1.1 DIB                                   │
      │  Signature $01, Type $31 (serial device)        │
$C114 ├──────────────────────────────────────────────────┤
      │ EXTEND - Extended Interface Entry               │
$C126 ├──────────────────────────────────────────────────┤
      │ ENTR1 - Common BASIC Handler                    │
$C136 ├──────────────────────────────────────────────────┤
      │ RSTSTATE1 - State Restoration                   │
$C148 ├──────────────────────────────────────────────────┤
      │ Pascal Entry Points                              │
      │  P1INIT / P1READ / P1WRITE / P1STATUS           │
$C164 ├──────────────────────────────────────────────────┤
      │ SETSTATE1 - Native Mode + Fast Speed Switch     │
$C194 ├──────────────────────────────────────────────────┤
      │ GETSTAT - SCC RR0 Status Read                   │
$C196 ├──────────────────────────────────────────────────┤
      │ C1XXSEG - RAM Forbid/Permit Stubs               │
$C19D ├──────────────────────────────────────────────────┤
      │ C1XX Utilities                                   │
      │  Bank switch, ProDOS dispatch, error handler    │
$C1D8 ├──────────────────────────────────────────────────┤
      │ Jump Vectors (fixed addresses)                  │
      │  QSETVECTOR1 ($C1D8): JMP xqsetup              │
      │  QPASVECTOR1 ($C1DB): JMP xqpascal             │
$C1E0 ├──────────────────────────────────────────────────┤
      │ Boot Space (RAM disk boot code)                 │
$C1F9 ├──────────────────────────────────────────────────┤
      │ Signature/ID Area                                │
      │  $C1F9-FC: Four zero bytes                      │
      │  $C1FD: ID byte ($00)                           │
      │  $C1FE-FF: Firmware version                     │
$C200 └──────────────────────────────────────────────────┘
```

| Address Range | Content |
|---------------|---------|
| `$C100-$C10A` | BASIC entry points (PR#1 init, IN#1, PR#1 output) |
| `$C10B-$C113` | Pascal 1.1 DIB (signature, device type, dispatch offsets) |
| `$C114-$C125` | Extended interface entry (EXTEND) |
| `$C126-$C135` | ENTR1 common BASIC handler |
| `$C136-$C147` | RSTSTATE1 state restoration |
| `$C148-$C163` | Pascal entry points (P1INIT/READ/WRITE/STATUS + handler) |
| `$C164-$C193` | SETSTATE1 (native mode + fast speed switch) |
| `$C194-$C195` | GETSTAT (SCC RR0 status read) |
| `$C196-$C19C` | RAM forbid/permit (C1XXSEG) |
| `$C19D-$C1D7` | C1XX utilities (bank switch, ProDOS, error handler) |
| `$C1D8-$C1DD` | Jump vectors (QSETVECTOR1, QPASVECTOR1) |
| `$C1E0-$C1F8` | Boot space (RAM disk boot code) |
| `$C1F9-$C1FF` | Signature/ID bytes and firmware version |

## Call Flow

```
  Applesoft BASIC                   Slot 1 ROM ($C100)                  Bank $FF Driver
  ═══════════════                   ═══════════════════                 ═══════════════
       │                                   │                                   │
  PR#1 ┼─────────────────────────────► Begin_C1                               │
       │                                   │ SEP V (set V flag)               │
       │                                   │ BRA ENTR1                        │
       │                                   ▼                                   │
  IN#1 ┼─────────────────────────────► $C105                                  │
       │                                   │ SEC (input mode)                 │
       │                                   │ BCC skip → ENTR1                 │
       │                                   ▼                                   │
  OUT  ┼─────────────────────────────► $C107                                  │
       │                                   │ CLC (output mode)                │
       │                                   │ CLV                              │
       │                                   ▼                                   │
       │                               ENTR1                                   │
       │                                   │ LDX #$C1                         │
       │                                   │                                   │
       │                                   └──────► SETSTATE1 ─────────────────┤
       │                                               │ Enter native mode     │
       │                                               │ Force fast speed      │
       │                                               ▼                       │
       │                                            JSL NewBasVec ─────────────► Serial I/O
       │                                               │                       │
       │                                               ▼                       │
       │                               ◄───────── RSTSTATE1                    │
       │                                               │ Restore speed         │
       │                                               │ Return to emulation   │
       │                                               ▼                       │
       │◄──────────────────────────────────────── RTS                         │


  Pascal 1.1                        Slot 1 ROM ($C148)                  Bank $FF Driver
  ═══════════                       ═══════════════════                 ═══════════════
       │                                   │                                   │
  P1INIT ─────────────────────────────► INY chain (Y=$14)                     │
  P1READ ─────────────────────────────► INY chain (Y=$13)                     │
  P1WRITE ────────────────────────────► INY chain (Y=$12)                     │
  P1STATUS ───────────────────────────► INY chain (Y=$11)                     │
       │                                   ▼                                   │
       │                               common handler                          │
       │                                   │ LDX #$C1                         │
       │                                   │ SETSTATE1                        │
       │                                   └──────► JSL NewPasVec ─────────────► Pascal I/O
       │                                               │                       │
       │◄──────────────────────────────────────── RSTSTATE1 + RTS             │
```

## Entry Points and Interfaces

### BASIC (PR#1 / IN#1)

- **$C100** (Begin_C1): Sets V flag via `SEP`, branches to ENTR1. This is the PR#1 initialization entry.
- **$C105**: Sets Carry (input mode), uses BCC-skip trick to fall through.
- **$C107**: Clears Carry (output mode), clears V, branches to ENTR1.

The V flag distinguishes initial PR#n setup from ongoing I/O. The Carry flag selects input vs. output. ENTR1 loads `X=$C1` and calls `NewBasVec` in bank `$FF`.

### Pascal 1.1 Protocol

Offsets at `$Cn0B-$Cn13` identify this as a Pascal-compatible serial device (signature `$01`, type `$31`). The INY-chain pattern encodes the function number in Y:

- P1INIT: Y = slot*16 + 4
- P1READ: Y = slot*16 + 3
- P1WRITE: Y = slot*16 + 2
- P1STATUS: Y = slot*16 + 1

The common handler calls `NewPasVec` in bank `$FF`.

### Extended Interface

At offset EXTEND, provides SmartPort-like access to advanced serial operations. Claims the `$C800` expansion space (writes `$C1` to `mslot`), then calls `NewExtVec` in bank `$FF`. Carry is preserved across the call using ROL/PLP/LSR.

## Speed Management ("Tenspeed")

### SetState1

Switches the CPU from emulation to native mode and forces fast speed (2.8 MHz):

1. Saves processor status (`PHP`)
2. `CLC` / `XCE` to enter native mode
3. Reads `CYAREG` ($C036), saves original to caller's stack frame
4. Sets bit 7 of `CYAREG` (fast mode)
5. Reads `STATEREG` ($C068), saves original to caller's stack frame
6. Clears bits 4-6 of `STATEREG` (ensures main memory / I/O access)
7. Clears `ApTalkFlag+$C1` (releases port from AppleTalk ownership)
8. Restores A, restores P, forces 8-bit M/X via `SEP #$30`

### RstState1

Restores the original machine state on exit:

1. Pops saved `CYAREG` and `STATEREG`, writes them back to hardware
2. `SEC` / `XCE` to return to emulation mode
3. Preserves the carry flag (error status) via `PHP`/`PLP` around the mode switch

## GetStat - SCC Status Read

Reads SCC Read Register 0 (RR0) for port 1:

- Looks up hardware offset from `ffdevlbl` table: `$3C` for slot 1 (Channel B)
- Checks `ApTalkFlag`: if AppleTalk owns the port, redirects to `ATStat`
- Otherwise reads `SCCCmd,Y` directly for RR0 (Rx ready, Tx empty, DCD, CTS)

Contains the author signature bytes `'MSA'` (Michael S. Askins).

## RAM Forbid/Permit (C1XXSEG at $C196)

Two entry points for managing the shared `$C800-$CFFF` expansion ROM space:

- `$C196`: `JSL ramforbid` / `RTS` - Locks the expansion space for slot 1
- `$C19B`: `JSL rampermit` / `RTS` - Releases the lock

## C1XX Utilities ($C19D+)

- **C1XX**: Bank-switching trampoline using `PEI`/`PLB`/`JML [execaddr]`
- **C1XXRET**: Returns to native mode and does `RTL`
- **C1ERROR**: Returns error code `$FF` (ierrorcode) in X via `RTL`
- **C1PRODOS**: Calls ProDOS MLI in native mode, handles errors via V flag and pushed return address

## Jump Vectors ($C1D8)

Fixed addresses for external callers (Toolbox, Control Panel):

- **QSETVECTOR1** ($C1D8): `JMP xqsetup` - Serial port parameter configuration
- **QPASVECTOR1** ($C1DB): `JMP xqpascal` - Pascal protocol dispatch

## Boot Space ($C1E0)

RAM disk boot code: switches to 16-bit native mode, sets up buffer at `$E11100`, loads command word `$0600`, and jumps to `ramdispatch` in bank `$E1`.

## Signature Area ($C1F9-$C1FF)

- `$C1F9-$C1FC`: Four zero bytes (formerly `'ATLK'` AppleTalk signature)
- `$C1FD`: ID byte (`$00`)
- `$C1FE-$C1FF`: Firmware version word (from VERSION equate in SERIAL.aii)

## Relationship to Other Files

- **SERIAL.aii**: Parent file that INCLUDEs this source within a `C1SEG` segment directive
- **equates.aii**: Defines all hardware addresses, constants, and storage locations used here
- **serialdrvr.aii**: The bank `$FF` driver containing `NewBasVec`, `NewPasVec`, `NewExtVec`, `GetStat` helpers, and all actual serial I/O logic
- **port2.aii**: Nearly identical twin for Slot 2 (Printer port), with the addition of `InitSerialPB`