# SmartPort Main Driver (smartdrvr.aii)

| Property | Value |
|----------|-------|
| Component | SmartPort Main Driver (smartdrvr.aii) |
| Location | Bank $FF |
| Address Range | $FF5600 - $FF63FF |
| Size | 3,584 bytes |


## Purpose

The complete SmartPort driver body, residing in bank $FF ROM at `$FF5600`. This single 2,508-line file implements all CBus communication, SmartPort/ProDOS command dispatching, device enumeration, boot logic, and virtual disk drivers (RAM disk and ROM disk). It is the largest file in the SmartPort module and contains all runtime logic.

## Section Map

| # | Section | Lines | Label(s) | Description |
|---|---------|-------|-----------|-------------|
| 1 | D2RECAL / D2BOOTERR | 1-205 | `D2RECAL`, `D2BOOTERR` | Disk II head recalibration, DNIBL table build, boot error |
| 2 | SendOnePack | 206-711 | `SendOnePack`, `WritIWM` | CBus packet transmission (32 cyc/byte timing) |
| 3 | ReceivePack | 712-1098 | `ReceivePack`, `RdIWM` | CBus packet reception + interrupt window |
| 4 | Send/Receive Helpers | 1099-1419 | `Send80`, `SendByte`, `ResetChain`, etc. | Higher-level bus I/O (SendPack, RecPack with retry) |
| 5 | Divide7 | 1420-1552 | `Divide7` | Bytecount DIV/MOD 7 for group encoding |
| 6 | PreCheck | 1553-1634 | `PreCheck` | XOR checksum precomputation |
| 7 | DetTopBits | 1635-1696 | `DetTopBits` | Odd-byte top-bits extraction |
| 8 | PrimeWritePump | 1697-1764 | `Sun` | IWM write-pump priming (sync bytes) |
| 9 | SetIWMode | 1765-1813 | `SetIWMode`, `WaitIWMOff` | IWM mode register configuration |
| 10 | RcvCount | 1814-1908 | `RcvCount` | Reassemble received byte count from groups |
| 11 | ENTRY | 1909-2277 | `ENTRY`, `BENTRY` | Main dispatcher: SP/ProDOS command parsing |
| 12 | SKIPCOPY | 2278-2662 | `SKIPCOPY`, `RESENDCMD` | Command routing, data phase, error handling |
| 13 | AssignID | 2663-2810 | `AssignID`, `RestoreIWM` | Device enumeration + IWM restore |
| 14 | SaveZP / RestoreZP | 2811-3035 | `SavSysZP`, `ResSysZP`, `NONtoEXT` | Zero-page preserve, extended call conversion |
| 15 | BootCode | 3036-3133 | `BootCode` | Boot sector loading |
| 16 | Reset | 3134-3269 | `Reset` | Cold/warm initialization |
| 17 | RamDisk | 3270-3435 | `RAMDISK`, `FutzAddr` | RAM disk dispatch + address fixup |
| 18 | RomDisk | 3436-3692 | `ROMDISK`, `RDID` | ROM disk dispatch + signature |

## Call Flow

```
  C5XXcode.aii ($C500)                          smartdrvr.aii ($FF5600)
  ════════════════════                          ═══════════════════════
        │                                               │
        │  JSL SPdriver+6 ─────────────────────►  ENTRY (§11)
        │                                           │
        │                               ┌───────────┼───────────┐
        │                               │           │           │
        │                          Boot(C=1)    ProDOS(C=0)   SmartPort
        │                               │       ProFLAG=$80   ProFLAG=$00
        │                               │           │           │
        │                               ▼           │           │
        │                          BootCode (§15)   │           │
        │                               │           ▼           ▼
        │                               │      ┌── BENTRY ──────┐
        │                               │      │  SavSysZP(§14) │
        │                               │      │  Parse params  │
        │                               │      │  Map unit      │
        │                               │      └───────┬────────┘
        │                               │              │
        │                               │         SKIPCOPY (§12)
        │                               │              │
        │                    ┌──────────┼──────────────┼──────────┐
        │                    │          │              │           │
        │                    ▼          ▼              ▼           ▼
        │              RamDisk(§17)  RomDisk(§18)  CBus I/O    AD3.5 Driver
        │                                             │
        │                                    ┌────────┼────────┐
        │                                    ▼        ▼        ▼
        │                              SendPack  RecPack   RestoreIWM
        │                              (§4)      (§4)      (§13)
        │                                 │        │
        │                                 ▼        ▼
        │                           SendOnePack  ReceivePack
        │                              (§2)      (§3)
        │                                 │        │
        │                                 ▼        ▼
        │                           WritIWM    RdIWM
        │  ◄─────────────────────── ResSysZP (§14)
        │                              │
        ▼                              ▼
  Restore mode, RTS              Restore ZP, PLB, RTL
```

