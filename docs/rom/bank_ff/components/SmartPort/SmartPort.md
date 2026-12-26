# Apple IIGS SmartPort Driver Documentation

| Property | Value |
|----------|-------|
| Component | Apple IIGS SmartPort Driver Documentation |
| Source Files | Apple IIGS SmartPort firmware |
| Address Range | $FF5600 - $FF63FF |
| Size | 3,584 bytes |


Source: Apple IIGS SmartPort firmware
ROM Address: $FF5600 - $FF63FF (3.5KB main driver)
Slot Firmware: $C500-$C5FF (Slot 5), $C600-$C6FF (Slot 6)

## Overview

The SmartPort driver provides unified block device I/O for the Apple IIGS, supporting:
- **RAM Disk** - System RAM as a block device
- **ROM Disk** - Expansion ROM as read-only storage
- **AppleDisk 3.5** - 3.5" floppy disk drives
- **UniDisk 3.5** - External SmartPort bus devices
- **Disk II** - Legacy 5.25" floppy disk support (slot 6)

The driver implements both the ProDOS block device protocol and the extended SmartPort protocol.

## Memory Layout

### Bank $FF SmartPort Driver ($FF5600-$FF63FF)

| Address Range | Size | Function | Description |
|---------------|------|----------|-------------|
| $FF5600-$FF5605 | 6 | Jump Table | Reset, OpenWndw, Entry |
| $FF5606-$FF56FF | 250 | Disk II Support | D2Recal, D2BootErr, table building |
| $FF5700-$FF58FF | 512 | SendOnePack | Packet transmission |
| $FF5900-$FF5AFF | 512 | ReceivePack | Packet reception |
| $FF5B00-$FF5BFF | 256 | Packet Helpers | Send80, SendByte, ResetChain, EnableChain |
| $FF5C00-$FF5CFF | 256 | Divide7/Checksum | Packet encoding/checksumming |
| $FF5D00-$FF5DFF | 256 | WritePrep/Sun | Packet pipeline priming |
| $FF5E00-$FF5EFF | 256 | IWM Control | SetIWMode, WaitIWMOff, RcvCount |
| $FF5F00-$FF60FF | 512 | Entry/Dispatch | Main entry point, command routing |
| $FF6100-$FF61FF | 256 | Results/Error | Result handling, error mapping |
| $FF6200-$FF62FF | 256 | RestoreIWM/AssignID | IWM reset, device enumeration |
| $FF6300-$FF63FF | 256 | ZP Save/Boot | Zero page management, boot code |

### Slot 5 Firmware ($C500-$C5FF)

| Address | Label | Description |
|---------|-------|-------------|
| $C500 | (boot sig) | LDX #$20, LDX #$00, LDX #$03 - boot signature |
| $C503 | | CMP #0; BCS bootcase5 - boot entry check |
| $C507 | PRODOSENTRY | SEC; BCS MakeFlag - ProDOS block device entry |
| $C50A | SPENTRY | CLC - SmartPort entry |
| $C50B | MAKEFLAG | ROR A; AND #$80; STA ProFLAG - set mode flag |
| $C514 | BOOTCASE5 | BCC bc5 - process boot vs non-boot |
| $C52B | | XCE; CLC; XCE - switch to native mode |
| $C530 | | LDA #$C5; STA MSlot - set slot in MSLOT |
| $C5D8 | QSETVECTOR | JML $FF5600 - jump to main driver |
| $C5FE | | Version bytes ($20, $10 = $1020) |

### Slot 6 Firmware ($C600-$C6FF)

Disk II boot code - handles legacy 5.25" floppy disk booting.

| Address | Label | Description |
|---------|-------|-------------|
| $C600 | | Boot signature bytes |
| $C605 | | LDA #$C6; STA MSlot - set slot 6 |
| $C609 | | JSL D2recal - head to track 0 |
| $C65E | RDHD1 | Sacred code - sector read loop |
| $C6E0 | | Jump to $0801 after boot load |

## Entry Points

### Main Jump Table ($FF5600)

```asm
$FF5600  RESET        JMP Reset       ; Cold start initialization
$FF5603  OPENWNDW     JMP OpenWndw    ; Open interrupt window
$FF5606  ENTRY        JMP Entry       ; Main entry from $Cn space
```

### Entry Point Details

**RESET ($FF5600)** - Called from monitor PROCINIT during cold start:
- Saves system zero page
- Enumerates all storage devices (RAM, ROM, AppleDisk, UniDisk)
- Assigns sequential unit numbers
- Sets up device remapping based on boot device

