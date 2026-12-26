# PORT7.aii — Slot 7 AppleTalk ROM Stub

| Property | Value |
|----------|-------|
| Component | PORT7.aii — Slot 7 AppleTalk ROM Stub |
| Location | Bank $FF |
| Address Range | $FF1C06 - $FF1C08 |
| Size | 3 bytes |


## Purpose

This file implements the 256-byte expansion slot ROM for the Apple IIGS's built-in AppleTalk networking interface. On the Apple II architecture, each expansion slot ($C100-$C7FF) has a dedicated 256-byte firmware ROM that identifies the "card" and provides entry points for ProDOS and Pascal protocol access.

Since the IIGS has no physical AppleTalk card — the SCC (Z8530) serial chip is built into the motherboard — this slot ROM is mapped from the system ROM and serves as a thin dispatcher to RAM-resident AppleTalk driver code.

## Architecture

### Apple II Slot ROM Convention

```
┌─────────────────────────────────────────────────────────────────┐
│  Every Apple II expansion slot gets 256 bytes at $Cn00-$CnFF    │
│  (where n = slot number 1-7)                                    │
│                                                                  │
│  The firmware scanner checks fixed offsets for signatures:       │
│    Offset $05: Pascal signature byte 1 ($01)                    │
│    Offset $07: Device signature byte ($31 = network)            │
│    Offset $F9-$FC: 4-byte type string ('ATLK')                  │
│    Offset $FD: Card ID byte                                     │
│    Offset $FE-$FF: Version word                                 │
│                                                                  │
│  Fixed entry points:                                             │
│    $CnD8: JMP to setup/initialization vector                    │
│    $CnDB: JMP to Pascal 1.1 protocol handler                   │
└─────────────────────────────────────────────────────────────────┘
```

### Memory Map

```
$C700 ┌────────────────────────────────────┐
      │ Zero-filled padding (unused)       │  $C700-$C795: 150 bytes
$C796 ├────────────────────────────────────┤
      │ C7XXSEG: RAM forbid/permit stubs   │  JSL ramforbid; RTS
      │                                    │  JSL rampermit; RTS
$C79D ├────────────────────────────────────┤
      │ C7XX: Native mode entry            │  XCE; PEI; PLB; PLB
      │ C7XXGO: JML [execaddr]             │  Indirect jump to driver
      │ C7XXRET: CLC; XCE; RTL            │  Clean return
      │ C7ERROR: LDX #$FF; RTL            │  Error return
      │ C7PRODOS: ProDOS dispatch          │  CLC;XCE;JSL>prodos...
$C7D8 ├────────────────────────────────────┤
      │ QSETVECTOR1: JMP >$FF0000         │  Setup init vector
$C7DB │ QPASVECTOR1: JMP >$FF0003         │  Pascal protocol vector
$C7DE ├────────────────────────────────────┤
      │ Zero-filled padding                │  $C7DE-$C7F8: 27 bytes
$C7F9 ├────────────────────────────────────┤
      │ 'ATLK' (4 bytes)                   │  AppleTalk signature
$C7FD │ ID byte                            │  Card type
$C7FE │ VERSION ($1020, little-endian)     │  Firmware version 1.32
$C800 └────────────────────────────────────┘
```

### Dispatch Flow

```
  ProDOS/Pascal Call
         │
         ▼
  ┌──────────────┐     ┌───────────────────┐
  │ Slot 7 ROM   │────▶│ ROM Vectors       │
  │ $C700-$C7FF  │     │ $FF0000 (XQSETUP) │
  └──────────────┘     │ $FF0003 (XQPASCAL)│
         │              └───────────────────┘
         │                       │
         ▼                       ▼
  ┌──────────────┐     ┌───────────────────┐
  │ C7PRODOS     │────▶│ RAM Vectors       │
  │ JSL >prodos  │     │ $E11022 (PRODOS)  │
  └──────────────┘     │ $E11018 (FORBID)  │
                        │ $E1101C (PERMIT)  │
                        │ $E11000-$E11008   │
                        │ (AS entry points) │
                        └───────────────────┘
                                 │
                                 ▼
                        ┌───────────────────┐
                        │ Loaded AppleTalk  │
                        │ Driver (in RAM)   │
                        └───────────────────┘
```

