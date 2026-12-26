# Slot 7 AppleTalk Stub Function Map

| Property | Value |
|----------|-------|
| Component | Slot 7 AppleTalk Stub Function Map |
| Location | Bank $FF |
| Address Range | $FF1C06 - $FF1C08 |
| Size | 3 bytes |


**Sources:** `GSFirmware/ATALK/PORT7.aii`
**ROM Location:** Bank $FF ($FFC700-$FFC7FF)

---

## Function Overview

The Slot 7 stub contains minimal code—just enough to redirect calls to the real AppleTalk implementation in Bank $FE and Bank $E1 RAM. The stub occupies approximately 106 bytes of active code within the 256-byte slot ROM space.

---

## Slot 7 ROM Functions ($C700-$C7FF)

### Reserved Space

| Address | Size | Label | Description |
|---------|------|-------|-------------|
| $C700-$C795 | 150 | (filled) | Reserved/unused space |

### RAMFORBID - Disable Interrupts

| Address | $C796 |
|---------|-------|
| **Size** | 5 bytes |
| **Entry** | Native or emulation mode |
| **Exit** | Same as entry |
| **Purpose** | Delegate interrupt disable to Bank $E1 |

```
$C796: JSL $E11018     ; Call RAMFORBID vector
$C79A: RTS             ; Return
```

**Usage:** Called before critical AppleTalk protocol operations that must not be interrupted. The actual forbid logic is in RAM, allowing it to be updated without ROM changes.

---

### RAMPERMIT - Enable Interrupts

| Address | $C79B |
|---------|-------|
| **Size** | 5 bytes |
| **Entry** | Native or emulation mode |
| **Exit** | Same as entry |
| **Purpose** | Delegate interrupt enable to Bank $E1 |

```
$C79B: JSL $E1101C     ; Call RAMPERMIT vector
$C79F: RTS             ; Return
```

**Usage:** Called after critical sections to re-enable interrupts.

---

### C7XX - Mode Switch Entry

| Address | $C7A0 |
|---------|-------|
| **Size** | 4 bytes |
| **Entry** | Native mode with target address in EXECADDR ($84-$85) |
| **Exit** | Jumps to target address |
| **Purpose** | Set up data bank and jump to execution address |

```
$C7A0: XCE             ; Exchange carry/emulation (toggle mode)
$C7A1: PEI $85         ; Push [EXECADDR+1] indirect
$C7A3: PLB             ; Pull high byte as DBR
$C7A4: PLB             ; Pull low byte (discarded by JML)
```

**Flow:** This sequence sets the Data Bank Register (DBR) from the high byte of EXECADDR before jumping. The double PLB is necessary because PEI pushes 16 bits but PLB only pops 8.

Falls through to C7XXGO.

---

### C7XXGO - Jump to Execution Address

| Address | $C7A4 |
|---------|-------|
| **Size** | 5 bytes |
| **Entry** | DBR set, EXECADDR valid |
| **Exit** | Transfers control to [EXECADDR] |
| **Purpose** | Perform indirect long jump |

```
$C7A4: PLB             ; Finish DBR setup from C7XX
$C7A5: JML [$84]       ; Jump long indirect through EXECADDR
```

**Note:** The JML [$84] instruction uses 24-bit indirect addressing, jumping to the address stored at $84-$86 (EXECADDR plus bank byte).

---

### C7XXRET - Return to Emulation Mode

| Address | $C7A9 |
|---------|-------|
| **Size** | 4 bytes |
| **Entry** | Native mode |
| **Exit** | Emulation mode, returns to caller |
| **Purpose** | Standard return sequence |

```
$C7A9: CLC             ; Clear carry (select emulation)
$C7AA: XCE             ; Enter emulation mode
$C7AB: RTL             ; Return long
```

**Usage:** Called when native-mode AppleTalk code needs to return to an emulation-mode caller (e.g., ProDOS 8 application).

---

### C7ERROR - Return Error

| Address | $C7AD |
|---------|-------|
| **Size** | 3 bytes |
| **Entry** | Any mode |
| **Exit** | X = $FF, returns to caller |
| **Purpose** | Return error code in X register |

```
$C7AD: LDX #$FF        ; Load error code
$C7AF: RTL             ; Return long
```

**Error Convention:** X = $FF indicates a general error. Specific error information may be available through other means (error vectors, etc.).

---

### C7PRODOS - ProDOS Interface

| Address | $C7B0 |
|---------|-------|
| **Size** | 19 bytes |
| **Entry** | Native mode, ProDOS call set up |
| **Exit** | V=0: success, V=1: error (PROENTRY on stack) |
| **Purpose** | Bridge between native AppleTalk and ProDOS |

```
$C7B0: CLC             ; Prepare for emulation mode
$C7B1: XCE             ; Enter emulation mode
$C7B2: JSL $E11022     ; Call PRODOS vector
$C7B6: PHP             ; Save result flags
$C7B7: SEC             ; Prepare for native mode
$C7B8: XCE             ; Return to native mode
$C7B9: PLP             ; Restore flags
$C7BA: BVC $C7C3       ; Branch if no error (V=0)
$C7BC: LDA $E11021     ; Load PROENTRY high byte
$C7BF: PHA             ; Push high byte
$C7C0: LDA $E11020     ; Load PROENTRY low byte
$C7C2: PHA             ; Push low byte
; NOERR1:
$C7C3: RTS             ; Return
```

