# ATALK — AppleTalk Networking Firmware Stub

| Property | Value |
|----------|-------|
| Component | ATALK — AppleTalk Networking Firmware Stub |
| Location | Bank $FF |
| Address Range | $FF1C06 - $FF1C08 |
| Size | 3 bytes |


## Purpose

This directory contains the minimal firmware required to support AppleTalk networking on the Apple IIGS. Unlike the other GSFirmware subdirectories which contain substantial driver implementations, ATALK is merely a 256-byte slot ROM stub that dispatches to RAM-resident driver code.

## Architecture

### Role in the System

```
┌─────────────────────────────────────────────────────────────────────────┐
│                        Apple IIGS ROM ($FE-$FF)                         │
├─────────────┬──────────┬──────────┬──────────┬──────────┬──────────────┤
│ Monitor     │ Serial   │ SmartPort│ Applesoft│ Diag     │ ...          │
├─────────────┴──────────┴──────────┴──────────┴──────────┴──────────────┤
│                                                                         │
│  Slot ROM Space ($C100-$C7FF):                                          │
│    $C500: SmartPort (disk)        ← substantial code                    │
│    $C600: Disk II boot            ← boot loader                         │
│    $C700: AppleTalk (THIS)        ← thin dispatcher stub                │
│                                                                         │
├─────────────────────────────────────────────────────────────────────────┤
│                                                                         │
│  RAM Vectors (Bank $E1):                                                │
│    $E11000: AppleShare Extended   ← patched by loaded driver            │
│    $E11004: AppleShare BASIC      ← patched by loaded driver            │
│    $E11008: AppleShare Pascal     ← patched by loaded driver            │
│    $E11014: RAM Dispatch          ← patched by loaded driver            │
│    $E11018: RAM Forbid            ← mutual exclusion                    │
│    $E1101C: RAM Permit            ← mutual exclusion                    │
│    $E11020: ProDOS Entry          ← patched by loaded driver            │
│    $E11022: ProDOS Command        ← patched by loaded driver            │
│                                                                         │
└─────────────────────────────────────────────────────────────────────────┘
```

### Why Is It So Small?

The Apple IIGS AppleTalk implementation is primarily a RAM-loaded driver, not ROM firmware. The reasons:

1. **Space constraints**: The 128KB ROM must hold the entire OS bootstrap, monitor, BASIC interpreter, diagnostics, serial driver, and disk drivers. AppleTalk is too large.

2. **Updateability**: Networking protocols evolve. A RAM-loaded driver can be updated via system software without ROM changes.

3. **Slot ROM limits**: Each slot only gets 256 bytes ($Cn00-$CnFF). The actual AppleTalk stack (LAP, DDP, ATP, etc.) requires many kilobytes.

The real AppleTalk driver is loaded from the System disk during GS/OS boot and patches the RAM vectors in bank $E1.

## Hardware

The AppleTalk interface uses **Port 1** of the Zilog Z8530 SCC (Serial Communications Controller):

```
┌──────────┐          ┌──────────┐          ┌──────────────┐
│  65C816  │◄────────►│  Z8530   │◄────────►│ RS-422/      │
│  CPU     │  I/O Bus │  SCC     │  Serial  │ LocalTalk    │
│          │          │ Channel A│          │ Transceiver  │
└──────────┘          │ Channel B│          └──────────────┘
                      └──────────┘                │
                                                  │ LocalTalk
                                            ┌─────┴─────┐
                                            │ AppleTalk  │
                                            │ Network    │
                                            └───────────┘
```

- **Channel A**: Printer port (slot 1)
- **Channel B**: Modem port (slot 2) — also available for AppleTalk
- **Slot 7**: The conventional "network slot" on Apple II systems

## Authors and Dates

| Item | Detail |
|------|--------|
| Original code | Unknown (Apple Computer, Inc.) |
| EdAsm conversion | May 15, 1991, EdAsmCvtIIGS v1.2d7 |
| Makefile | June 13, 1991, JOA (John Arkley) |
| Copyright | Apple Computer, Inc. 1991 |

## File Listing

| File | Lines | Purpose |
|------|-------|---------|
| PORT7.aii | 124 | Slot 7 ROM stub + ATPATCH compatibility jump |
| ATALK.make | 13 | MPW build script |

## Build Output

| Binary | Address | Size | Description |
|--------|---------|------|-------------|
| C7xx.bin | $C700-$C7FF | 256 bytes | Slot 7 peripheral ROM image |
| ATpatch.bin | $FF1C06-$FF1C08 | 3 bytes | JMP $FE000C compatibility patch |

## Build Dependencies

```
PORT7.aii
    │
    └── INCLUDE '::Monitor:Monitor.macros.aii'
```

## Key Technical Highlights

1. **Card signature**: 'ATLK' at $C7F9 identifies the slot as an AppleTalk interface to GS/OS and other system software.

2. **V-flag redirection**: The ProDOS entry point uses the Overflow flag as a "redirect" signal — if the RAM handler sets V=1, the stub pushes a new return address from PROENTRY, causing the RTS to jump there instead of returning to the original caller.

3. **Dual-segment output**: A single source file produces two physically separate ROM regions (slot ROM at $C700 and patch at $FF1C06) using the AsmIIGS `SEG` directive.

4. **RAM mutual exclusion**: The forbid/permit pattern implements a simple lock for the shared AppleTalk workspace, preventing corruption if interrupts or DMA attempt concurrent access.

## Historical Notes