## CBus Packet Timing

All bus I/O runs at the 1 MHz slow clock. The driver switches speed by clearing CYAREG bit 7 on entry and restoring it on exit.

### Send Path (SendOnePack, Section 2)

```
Byte transmission: exactly 32 cycles per byte at 1 MHz

  Cycle: 0         8         16        24        32
         |─────────|─────────|─────────|─────────|
         LDA(zp)   ORA #$80  STA(abs,x) BIT poll  next byte
                              [WritIWM]  [ready?]

  Phase timing detail (per group of 7 bytes):
  ┌─────────────────────────────────────────────────┐
  │  Top-bits byte  │  Byte 1  │  ...  │  Byte 7   │
  │  (DetTopBits)   │ (|$80)   │       │ (|$80)    │
  └─────────────────────────────────────────────────┘

  Checksum: XOR of all unencoded data bytes, split into two FM-encoded
  bytes (high nibble, low nibble) with bit-interleaving for self-clocking:
    chk1 = (checksum >> 1) OR $AA  (bits 7,5,3,1 of checksum)
    chk2 = checksum OR $AA         (bits 6,4,2,0 of checksum)
```

### Receive Path (ReceivePack, Section 3)

```
  IWM Read Polling:
  ┌───────────────────────────────────────────────────────────┐
  │  RdIWM: PEA $FFE1 / PLB / LDA L6CLR / BPL *-3 / PLB    │
  │  Switches to bank $E1 for IWM access, polls bit 7,       │
  │  returns byte in A with bank $FF restored.                │
  │  Min execution: 25 cycles (8.75us at 350ns/cycle)         │
  └───────────────────────────────────────────────────────────┘

  Decode pipeline (per group of 7):
  1. Read top-bits byte
  2. Split into upper/lower nibbles
  3. Use SHIFT1-4 tables to get MSBs for bytes 1-7
  4. Read each data byte, EOR with shift table entry
  5. Store decoded byte to buffer
```

## REQ/BSY Handshake Protocol

```
  Host (IIGS)                                Device (3.5" drive)
       │                                          │
  ─────┼── SEND ──────────────────────────────────┼────
       │                                          │
   1.  │  Clear L6SET (data latch)                │
       │  Set IWM mode to $07 (async, latch)      │
       │                                          │
   2.  │  Assert REQ (phase 0 ON)                 │
       │────────────────────────────────────────►│
       │                                          │
   3.  │  Poll L7CLR bit 7 (BSY)                  │
       │◄────────────────────────────────────────│ /BSY goes LOW
       │                                          │
   4.  │  Transmit sync + packet data             │
       │════════════════════════════════════════►│
       │                                          │
   5.  │  Poll L7CLR bit 7 (BSY)                  │
       │◄────────────────────────────────────────│ /BSY goes HIGH
       │                                          │
   6.  │  Deassert REQ (phase 0 OFF)              │
       │────────────────────────────────────────►│
       │                                          │
  ─────┼── RECEIVE ───────────────────────────────┼────
       │                                          │
   1.  │  Poll L7CLR bit 7 (BSY)                  │
       │◄────────────────────────────────────────│ /BSY goes HIGH
       │                                          │
   2.  │  Assert REQ (phase 0 ON)                 │
       │────────────────────────────────────────►│
       │                                          │
   3.  │  Read packet from L6CLR                  │
       │◄════════════════════════════════════════│
       │                                          │
   4.  │  Poll L7CLR bit 7 (BSY)                  │
       │◄────────────────────────────────────────│ /BSY goes LOW
       │                                          │
   5.  │  Deassert REQ (phase 0 OFF)              │
       │────────────────────────────────────────►│
```

## Data Encoding: Groups of 7

