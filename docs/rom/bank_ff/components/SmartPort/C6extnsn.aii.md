# Disk II Extension (D2RECAL / D2BOOTERR)

| Property | Value |
|----------|-------|
| Component | Disk II Extension (D2RECAL / D2BOOTERR) |
| Location | Bank $FF |
| Address Range | $FF5600 - $FF63FF |
| Size | 3,584 bytes |


## Purpose

These routines reside in the SmartPort ROM segment in bank `$FF` (at `SPDRIVER = $FF5600`). They support the Slot 6 Disk II boot ROM (`C6XXcode.aii`) and the main SmartPort disk driver, providing head recalibration, media detection, DNIBL table construction, and boot error handling.

## Routine Summary

| Routine    | Entry        | Called From                | Returns     |
|------------|--------------|----------------------------|-------------|
| D2RECAL    | `JSL` (long) | C6XXcode boot entry, driver | RTL (C=status) |
| D2BOOTERR  | `JSL` (long) | C6XXcode Fugit handler     | Does not return |

## D2RECAL - Head Recalibration to Track 0

### Purpose

Seeks the Disk II drive head to Track 0, initializes the GCR decode table, and detects media presence. Called before any sector reads are attempted.

### Entry/Exit Conditions

| Condition | Entry                              | Exit (success, C=0)        | Exit (fail, C=1)   |
|-----------|------------------------------------|-----------------------------|---------------------|
| Mode      | Emulation, 8-bit M/X, IRQ disabled | Same                        | Same                |
| X         | (any)                              | `$60` (slot * 16)           | `$60`               |
| Y         | `$00`                              | `$7F`                       | `$7F`               |
| `$26-$27` | (undefined)                        | `$0800` (buffer pointer)    | `$0800`             |
| `$2B`     | (undefined)                        | `$60` (SLOTZ)               | `$60`               |
| `$3D`     | (undefined)                        | `$00` (target sector)       | `$00`               |
| `$41`     | (undefined)                        | `$00` (target track)        | `$00`               |
| DNIBL     | (undefined)                        | Built at `$356-$3D5`        | Built               |
| Carry     | (any)                              | Clear (media present)       | Set (no media)      |

### Algorithm Flow

```
D2RECAL:
    |
    v
1. Initialize IWM for reading
    LDA |$C08E,X    ; Set read mode (Q7=0)
    LDA |$C08C,X    ; Clear data latch
    LDA |$C0EA,Y    ; Select drive 1
    LDA |$C089,X    ; Motor ON
    |
    v
2. SEEKZERO: Step head inward 80 half-tracks
    (loop Y = $50 down to $00, stepping through phases)
    |
    v
3. Initialize buffer ($0800), sector ($00), track ($00)
    |
    v
4. DSKCHK0: Poll IWM for media (timeout = 50 iterations)
    |
    +---> bit 7 high: media found (C=0)
    +---> timeout: no media (C=1)
    |
    v
5. MAKTBL: Build DNIBL table (64 valid GCR entries)
    |
    v
6. Set buffer high byte ($08), Y=$7F, PLP (restore carry)
    |
    v
RTL (return to C6XXcode)
```

### IWM Phase Stepping (SEEKZERO)

The 5.25" drive uses a 4-phase stepper motor. Moving inward (toward track 0) requires activating phases in reverse sequence:

```
Step:   80  79  78  77  76  75  74  73  ...  4   3   2   1
Phase:   0   3   2   1   0   3   2   1  ...  0   3   2   1
```

Phase calculation from step counter:

```asm
    TYA                 ; A = step counter
    AND #$03            ; Phase number (0-3)
    ASL A               ; * 2 (on/off pairs)
    ORA slotz           ; Add slot offset ($60)
    TAX                 ; X = I/O address index
    LDA |$C081,X        ; Activate phase ON
```

Stepper phase soft-switch addresses (Slot 6, base offset `$60`):