**Protocol:**
1. Switch to emulation mode (ProDOS requirement)
2. Call the PRODOS vector at $E11022
3. Preserve processor flags
4. Return to native mode
5. If V flag set, push error handler address

**Error Handling:** When ProDOS returns an error (V=1), the routine pushes the PROENTRY vector address onto the stack. The caller can then RTS to transfer control to the error handler, or pop the address and handle the error itself.

---

### QSETVECTOR1 - Setup Vector Redirect

| Address | $C7D8 |
|---------|-------|
| **Size** | 3 bytes |
| **Entry** | - |
| **Exit** | Jumps to XQSETUP |
| **Purpose** | Redirect to shared setup code |

```
$C7D8: JMP $FF0000     ; Jump to XQSETUP
```

**Context:** XQSETUP at $FF0000 is shared setup code used by multiple slot ROMs. This redirect allows the slot ROM to present a consistent interface while sharing implementation.

---

### QPASVECTOR1 - Pascal Vector Redirect

| Address | $C7DB |
|---------|-------|
| **Size** | 3 bytes |
| **Entry** | - |
| **Exit** | Jumps to XQPASCAL |
| **Purpose** | Redirect to shared Pascal code |

```
$C7DB: JMP $FF0003     ; Jump to XQPASCAL
```

**Context:** XQPASCAL at $FF0003 is shared Pascal interface code. Although slot 7 doesn't implement full Pascal 1.1 protocol, this vector maintains interface compatibility.

---

### Signature and Version

| Address | Size | Content | Description |
|---------|------|---------|-------------|
| $C7F9 | 4 | 'ATLK' | Network card signature |
| $C7FD | 1 | $00 | Device ID |
| $C7FE | 2 | $1020 | Version number |

These bytes are read by the system during slot scanning to identify the card type and capabilities.

---

## Backward Compatibility Patch ($FF1C06)

### ATPATCH - Legacy Entry Point

| Address | $FF1C06 |
|---------|---------|
| **Size** | 3 bytes |
| **Entry** | Old software calling original AppleTalk init |
| **Exit** | Jumps to real AppleTalk in Bank $FE |
| **Purpose** | Maintain backward compatibility |

```
$FF1C06: JMP $FE000C   ; Jump to real AppleTalk init
```

**Historical Note:** This is the original AppleTalk initialization address from ROM 00/01. When AppleTalk moved to Bank $FE, this trampoline was added to catch calls from legacy software.

---

## Call Flow Diagram

```
┌──────────────────────────────────────────────────────────────┐
│                    Application Layer                          │
├──────────────────────────────────────────────────────────────┤
│  AppleShare Client  │  Third-Party Network Software          │
└─────────┬───────────┴───────────────┬────────────────────────┘
          │                           │
          ▼                           ▼
┌─────────────────────┐    ┌─────────────────────────┐
│  ASBAS ($E11004)    │    │  Legacy Call ($FF1C06)  │
│  ASPAS ($E11008)    │    │  ATPATCH                │
│  ASEXT ($E11000)    │    └───────────┬─────────────┘
└─────────┬───────────┘                │
          │                            │
          ▼                            ▼
┌─────────────────────────────────────────────────────────────┐
│               Bank $FE AppleTalk Stack                       │
│  $FE000C - Initialization                                    │
│  (LLAP, NBP, ATP, etc.)                                     │
└─────────────────────────────────────────────────────────────┘
          │
          ▼
┌─────────────────────────────────────────────────────────────┐
│               Slot 7 Stub ($C700-$C7FF)                      │
│  RAMFORBID → $E11018                                         │
│  RAMPERMIT → $E1101C                                         │
│  C7PRODOS  → $E11022                                         │
└─────────────────────────────────────────────────────────────┘
          │
          ▼
┌─────────────────────────────────────────────────────────────┐
│               Hardware Layer                                 │
│  SCC (Z8530) Channel A - LocalTalk                          │
└─────────────────────────────────────────────────────────────┘
```

---

## Size Summary

| Region | Start | End | Size | Purpose |
|--------|-------|-----|------|---------|
| Reserved | $C700 | $C795 | 150 | Unused |
| Active Code | $C796 | $C7DD | 72 | Stub functions |
| Padding | $C7DE | $C7F8 | 27 | Unused |
| Signature | $C7F9 | $C7FF | 7 | ID and version |
| **Total** | $C700 | $C7FF | **256** | Slot 7 ROM |

---

## Bank $E1 Vector Targets

These vectors are patched by the AppleTalk driver at startup:

| Vector | Address | Patched By | Typical Target |
|--------|---------|------------|----------------|
| ASEXT | $E11000 | AppleShare | AppleShare extended handler |
| ASBAS | $E11004 | AppleShare | AppleShare BASIC handler |
| ASPAS | $E11008 | AppleShare | AppleShare Pascal handler |
| RAMDISPATCH | $E11014 | AppleTalk | Protocol dispatcher |
| RAMFORBID | $E11018 | AppleTalk | Interrupt disable |
| RAMPERMIT | $E1101C | AppleTalk | Interrupt enable |
| PRODOS | $E11022 | AppleTalk | ProDOS interface |

The stub calls these vectors rather than containing the actual code, allowing:
1. RAM-resident code to be updated without ROM changes
2. Different AppleTalk versions to be loaded
3. AppleShare to hook into the protocol stack