```
Raw data:    B0 B1 B2 B3 B4 B5 B6   (7 bytes, full 8 bits each)

Transmitted: T  b0 b1 b2 b3 b4 b5 b6 (8 bytes on bus)
             │  │  │  │  │  │  │  │
             │  └──┴──┴──┴──┴──┴──┘── low 7 bits OR'd with $80
             │
             └── Top-bits byte: bit 7 of each source byte, packed
                 Bit 6 = MSB of B0, Bit 5 = MSB of B1, ...
                 Bit 0 = MSB of B6 (all OR'd with $80)

Odd bytes: If length MOD 7 != 0, the remainder bytes are sent first
           with their own top-bits byte before the full groups.
```

## Command Dispatch (ENTRY, Section 11)

### ProDOS Entry

ProDOS calls arrive with the unit/command already extracted by C5XXcode:
- `ProFLAG = $80` identifies ProDOS mode
- Command is translated: Read=1, Write=2, Status=0, Format=3
- Unit number is mapped through the `ReMap` table

### SmartPort Entry

SmartPort calls use the inline-parameter protocol:
```asm
    JSR SPentry          ; Return address points to params
    DFB cmdcode          ; Command byte
    DW  parmlist         ; 16-bit pointer to parameter list
    ; execution resumes here on return
```

The driver pulls the return address from the stack, reads the command byte and parameter list pointer, then advances the return address past the inline data.

### Extended SmartPort

Extended calls add `$40` to the command code and provide a 3-byte (24-bit) pointer:
```asm
    JSR SPentry
    DFB cmdcode+$40      ; Extended flag
    DW  parmlist         ; Low 16 bits
    DW  ^parmlist        ; Bank byte
```

The `NONtoEXT` routine (Section 14) converts standard calls to extended format by zero-extending the bank byte.

## Device Enumeration (AssignID, Section 13)

```
Reset sequence:
  1. Assert REQ for ~80ms (bus reset pulse)
  2. Release REQ, wait for bus settle

Unit assignment order:
  Unit 1: RAM Disk (if expanded RAM present)
  Unit 2: ROM Disk (if RDID signature found at $F00000)
  Unit 3+: AppleDisk 3.5 (internal, JSL to AD3.5 driver)
  Unit 4+: Bus devices (send INIT to each, increment on ACK)

ReMap table ($E10FBx):
  - Maps logical unit numbers to physical device IDs
  - Boot device is always remapped to unit 1
  - Remap based on BramBuffer+$28 (control panel startup setting)
```

## Zero-Page Management (Section 14)

```
SMART_ZPAGE: $40-$62 (35 bytes)

Save:   MVN $40..$62 → SysSavRam ($E10xxx)    [SavSysZP]
        Request Slot Arbiter ($E10208)

Restore: MVN SysSavRam → $40..$62             [ResSysZP]
         Release Slot Arbiter
         Restore CYAREG (system speed)
         PLB / PLP (data bank, flags)
         RTL (return to caller in bank $00)
```

## Virtual Disk Drivers

### RAM Disk (Section 17)

Dispatches to the RAM disk driver at `$E10000`:
- `FutzAddr`: Converts 16-bit buffer pointer to 24-bit by prepending the user's data bank byte
- Supports all standard commands (Status, Read, Write, Format)

### ROM Disk (Section 18)

Dispatches to the ROM disk driver at `$F00007`:
- ROM disk presence detected by the `RDID` signature (`"ROMDIS"` at `$F00000`)
- Read-only device (Write/Format return error)
- Contains the "famous bug fix" -- a missing `BRA` instruction that caused ROM disk to never be recognized on first boot in ROM 01

## Key IWM Registers

| Register | Address (slot 6) | Read/Write | Function |
|----------|-------------------|------------|----------|
| L6CLR | `$C0EC` | Read | Data latch (receive byte when bit 7 set) |
| L6SET | `$C0ED` | Write | Data latch (load transmit byte) |
| L7CLR | `$C0EE` | Read | BSY status (bit 7 = /BSY state) |
| L7SET | `$C0EF` | Write | IWM mode register |
| Phase 0 | `$C0E0/E1` | Read | REQ line (OFF/ON) |
| MonCLR | `$C0E8` | Read | Motor OFF |

## Error Handling

The driver implements a layered retry strategy:

1. **Bus-level**: `SendPack`/`RecPack` retry `CmdRetry` times (set to 4 by C5XXcode)
2. **Packet-level**: `ReceivePack` has its own timeout loop for sync/mark detection
3. **Application-level**: Errors propagated via carry flag + A register error code