| Phase | OFF address       | ON address        |
|-------|-------------------|-------------------|
| 0     | `$C080+$60=$C0E0` | `$C081+$60=$C0E1` |
| 1     | `$C082+$62=$C0E2` | `$C083+$62=$C0E3` |
| 2     | `$C084+$64=$C0E4` | `$C085+$64=$C0E5` |
| 3     | `$C086+$66=$C0E6` | `$C087+$66=$C0E7` |

A ~12ms delay (Monitor WAIT routine with A=`$56`) between steps allows the head to physically settle.

### Media Detection (DSKCHK0)

Polls the IWM data latch 50 times looking for bit 7 to go high:

```asm
    LDY #50             ; Timeout counter
DSKCHK0:
    LDA |$C08C,X        ; Read IWM data latch
    BMI dskchk1         ; Bit 7 set = nibble available (disk spinning)
    DEY                 ; Decrement timeout
    BPL dskchk0         ; Keep trying
    SEC                 ; Timeout: no media detected
DSKCHK1:
    PHP                 ; Save carry (C=0 success, C=1 timeout)
```

Timeout window: ~50 iterations * ~23 cycles / 1 MHz = ~1.15 ms (enough for ~36 nibbles at the 32 us nibble rate).

### DNIBL Table Construction (MAKTBL)

Builds a 128-byte lookup table at `$356-$3D5` mapping GCR nibbles to 6-bit values. Valid GCR nibbles have no more than one consecutive zero bit (IWM hardware requirement).

```
Input range:  X = $03 to $7F (represents disk nibbles $83-$FF)
Output:       64 valid entries mapped to values $00-$3F
Invalid entries: left as $00 (never referenced during normal reads)
```

Validation algorithm for candidate byte X:

```asm
    TXA                 ; A = candidate
    ASL A               ; A = candidate * 2
    BIT boottmp         ; Test if A AND original has any bits set
    BEQ nopatrn         ; If zero: adjacent zero bits found (invalid)
    ORA boottmp         ; Combine shifted and unshifted
    EOR #$FF            ; Complement
    AND #$7E            ; Mask to bits 6-1
TBLLOOP2:
    BCS nopatrn         ; Carry set = consecutive zeros (invalid)
    LSR A               ; Test next bit position
    BNE tblloop2        ; Continue until all bits checked
    TYA                 ; Y = sequential decode value
    STA dnibl,X         ; Store in table
    INY                 ; Next decode value
```

The test ensures no two adjacent bit positions are both zero in the candidate value. The 64 values that pass form a bijective mapping used for O(1) decode during the timing-critical sector read loop.

## D2BOOTERR - Boot Error Handler

Called when disk boot has failed irrecoverably (drive timeout, excessive read retries, or no media detected).

```asm
D2BOOTERR:
    LDA #0
    STA >retry          ; Clear retry counter at $E10FB1 (screenhole)
    JMP |booterr        ; Jump to Monitor boot error handler
                        ; (displays error, does not return)
```

### Call Path

```
C6XXcode: Fugit
    |
    LDA |$C088,X    ; Turn off drive motor
    JSL >D2BootErr  ; Long call to bank $FF
        |
        v
    Clear retry counter in bank $E1 screenholes
    JMP to Monitor booterr (displays message, halts)
```

The routine does not return to the caller. After the Monitor displays the error, control passes to the Monitor prompt or the auto-boot scan continues (handled by C6XXcode before calling D2BOOTERR).

## Cross-Reference: Caller Relationships

```
+----------------+          JSL           +----------------+
|  C6XXcode.aii  | ----------------------> |  D2RECAL       |
|  ($C600-$C6FF) |    (boot init)         |  (bank $FF)    |
|                |                         |                |
|  Fugit:        | ------JSL------------>  |  D2BOOTERR     |
|                |    (boot failure)       |  (bank $FF)    |
+----------------+                         +----------------+

+-------------------+       call           +----------------+
|  SmartPort Driver | ----------------------> |  D2RECAL       |
|  (bank $FF)       |   (disk init/seek)    |  (bank $FF)    |
+-------------------+                       +----------------+
```

Both C6XXcode (the slot ROM boot entry) and the main SmartPort driver in bank `$FF` use D2RECAL for drive initialization. D2BOOTERR is called only from the boot failure path in C6XXcode.