**Entry ($FF5606)** - Main driver entry:
- Called via JML from slot $C5/$C6 firmware
- Carry flag indicates boot (set) vs normal call (clear)
- Routes to appropriate device driver based on unit number

## Protocol Modes

### ProDOS Block Device Protocol

Entry: X = slot * 16 + $C0 (e.g., $C5 for slot 5)

```
Zero Page Layout:
  $42  Command code (0=Status, 1=Read, 2=Write, 3=Format)
  $43  Unit number (DSSS0000: D=drive, SSS=slot)
  $44  Buffer address low
  $45  Buffer address high
  $46  Block number low
  $47  Block number high
```

### SmartPort Protocol

Standard SmartPort call (from bank $00):
```asm
  JSR SPentry       ; Call to SmartPort ($Cn0A)
  DFB Command       ; Command code byte
  DW  ParmList      ; Pointer to parameter list in bank 0
  BCS error         ; Returns here with carry set on error
```

Extended SmartPort call (24-bit addresses):
```asm
  JSR SPentry       ; Call to SmartPort
  DFB Command+$40   ; Command code with bit 6 set
  DW  ParmList      ; Pointer to parameter list
  DW  ^ParmList     ; Bank of parameter list
  BCS error         ; Returns here
```

## Command Reference

### Status (Command $00)

Get device status information.

**Unit 0 (Bus Status):**
- Returns: Number of devices, interrupt status

**Unit 1-N (Device Status):**
- Code 0: Device-specific status
- Code 1: Get Device Control Block
- Code 2: Return Newline Status
- Code 3: Get Device Info Block

### Read (Command $01)

Read one or more blocks from device.

**Parameters:**
1. Unit number
2. Buffer address (2 or 3 bytes)
3. Block number (2 or 3 bytes)

### Write (Command $02)

Write one or more blocks to device.

**Parameters:** Same as Read

### Format (Command $03)

Format/initialize device media.

**Parameters:**
1. Unit number

### Control (Command $04)

Device-specific control functions.

**Unit 0 Control Codes:**
- Code 0: Enable interrupts (not supported on IIGS)
- Code 1: Disable interrupts (not supported on IIGS)

### Init (Command $05)

Initialize/reset device.

**Unit 0:** Performs full device enumeration (AssignID cycle)

## Device Assignment

During initialization (AssignID), devices are assigned unit numbers in this order:

1. **Unit 1**: RAM Disk (if available)
2. **Unit 2**: ROM Disk (if available)
3. **Units 3+**: AppleDisk 3.5 drives
4. **Remaining**: UniDisk 3.5 / SmartPort bus devices

### Unit Remapping

The REMAP table ($E10FC0-$E10FC3) allows the boot device to appear as Unit 1 regardless of physical assignment:

```
Control Panel Boot Device:
  5 = Disk (first disk drive)
  8 = RAM Disk
  9 = ROM Disk

If boot device is RAM Disk:
  REMAP[0] = RamUnit (RAM Disk becomes Unit 1)
  REMAP[1] = 1 (original Unit 1 becomes Unit 2)
  ...
```

## Packet Protocol (UniDisk 3.5 / SmartPort Bus)

SmartPort uses a synchronous serial protocol over the IWM:

### Packet Structure

```
┌─────────┬──────────┬─────────┬──────────┬─────────┬──────────┬─────────┐
│ Sync    │ Packet   │ Dest ID │ Src ID   │ Pkt Type│ Aux Type │ Status  │
│ (5 bytes)│ Begin   │         │ ($80)    │         │ ($80)    │         │
│ $FF,$FC,│ ($C3)    │         │          │         │          │         │
│ $F3,$CF,│          │         │          │         │          │         │
│ $3F     │          │         │          │         │          │         │
├─────────┴──────────┴─────────┴──────────┴─────────┴──────────┴─────────┤
│ Length (2 bytes): Odd bytes, Groups of 7                               │
├────────────────────────────────────────────────────────────────────────┤
│ Data: Odd bytes + (Groups of 7 × 7) bytes                              │
│ Uses 7-in-8 encoding: MSB collected, 7 data bytes follow               │
├────────────────────────────────────────────────────────────────────────┤
│ Checksum (2 bytes, FM encoded)                                         │
├────────────────────────────────────────────────────────────────────────┤
│ Packet End ($C8)                                                       │
└────────────────────────────────────────────────────────────────────────┘
```

### 7-in-8 Encoding

Data is encoded to ensure the MSB of each byte is set (for self-clocking):

1. Collect MSBs of 7 data bytes into one "topbits" byte
2. Set MSB of topbits byte
3. Transmit: topbits, then 7 data bytes with MSB set

