# SmartPort.aii — Top-Level Assembly Orchestrator

| Property | Value |
|----------|-------|
| Component | SmartPort.aii — Top-Level Assembly Orchestrator |
| Location | Bank $FF |
| Address Range | $FF5600 - $FF63FF |
| Size | 3,584 bytes |


## Purpose

This is the master source file for the Apple IIGS SmartPort disk firmware. It configures the build environment, defines ROM addresses, and uses INCLUDE directives to concatenate all sub-files into a single assembly unit. The output is a multi-segment binary containing the slot 5/6 peripheral ROM and the main SmartPort driver.

## How It Works

```
  SmartPort.aii (this file)
      │
      │  Assembler directives (MACHINE, LONGA, LONGI)
      │  Version/Address equates
      │
      ├── INCLUDE 'SP.REV.HIST.aii'    (comments only)
      ├── INCLUDE '::Firmware.macros.aii'
      ├── INCLUDE 'equates.aii'        (zero page, hardware, constants)
      │
      ├── SEG 'C5C6SEG' ────────────────────────────────────┐
      │   ├── C5XXCODE PROC (ORG $C500)                    │
      │   │   └── INCLUDE 'C5XXcode.aii'                   │ Segment 1:
      │   │       (SmartPort/ProDOS entry, boot, tables)   │ Slot ROM
      │   └── C6XXCODE PROC (ORG $C600)                    │ (512 bytes)
      │       └── INCLUDE 'C6XXcode.aii'                   │
      │           (Disk II boot, GCR sector read)          │
      │                                                     ├─► C5xx.bin
      ├── SEG 'SPSEG' ─────────────────────────────────────┐
      │   └── SMARTPORT PROC (ORG $FF5600)                 │
      │       ├── JMP Reset    (+0: init)                  │ Segment 2:
      │       ├── JMP OpenWndw (+3: interrupt window)      │ Main Driver
      │       ├── JMP Entry    (+6: C5xx dispatch)         │ (~3.5KB)
      │       └── INCLUDE 'smartdrvr.aii'                  │
      │           (Full driver: packet I/O, dispatch,      │
      │            boot, RAM/ROM disk, enumeration)        │
      │       └── FillTo SPENDING                          ├─► SmartPort.bin
      └── END
```

## ROM Address Map

```
$C500 ┌────────────────────────────────┐
      │ C5XXCODE: Slot 5 SmartPort ROM │  256 bytes
$C600 ├────────────────────────────────┤
      │ C6XXCODE: Slot 6 Disk II ROM   │  256 bytes
$C700 └────────────────────────────────┘

$FF5600 ┌──────────────────────────────┐
        │ Jump Table (9 bytes)         │
        │   +0: JMP Reset             │
        │   +3: JMP OpenWndw          │
        │   +6: JMP Entry             │
$FF5609 ├──────────────────────────────┤
        │ smartdrvr.aii code body      │
        │   CBus protocol              │
        │   Command dispatch           │
        │   RAM/ROM disk               │
        │   Boot/Init                  │
$FF63FF ├──────────────────────────────┤
        │ (zero fill to boundary)      │
$FF6400 └──────────────────────────────┘  ← Diagnostics starts here
```

## Key Equates

| Name | Value | Meaning |
|------|-------|---------|
| VERSION | $0002 | Internal version (unused at runtime) |
| ROMDRIVER | $F00007 | Expansion ROM driver linkage |
| Bnk~Org | $5600 | SmartPort code offset in bank $FF |
| SPDRIVER | $FF5600 | Absolute address of SmartPort code |
| APPLEDISK | $FF3400 | AppleDisk 3.5 driver entry (separate module) |
| SPENDING | $FF6400 | End of SmartPort's ROM allocation |

## Cross-References

- **ENTRY points exported**: D2RECAL, D2BOOTERR (used by C6XXcode via IMPORT)
- **ENTRY points in C5XX**: C5BOOTM, PARMCTAB, PREAMBLE, SHIFT1-4
- **External calls**: APPLEDISK ($FF3400) for 3.5" floppy operations
- **Called by**: Monitor cold start (Reset), C5XX slot ROM (Entry), interrupt system (OpenWndw)

## Jump Table Entry Conditions

| Entry | Address | Inputs | Outputs | Called By |
|-------|---------|--------|---------|-----------|
| Reset | $FF5600 | None | IWM initialized, devices enumerated | Monitor cold start |
| OpenWndw | $FF5603 | IntEnbl flag | IRQs briefly enabled (~800µs) | Bus I/O timeout loops |
| Entry | $FF5606 | Inline params after JSL | A=error, C=flag | C5XX slot ROM |

### Entry (Main Dispatch) Input Format

```
  C5XX code executes:
    JSL SPdriver+6        ; Call Entry
    DFB command           ; Inline: command byte
    DW  parmlist          ; Inline: parameter list pointer
    ; ...continues here after return

  Entry routine:
    1. Pull return address from stack
    2. Read command byte at (return)
    3. Read parmlist pointer at (return+1)
    4. Advance return address by 3
    5. Parse parmlist, dispatch to handler
    6. Return with A=error, C=flag
```

## Boot Sequence

```
Monitor Reset
     │
     ▼
┌─────────────────┐
│ SmartPort Reset │  $FF5600
│  (slot 5 init)  │
└────────┬────────┘
         │
         ▼
┌─────────────────┐
│ Bus Reset Pulse │  Assert REQ ~80ms
│ (clear devices) │
└────────┬────────┘
         │
         ▼
┌─────────────────┐
│ Enumerate Units │  RAM disk → ROM disk → AD3.5 → Bus
│ (AssignID)      │
└────────┬────────┘
         │
         ▼
┌─────────────────┐
│ Build ReMap     │  Map boot device to unit 1
│ table           │
└────────┬────────┘
         │
         ▼
C5XX BOOT ─────────► Load boot sector → JMP $0801
```

## Build Artifacts

| Output File | Source Segment | Size | ROM Location |
|-------------|----------------|------|--------------|
| C5xx.bin | C5C6SEG ($C500) | 256 bytes | $FFC500-$FFC5FF |
| C6xx.bin | C5C6SEG ($C600) | 256 bytes | $FFC600-$FFC6FF |
| SmartPort.bin | SPSEG | ~3.5KB | $FF5600-$FF63FF |

## Historical Notes

- ROM 01 had SmartPort ORGed at $6540; ROM 03 moved it to $5600
- The "real Rom 03" comments reference the final shipping ROM layout
- SmartPort shares the SEG 'C5C6SEG' across two PROCs because LinkIIGS produces one binary segment containing both slot ROMs

## See Also

| File | Description |
|------|-------------|
| `smartdrvr.aii.md` | Complete driver implementation (5/5) |
| `equates.aii.md` | Protocol constants, packet formats (5/5) |
| `C5XXcode.aii.md` | Slot 5 ROM page details |
| `C6XXcode.aii.md` | Disk II compatibility |
| `SmartPort.md` | Component overview with JSON annotations |