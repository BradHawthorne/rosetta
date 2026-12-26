# Slot 7 AppleTalk Stub Equates

| Property | Value |
|----------|-------|
| Component | Slot 7 AppleTalk Stub Equates |
| Location | Bank $FF |
| Address Range | $FF1C06 - $FF1C08 |
| Size | 3 bytes |


**Sources:** `GSFirmware/ATALK/PORT7.aii`
**ROM Location:** Bank $FF ($FFC700-$FFC7FF)

---

## Version and Device Constants

| Equate | Value | Description |
|--------|-------|-------------|
| VERSION | $1020 | Firmware version (matches serial firmware) |
| PASSIG | $01 | Pascal device signature byte |
| DEVSIG | $31 | Device signature (network type) |
| SLOT | $C7 | Slot ROM page identifier |
| ID | $00 | Device ID (0 = built-in AppleTalk) |
| IERRORCODE | $FF | Error return code |

---

## Bank $FF Entry Points

### Slot 7 ROM Space ($C700-$C7FF)

| Equate | Address | Description |
|--------|---------|-------------|
| C7XXCODE | $C700 | Start of slot 7 ROM space |
| C7XXSEG | $C796 | Start of active code |
| C7XX | $C7A0 | Mode switch entry point |
| C7XXGO | $C7A4 | Jump to execution address |
| C7XXRET | $C7A9 | Return from native mode |
| C7ERROR | $C7AD | Return with error code |
| C7PRODOS | $C7B0 | ProDOS interface wrapper |
| NOERR1 | $C7C3 | No-error return point |
| QSETVECTOR1 | $C7D8 | Setup vector redirect |
| QPASVECTOR1 | $C7DB | Pascal vector redirect |

### Network Card Signature

| Address | Value | Description |
|---------|-------|-------------|
| $C7F9 | 'ATLK' | Network card signature (4 bytes) |
| $C7FD | $00 | Device ID byte |
| $C7FE | $1020 | Version word |

---

## Backward Compatibility Patch

| Equate | Address | Description |
|--------|---------|-------------|
| ATPATCH | $FF1C06 | Legacy AppleTalk init entry |

This address contains `JMP $FE000C` to redirect old software to the new AppleTalk location.

---

## Bank $FF Setup Vectors

| Equate | Address | Description |
|--------|---------|-------------|
| XQSETUP | $FF0000 | Shared setup routine |
| XQPASCAL | $FF0003 | Shared Pascal entry |

---

## Bank $E1 Patch Vectors

### Serial/AppleTalk Shared Patches

| Equate | Address | Description |
|--------|---------|-------------|
| SERBASPATCH | $E1020C | Serial BASIC patch vector |
| SERPASPATCH | $E10210 | Serial Pascal patch vector |
| SEREXTPATCH | $E10214 | Serial extended patch vector |

### AppleShare Entry Points

| Equate | Address | Description |
|--------|---------|-------------|
| ASEXT | $E11000 | AppleShare extended entry |
| ASBAS | $E11004 | AppleShare BASIC entry |
| ASPAS | $E11008 | AppleShare Pascal entry |

### RAM Dispatch Vectors

| Equate | Address | Description |
|--------|---------|-------------|
| RAMDISPATCH | $E11014 | RAM-based dispatcher |
| RAMFORBID | $E11018 | Disable interrupts for AppleTalk |
| RAMPERMIT | $E1101C | Re-enable interrupts for AppleTalk |

### ProDOS Interface

| Equate | Address | Description |
|--------|---------|-------------|
| PROENTRY | $E11020 | ProDOS entry address (2 bytes) |
| PRODOS | $E11022 | ProDOS call vector |

---

## Hardware Registers

### State Register

| Equate | Address | Description |
|--------|---------|-------------|
| STATEREG | $C068 | Memory state register |
| CYAREG | $C036 | Speed/configuration register |

---

## Zero Page Locations

| Equate | Address | Description |
|--------|---------|-------------|
| EXECADDR | $84 | Execution address (2 bytes) |

Used by C7XX to hold the target address for indirect jumps.

---

## Processor Status Bits

| Equate | Value | Description |
|--------|-------|-------------|
| MBIT | $20 | M flag (accumulator size) |
| XBIT | $10 | X flag (index register size) |

---

## Signature Byte Details

### 'ATLK' Signature Breakdown

| Offset | Address | Value | ASCII |
|--------|---------|-------|-------|
| $F9 | $C7F9 | $41 | 'A' |
| $FA | $C7FA | $54 | 'T' |
| $FB | $C7FB | $4C | 'L' |
| $FC | $C7FC | $4B | 'K' |

### Device Identification

| Offset | Address | Value | Purpose |
|--------|---------|-------|---------|
| $FD | $C7FD | $00 | Device ID (0 = internal) |
| $FE | $C7FE | $20 | Version low byte |
| $FF | $C7FF | $10 | Version high byte |

---

## Bank $FE Target

| Equate | Address | Description |
|--------|---------|-------------|
| (AppleTalk Init) | $FE000C | Real AppleTalk initialization |

The ATPATCH at $FF1C06 jumps to this address.

---

## Mode Switching

### Emulation Mode Entry

```
CLC         ; Clear carry
XCE         ; Exchange carry with emulation bit
            ; Result: Enter emulation mode
```

### Native Mode Entry

```
SEC         ; Set carry
XCE         ; Exchange carry with emulation bit
            ; Result: Enter native mode
```

---

## ProDOS Error Convention

| Condition | V Flag | Action |
|-----------|--------|--------|
| No error | 0 | Return normally |
| Error | 1 | Push PROENTRY address, then return |

The V (overflow) flag indicates error status from ProDOS calls.

---

## Memory Map Context

```
┌─────────────────────────────────────────┐
│ Bank $E1 - AppleTalk Vectors            │
├─────────────────────────────────────────┤
│ $E1020C  Serial BASIC patch             │
│ $E10210  Serial Pascal patch            │
│ $E10214  Serial extended patch          │
│ ...                                     │
│ $E11000  AppleShare extended            │
│ $E11004  AppleShare BASIC               │
│ $E11008  AppleShare Pascal              │
│ $E11014  RAM dispatcher                 │
│ $E11018  RAM forbid                     │
│ $E1101C  RAM permit                     │
│ $E11020  ProDOS entry (2 bytes)         │
│ $E11022  ProDOS vector                  │
└─────────────────────────────────────────┘

┌─────────────────────────────────────────┐
│ Bank $FF - Slot 7 ROM ($C700-$C7FF)     │
├─────────────────────────────────────────┤
│ $FFC700  C7XXCODE (reserved area)       │
│ $FFC796  C7XXSEG (active code start)    │
│ $FFC7A0  C7XX mode switch               │
│ $FFC7D8  QSETVECTOR1                    │
│ $FFC7DB  QPASVECTOR1                    │
│ $FFC7F9  'ATLK' signature               │
│ $FFC7FD  Device ID                      │
│ $FFC7FE  Version                        │
└─────────────────────────────────────────┘

┌─────────────────────────────────────────┐
│ Bank $FF - Backward Compat Patch        │
├─────────────────────────────────────────┤
│ $FF1C06  JMP $FE000C                    │
└─────────────────────────────────────────┘

┌─────────────────────────────────────────┐
│ Bank $FE - Real AppleTalk Code          │
├─────────────────────────────────────────┤
│ $FE000C  AppleTalk initialization       │
│ ...      (full AppleTalk stack)         │
└─────────────────────────────────────────┘
```