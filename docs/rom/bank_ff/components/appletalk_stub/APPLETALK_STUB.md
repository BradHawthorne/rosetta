# Slot 7 AppleTalk Stub Firmware

| Property | Value |
|----------|-------|
| Component | Slot 7 AppleTalk Stub Firmware |
| Location | Bank $FF |
| Address Range | $FF1C06 - $FF1C08 |
| Size | 3 bytes |


**Sources:** `GSFirmware/ATALK/PORT7.aii`
**ROM Location:** Bank $FF ($FFC700-$FFC7FF) + Patch at $FF1C06
**Version:** $1020 (matches serial firmware)

---

## Historical Context

### The AppleTalk Migration Story

In early Apple IIGS ROM revisions (ROM 00 and ROM 01), the AppleTalk networking code resided entirely in Bank $FF alongside other firmware. This placement made sense initially—AppleTalk was considered core firmware functionality, and Bank $FF was the natural home for boot-time code.

However, as AppleTalk grew in complexity and the IIGS firmware evolved, Apple engineers faced a space crunch in Bank $FF. The solution: relocate the bulk of AppleTalk code to Bank $FE, leaving only a minimal stub in the Slot 7 ROM space.

### Backward Compatibility Challenge

The migration created a problem. Existing software—particularly older versions of AppleShare and third-party networking utilities—made direct calls to the AppleTalk initialization routine at its original Bank $FF address ($FF1C06). Breaking this compatibility was unacceptable.

Apple's solution was elegant: leave a 3-byte JMP instruction at the original address ($FF1C06) that redirects to the new AppleTalk code in Bank $FE. This "trampoline" approach maintains binary compatibility while allowing the code to live elsewhere.

As the source code comments note:

> *"The older GS roms had an AppleTalk routine in bank $FF which 'initialized' AppleTalk. The AppleTalk code is no longer in the same place... This jump supports calls to that old routine, jumping off into the real AppleTalk code in bank $FE."*

---

## Architecture

### What This Stub Actually Is

The Slot 7 ROM space contains **minimal glue code** rather than actual AppleTalk protocol implementation. Its responsibilities:

1. **Provide the 'ATLK' signature** at $C7F9 so the system recognizes slot 7 as a network card
2. **Redirect ProDOS calls** to the Bank $E1 vector at $E11022
3. **Support interrupt forbid/permit** via Bank $E1 vectors
4. **Maintain the legacy $FF1C06 entry point** for backward compatibility

The actual AppleTalk stack—including LocalTalk/LLAP protocol, Name Binding Protocol (NBP), AppleTalk Transaction Protocol (ATP), and higher-level services—lives in Bank $FE and Bank $E0/$E1 RAM.

### Memory Layout

```
┌─────────────────────────────────────────────────────────────┐
│ Slot 7 ROM Space ($C700-$C7FF)                              │
├─────────────────────────────────────────────────────────────┤
│ $C700-$C795   Reserved/unused (filled)                      │
│ $C796-$C79A   RAMFORBID: JSL $E11018, RTS                   │
│ $C79B-$C79F   RAMPERMIT: JSL $E1101C, RTS                   │
│ $C7A0-$C7A3   C7XX: Mode switch entry                       │
│ $C7A4-$C7A8   C7XXGO: JML [execaddr]                        │
│ $C7A9-$C7AC   C7XXRET: Return to emulation mode             │
│ $C7AD-$C7AF   C7ERROR: Return error code                    │
│ $C7B0-$C7C5   C7PRODOS: ProDOS interface wrapper            │
│ $C7D8-$C7DA   QSETVECTOR1: JMP $FF0000                      │
│ $C7DB-$C7DD   QPASCECTOR1: JMP $FF0003                      │
│ $C7F9-$C7FC   'ATLK' signature + device ID                  │
│ $C7FD-$C7FE   Version word ($1020)                          │
└─────────────────────────────────────────────────────────────┘

┌─────────────────────────────────────────────────────────────┐
│ Backward Compatibility Patch ($FF1C06)                      │
├─────────────────────────────────────────────────────────────┤
│ $FF1C06       JMP $FE000C (→ real AppleTalk init)           │
└─────────────────────────────────────────────────────────────┘
```

### Bank $E1 Vector Table

The stub relies on Bank $E1 vectors for all actual functionality:

| Vector | Address | Purpose |
|--------|---------|---------|
| ASEXT | $E11000 | AppleShare extended entry |
| ASBAS | $E11004 | AppleShare BASIC entry |
| ASPAS | $E11008 | AppleShare Pascal entry |
| RAMDISPATCH | $E11014 | RAM-based dispatcher |
| RAMFORBID | $E11018 | Disable interrupts for AppleTalk |
| RAMPERMIT | $E1101C | Re-enable interrupts for AppleTalk |
| PROENTRY | $E11020 | ProDOS entry address |
| PRODOS | $E11022 | ProDOS call vector |

These vectors are patched by the AppleTalk driver during system startup, allowing RAM-resident code to handle actual network operations.

---

## Network Card Identification

### The 'ATLK' Signature

The IIGS firmware identifies network cards by looking for the 4-byte ASCII signature 'ATLK' at offset $F9 in the slot ROM space:

```
$C7F9: 'A' 'T' 'L' 'K'   ; ASCII $41 $54 $4C $4B
$C7FD: $00               ; Device ID (0 = internal AppleTalk)
$C7FE: $20 $10           ; Version word $1020
```