Error translation for ProDOS:
```
SmartPort Code → ProDOS Code
  $27 (IOERROR)   → $27
  $28 (NODRIVE)   → $28
  $2B (WRITEPROT) → $2B
  $2D (BADBLOCK)  → $2D
  others           → $27 (general I/O error)
```

## Interrupt Window (OpenWndw)

During bus waits, the driver briefly enables interrupts (~800us) to prevent system starvation:

```
OpenWndw:
  1. Check IntEnbl flag (skip if caller had IRQs disabled)
  2. Save zero page to secondary buffer
  3. CLI (enable IRQs for ~800us)
  4. SEI (disable again)
  5. Restore zero page
  6. Return to poll loop
```

This prevents the system clock, keyboard, and mouse from becoming unresponsive during long device timeouts.

## Historical Notes

- The "Tenspeed" reference in Section 18 is the codename for the ROM 03 revision
- The IWM mode value `$07` means: no timer, asynchronous handshake, latch mode
- `WASTE` timing loops in SendOnePack use precise NOP/branch sequences to hit exactly 32 cycles; page-crossing branches are explicitly avoided with ORG alignment
- The `Sun` routine name (Section 8) is likely an abbreviation for "Start Up Nibbles" -- it primes the IWM write shift register with sync bytes before packet transmission
- MSA (Michael Askins) originated the bus protocol; RBM (Ray Montagne) ported to IIGS; JOA (John Arkley) maintained through ROM 03

## Routine Reference

### Entry Points

| Address | Name | Inputs | Outputs | Description |
|---------|------|--------|---------|-------------|
| $FF5600 | ENTRY | Inline params after JSL | A=error, C=error flag | Main SmartPort dispatcher |
| $FF5603 | BENTRY | ProFLAG, CmdByte, parms | A=error, C=error flag | Boot/ProDOS entry |

### Internal Routines

| Routine | Inputs | Outputs | Preserves | Description |
|---------|--------|---------|-----------|-------------|
| SendOnePack | X=byte count, DstPtr=buffer | C=error | Y | Transmit packet with checksum |
| ReceivePack | X=max bytes, DstPtr=buffer | X=received count, C=error | — | Receive packet with timeout |
| SendPack | X=count, DstPtr=buffer | C=error | — | Send with retry (CmdRetry times) |
| RecPack | X=max, DstPtr=buffer | X=count, C=error | — | Receive with retry |
| Divide7 | A=bytecount | X=quotient, A=remainder | Y | Count DIV 7, MOD 7 |
| PreCheck | DstPtr=buffer, X=count | Checksum in zp | — | XOR checksum computation |
| DetTopBits | A=top-byte, index in X | Bits extracted to work area | — | Extract MSBs for group decode |
| SetIWMode | A=mode value | — | X, Y | Configure IWM mode register |
| RdIWM | — | A=byte, bit 7 clr=timeout | X, Y | Poll and read IWM data latch |
| WritIWM | A=byte | — | — | Write byte to IWM data latch |
| AssignID | — | Unit table populated | — | Enumerate all bus devices |
| SavSysZP | — | ZP saved to SysSavRam | — | Preserve system zero page |
| ResSysZP | — | ZP restored, RTL | — | Restore ZP and return |
| BootCode | UnitNum | C=error, boot sector at $800 | — | Load boot block |
| Reset | — | IWM initialized | — | Cold/warm init sequence |
| RAMDISK | Command in CmdByte | A=error, C=flag | — | Dispatch to RAM disk |
| ROMDISK | Command in CmdByte | A=error, C=flag | — | Dispatch to ROM disk |

### Zero Page Usage ($40-$62)

| Offset | Name | Description |
|--------|------|-------------|
| $40-$42 | DstPtr | 24-bit destination/source pointer |
| $43-$45 | SrcPtr | 24-bit source pointer (for block moves) |
| $46 | CmdByte | Current command code |
| $47 | UnitNum | Target device unit number |
| $48-$49 | BlkNum | 16-bit block number |
| $4A | ProFLAG | $80=ProDOS, $00=SmartPort |
| $4B-$4C | ByteCnt | Byte count for data transfer |
| $4D | CmdRetry | Retry counter |
| $4E-$50 | DataBank | User's data bank for buffer access |
| $51-$62 | Work | Scratch area for encoding/decoding |