## RAM Vector Reference Table

The AppleTalk driver uses RAM vectors in bank $E1 for all dispatch points:

| Address | Name | Purpose | Modified By |
|---------|------|---------|-------------|
| `$E11000` | AS Entry 0 | AppleShare entry point 0 | Driver load |
| `$E11004` | AS Entry 1 | AppleShare entry point 1 | Driver load |
| `$E11008` | AS Entry 2 | AppleShare entry point 2 | Driver load |
| `$E11018` | RAMFORBID | Lock AppleTalk workspace (mutual exclusion) | Driver load |
| `$E1101C` | RAMPERMIT | Unlock AppleTalk workspace | Driver load |
| `$E11022` | PRODOS | ProDOS block device handler entry | Driver load |

## Error Return Codes

| Return Value | Meaning |
|--------------|---------|
| `X = $FF`, `C = 1` | Error: AppleTalk driver not loaded or call failed |
| `X = status`, `C = 0` | Success: status byte returned in X |

## Routines

### C7XXSEG — RAM Forbid/Permit

Two small stubs that call the RAM-based locking routines:
- `JSL >ramforbid` ($E11018): Prevents other code from accessing AppleTalk workspace
- `JSL >rampermit` ($E1101C): Releases the workspace lock

This implements mutual exclusion for the shared AppleTalk data structures.

### C7XX / C7XXGO — Native Mode Entry

Enters 65816 native mode, sets the data bank register from the target address, then performs an indirect long jump through `execaddr` ($84-$86). This is how the firmware dispatcher chains into the RAM-loaded driver.

### C7PRODOS — ProDOS Block Device Entry

The most complex routine in this stub:
1. Enter native mode (CLC; XCE)
2. JSL to the RAM-based ProDOS handler at $E11022
3. Save result flags
4. Return to emulation mode (SEC; XCE)
5. Check V flag: if set, redirect execution to address in `PROENTRY`
6. Return via RTS

The V flag redirection is a clever technique allowing the RAM driver to chain calls without modifying the slot ROM.

### QSETVECTOR1 / QPASVECTOR1 — Protocol Vectors

Fixed at offset $D8/$DB in the slot ROM (required by the firmware scanner):
- QSETVECTOR1 → JMP $FF0000 (XQSETUP): Device initialization
- QPASVECTOR1 → JMP $FF0003 (XQPASCAL): Pascal protocol dispatch

## ATPATCH Segment

A separate assembly segment placed at $FF1C06 in the system ROM. This is a backward-compatibility patch:

```
Old ROM (ROM 00/01): AppleTalk init at $FF1C06
New ROM (ROM 03):    AppleTalk moved to $FE000C

Patch: $FF1C06: JMP >$FE000C   (3 bytes)
```

Software that hardcoded `JSL $FF1C06` continues to work because this JMP redirects to the new location.

## Key Design Decisions

1. **Thin stub pattern**: The slot ROM is only 256 bytes, so it contains no actual AppleTalk protocol logic — just dispatchers to RAM-based code. The real driver is loaded from disk into bank $E1.

2. **RAM vector table**: All entry points ($E11000-$E11022) are indirect through RAM. This allows driver updates without ROM changes.

3. **Version matching**: VERSION ($1020) matches the serial port firmware, since both share the SCC Z8530 chip and coordination is needed.

4. **Emulation mode convention**: ProDOS calls arrive in emulation mode (6502 compatible), so the stub must CLC;XCE to access 65816 features, then SEC;XCE to return.

## Historical Notes

- Converted from EdAsm to AsmIIGS format on 5/15/91 by the EdAsmCvtIIGS tool
- The 'ATLK' signature at $C7F9 is how GS/OS identifies the networking interface
- Slot 7 was the conventional AppleTalk slot on all Apple II models with networking
- The ATPATCH at $FF1C06 exists because ROM 03 reorganized the firmware layout, moving AppleTalk from bank $FF to bank $FE
- The comment about "older GS roms" refers to ROM revision 00 (1986) and ROM 01 (1987); ROM 03 shipped with System 6.0 in 1992