### Handshake Timing

```
         ____________________________
REQ _____|2                          5|_________
      _______________________________
/BSY ___|1               3             4|__________

1) Device signals ready (/BSY high)
2) Host raises REQ (data imminent)
3) Packet transmitted
4) Device acknowledges (/BSY low)
5) Host lowers REQ (complete)
```

### Timing Constraints

- Bytes sent at 32 cycles/byte (slow mode, 1 MHz)
- /BSY timeout before send: 0.55ms (BSYTO1=50)
- /BSY timeout after send: 0.12ms (BSYTO2=10)

## Disk II Support

The Slot 6 code provides legacy Disk II (5.25" floppy) support:

### D2Recal ($FF5606)

Recalibrate Disk II head to track 0:
- Sets up IWM for read mode
- Steps head inward 80 times
- Builds denibblize table at $356
- Returns carry set on error

### Boot Sector Format

The boot code at $C65E reads 4&4 encoded sectors:
- Address field: D5 AA 96 (marker), volume, track, sector, checksum
- Data field: D5 AA AD (marker), 342 nibbles, checksum

## Zero Page Management

SmartPort saves/restores the system zero page ($40-$62) on each call:

### SavSysZP

```asm
; Save system ZP to $E114E2 (SYSSAVRAM)
; Set slot 6 to internal ROM
; Configure slot arbiter
```

### ResSysZP

```asm
; Restore ZP from $E114E2
; Restore slot arbiter config
; Restore slot ROM select
```

### SavFwZP / ResFwZP

Used during interrupt window:
```asm
; Save firmware ZP to $E11512 (FWSAVRAM)
; Used when opening interrupt window in ReceivePack
```

## Interrupt Window

During long packet waits, the driver opens an interrupt window:

```asm
OpenWndw:
  LDA IntEnbl       ; Get entry interrupt state
  AND #$04          ; Check if interrupts were enabled
  BNE CloseWndw     ; Skip if interrupts disabled on entry

  JSR SavFwZp       ; Save firmware ZP
  JSR ResSysZp      ; Restore system ZP
  LDA CyaSave       ; Restore CYA for system
  STA CyaReg
  CLI               ; Enable interrupts
  NOP               ; Brief window (~1 instruction)
  SEI               ; Disable interrupts
  ; ... restore firmware state ...
CloseWndw:
  RTS
```

## IWM Configuration

### SetIWMode

Sets IWM mode register carefully to avoid false motor trigger:
```asm
; Mode byte: %00000111
;   Bit 0: Latch mode
;   Bit 1: Async handshake
;   Bit 2: Timer disabled
```

### RestoreIWM

Restores IWM to Disk II mode after SmartPort operation:
```asm
; Set mode to $2B (speed up timeout)
; Wait for motor timeout
; Set mode back to $00
```

## Error Handling

### Error Mapping for ProDOS

SmartPort errors are mapped to ProDOS-compatible codes:

| SmartPort Error | ProDOS Error | Description |
|-----------------|--------------|-------------|
| $00 | $00 | No error |
| WRITEPROT ($2B) | $2B | Write protected (pass through) |
| NODRIVE ($28) | $28 | No drive (pass through) |
| OFFLINE ($2F) | $2F | Offline (pass through) |
| $40+ | $00 | Soft error → No error |
| Other | IOERROR ($27) | → I/O error |

### Soft Errors

If bit 6 is set in the status byte, it's a "soft" error (recoverable):
- Ignored for ProDOS calls
- Returned to SmartPort callers

## Boot Sequence

### Boot from Slot 5 ($C500)

1. Check if boot entry (CMP #0 at $C503)
2. Set ProFLAG bit 6 for boot
3. Switch to native mode
4. Set MSLOT to $C5
5. Call driver via JML $FF5600
6. Driver performs boot read (block 0 → $800)
7. Verify $800 = $01 (valid boot block)
8. Jump to $0801

### Boot from Slot 6 ($C600)

1. Call D2Recal (head to track 0)
2. Read sector 0 → $800
3. Verify boot signature
4. Jump to $0801

## References

- SmartPort firmware equates - All equate definitions
- SmartPort top-level assembly - Main assembly
- SmartPort main driver - Driver source
- Slot 5 firmware page - Slot 5 firmware
- Slot 6 firmware page - Slot 6 firmware
- Disk II boot extension - Disk II code (D2Recal, D2BootErr)
- Apple IIGS Hardware Reference - IWM documentation
- Apple IIGS Firmware Reference - SmartPort protocol