- "Slot 7 AppleTalk" was established on the Apple IIe with the Apple II Workstation Card, which was a physical card in slot 7. The IIGS internalized this but maintained the slot 7 convention.
- ROM 00 (1986) and ROM 01 (1987) had more AppleTalk code in bank $FF. ROM 03 (1992) moved it to bank $FE, requiring the ATPATCH compatibility shim.
- The VERSION value $1020 matches the Serial firmware, reflecting their shared use of the Z8530 SCC chip.
- The `ramforbid`/`rampermit` pattern is the same mutual exclusion mechanism used by the Serial driver for SCC channel access coordination.

## RAM Vector Table (Bank $E1) — Detail

The AppleTalk RAM vectors at $E11000+ are initialized to default "not loaded" handlers by the ROM, then patched by the system driver during boot.

### Vector Layout

| Address | Name | Size | Purpose |
|---------|------|------|---------|
| $E11000 | ATP_EXTENDED | 4 | Extended protocol entry (JSL target) |
| $E11004 | ATP_BASIC | 4 | BASIC interface entry |
| $E11008 | ATP_PASCAL | 4 | Pascal interface entry |
| $E1100C | ATP_RESERVED1 | 4 | Reserved |
| $E11010 | ATP_RESERVED2 | 4 | Reserved |
| $E11014 | RAM_DISPATCH | 4 | Main RAM driver dispatch |
| $E11018 | RAM_FORBID | 4 | Acquire mutual exclusion lock |
| $E1101C | RAM_PERMIT | 4 | Release mutual exclusion lock |
| $E11020 | PRODOS_ENTRY | 2 | ProDOS device entry (16-bit) |
| $E11022 | PRODOS_CMD | 2 | ProDOS command byte storage |

### Default (Unloaded) State

When no AppleTalk driver is loaded, the vectors contain:

```
$E11000: 6B          RTL         ; Immediate return (no handler)
$E11001: EA EA EA    NOP NOP NOP ; Padding
$E11004: 6B          RTL         ; Immediate return
...
$E11014: 6B          RTL         ; No dispatch handler
$E11018: 60          RTS         ; Forbid = no-op
$E1101C: 60          RTS         ; Permit = no-op
$E11020: 00 00       .DW $0000   ; ProDOS = offline
```

### Loaded State (After GS/OS Boot)

When ATALK.DRIVER is loaded from the System disk:

```
$E11014: 5C xx xx E1   JML atalk_dispatch  ; Points to RAM driver
$E11018: 5C xx xx E1   JML atalk_forbid    ; Lock SCC access
$E1101C: 5C xx xx E1   JML atalk_permit    ; Unlock SCC access
$E11020: xx xx         .DW device_entry    ; Points to loaded driver
```

### Driver Loading Sequence

```
GS/OS Boot
    │
    ▼
┌────────────────────────────────┐
│ 1. Load ATALK.DRIVER from      │
│    */SYSTEM/DRIVERS/           │
└───────────┬────────────────────┘
            │
            ▼
┌────────────────────────────────┐
│ 2. Driver init routine:        │
│    - Allocate RAM workspace    │
│    - Initialize LAP/DDP/ATP    │
│    - Patch $E11014 dispatch    │
│    - Patch $E11018 forbid      │
│    - Patch $E1101C permit      │
│    - Install IRQ handler       │
└───────────┬────────────────────┘
            │
            ▼
┌────────────────────────────────┐
│ 3. Slot 7 ROM now dispatches   │
│    to RAM driver via vectors   │
└────────────────────────────────┘
```

## Entry Points Reference

### Slot ROM ($C700)

| Address | Name | Purpose |
|---------|------|---------|
| $C700 | C7_ID | Card identification bytes |
| $C705 | C7_PRODOS | ProDOS device entry (checks V flag) |
| $C70A | C7_SMARTPORT | SmartPort protocol entry |
| $C7F9 | C7_SIGNATURE | 'ATLK' signature for driver detection |

### Patch ROM ($FF1C06)

| Address | Name | Purpose |
|---------|------|---------|
| $FF1C06 | ATPATCH | JMP $FE000C (compatibility for ROM 01 callers) |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| Serial | Shares Z8530 SCC; coordinate via forbid/permit |
| Monitor | IRQ_APTLK vector at $E10020 handles SCC interrupts |
| Firmware.Equates | SCC register definitions ($C038-$C03B) |

---

<!-- ROM_EXPLORER_ANNOTATIONS
{
  "component": "ATALK",
  "version": "ROM4 prototype",
  "quality_rating": "5/5",
  "entry_points": [
    {"address": "0xC700", "name": "C7_ID", "convention": "slot_rom", "purpose": "Card identification"},
    {"address": "0xC705", "name": "C7_PRODOS", "convention": "prodos_device", "purpose": "ProDOS entry with V-flag redirect"},
    {"address": "0xC70A", "name": "C7_SMARTPORT", "convention": "smartport", "purpose": "SmartPort protocol entry"},
    {"address": "0xC7F9", "name": "C7_SIGNATURE", "convention": "data", "purpose": "ATLK signature bytes"},
    {"address": "0xFF1C06", "name": "ATPATCH", "convention": "jmp", "purpose": "ROM01 compatibility patch"}
  ],
  "ram_vectors": {
    "base": "0xE11000",
    "vectors": [
      {"offset": "0x00", "name": "ATP_EXTENDED", "size": 4},
      {"offset": "0x04", "name": "ATP_BASIC", "size": 4},
      {"offset": "0x08", "name": "ATP_PASCAL", "size": 4},
      {"offset": "0x14", "name": "RAM_DISPATCH", "size": 4},
      {"offset": "0x18", "name": "RAM_FORBID", "size": 4},
      {"offset": "0x1C", "name": "RAM_PERMIT", "size": 4},
      {"offset": "0x20", "name": "PRODOS_ENTRY", "size": 2}
    ]
  },
  "signature": "41 54 4C 4B"
}
-->