This signature tells the system:
- A network card is present in this slot
- It supports the AppleTalk protocol
- The device ID distinguishes built-in from third-party cards

### Pascal 1.1 Protocol

Unlike slots 3 and 4, slot 7 does **not** implement the full Pascal 1.1 protocol header. There are no INIT/READ/WRITE/STATUS entry points at $C709-$C70E. This is because:

1. AppleTalk is not a Pascal-era peripheral (it didn't exist when Pascal 1.1 was defined)
2. Network I/O doesn't fit the character device model
3. The AppleTalk protocol stack handles its own initialization and data transfer

---

## ProDOS Interface

### C7PRODOS Wrapper

The stub provides a ProDOS-compatible interface at C7PRODOS that:

1. Switches to emulation mode (CLC; XCE)
2. Calls the Bank $E1 PRODOS vector ($E11022)
3. Preserves processor flags across the call
4. Returns to native mode (SEC; XCE)
5. Handles error returns via the V flag

```
C7PRODOS:
    CLC             ; Prepare for emulation mode
    XCE             ; Enter emulation mode
    JSL >PRODOS     ; Call ProDOS vector ($E11022)
    PHP             ; Save result flags
    SEC             ; Prepare for native mode
    XCE             ; Return to native mode
    PLP             ; Restore flags
    BVC noerr1      ; Branch if no error (V=0)
    LDA proentry+1  ; Load error address high
    PHA
    LDA proentry    ; Load error address low
    PHA             ; Push error return address
noerr1:
    RTS             ; Return to caller
```

### Interrupt Management

Network protocols require careful interrupt management. The RAMFORBID and RAMPERMIT routines delegate to Bank $E1 vectors:

```
RAMFORBID:
    JSL >$E11018    ; Call forbid vector
    RTS

RAMPERMIT:
    JSL >$E1101C    ; Call permit vector
    RTS
```

These allow AppleTalk to temporarily disable interrupts during critical protocol operations without affecting the rest of the system.

---

## The Legacy Patch

### $FF1C06: The Trampoline

The most important aspect of this stub for backward compatibility is the 3-byte patch at $FF1C06:

```
$FF1C06: JMP $FE000C
```

This address was the original AppleTalk initialization entry point in ROM 00/01. When the code moved to Bank $FE, this jump was left behind to catch any software still calling the old address.

The target $FE000C is the actual AppleTalk initialization routine in the new location.

### Why Not Just Update the Documentation?

In the late 1980s, distributing software updates was difficult and expensive. Many AppleShare installations and third-party networking tools were already deployed. Rather than require all this software to be updated, Apple chose to maintain the old entry point forever—a decision that cost only 3 bytes of ROM space but saved countless compatibility headaches.

---

## Relationship to Other Components

### Bank $FE AppleTalk

The real AppleTalk implementation in Bank $FE provides:
- LocalTalk/LLAP (Link-Level AppleTalk Protocol)
- AARP (AppleTalk Address Resolution Protocol)
- DDP (Datagram Delivery Protocol)
- NBP (Name Binding Protocol)
- ATP (AppleTalk Transaction Protocol)

### Serial Firmware

The version number ($1020) matches the serial firmware version, suggesting these components were maintained together. Both use the SCC (Z8530) chip for communication—AppleTalk uses one channel while serial ports use both.

### AppleShare

AppleShare file server client software relies on this stub to locate and initialize the network stack. The ASBAS/ASPAS/ASEXT vectors support different calling conventions for BASIC, Pascal, and extended applications.

---

## Design Philosophy

### Minimal Footprint

This stub exemplifies efficient firmware design:

- **Delegation over duplication**: Rather than duplicating AppleTalk code, delegate to Bank $FE
- **Vectors over code**: Use Bank $E1 vectors that can be patched by RAM-resident code
- **Compatibility through redirection**: Maintain old entry points via simple JMP instructions

### The Slot ROM Constraint

Each slot gets only 256 bytes ($Cn00-$CnFF). For complex protocols like AppleTalk, this is nowhere near enough space. The solution—using the slot ROM as a "switchboard" to redirect to larger code elsewhere—became a standard pattern in IIGS firmware design.

---

## Technical Notes

### Mode Switching

The C7XX entry point handles CPU mode transitions:

```
C7XX:
    XCE             ; Exchange carry with emulation bit
    PEI execaddr+1  ; Push execution address high
    PLB             ; Pull as data bank register
    PLB             ; (done twice for 16-bit push, 8-bit pulls)
C7XXGO:
    JML [execaddr]  ; Jump long indirect to target
C7XXRET:
    CLC             ; Clear carry for emulation mode
    XCE             ; Return to emulation mode
    RTL             ; Return long
```

This allows native-mode AppleTalk code to be called from emulation-mode software (like ProDOS 8 applications).

### Error Handling

Errors are returned via the X register with code $FF:

```
C7ERROR:
    LDX #$FF        ; Error code
    RTL             ; Return long with error
```

---

## Version History

| Version | ROM | Notes |
|---------|-----|-------|
| $1020 | ROM 03/04 | Current version, shared with serial firmware |

The version number format appears to be BCD (Binary-Coded Decimal) where $1020 represents version 1.02.0 or similar.

---

## See Also

- Bank $FE AppleTalk - Full AppleTalk implementation
- Serial Firmware - SCC driver sharing version number
- [Slot 3 Video Firmware](../video_firmware/) - Example of full Pascal 1.1 protocol