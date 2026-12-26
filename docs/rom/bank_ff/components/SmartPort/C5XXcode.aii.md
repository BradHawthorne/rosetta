# Slot 5 Peripheral ROM ($C500-$C5FF)

| Property | Value |
|----------|-------|
| Component | Slot 5 Peripheral ROM ($C500-$C5FF) |
| Location | Bank $FF |
| Address Range | $FF5600 - $FF63FF |
| Size | 3,584 bytes |


## Purpose

The 256-byte slot ROM page for Slot 5 is the primary SmartPort entry point on the Apple IIGS. It occupies the fixed I/O address range `$C500-$C5FF` and serves as a thin dispatcher that switches processor mode, sets system speed, and calls the full SmartPort driver in bank `$FF`.

## Entry Points

| Entry Point    | Offset | Carry | ProFLAG | Description                          |
|----------------|--------|-------|---------|--------------------------------------|
| Auto-boot      | `$C500`| C=0   | `$C0`   | Boot scan or PR#5 entry              |
| PRODOSENTRY    | `$C50A`| C=1   | `$80`   | ProDOS block device driver           |
| SPENTRY        | `$C50D`| C=0   | `$00`   | SmartPort inline-parameter protocol  |

### Boot Signature Bytes

The Apple II boot scan requires specific signature bytes at fixed offsets:

| Offset | Instruction   | Byte Pair | Meaning                    |
|--------|---------------|-----------|----------------------------|
| `$00`  | `LDX #$20`   | `$A2 $20` | Block device identifier    |
| `$02`  | `LDX #$00`   | `$A2 $00` | SmartPort (not Disk II)    |
| `$04`  | `LDX #$03`   | `$A2 $03` | SmartPort protocol support |

## Execution Flow

```
    Auto-boot ($C500)       ProDOS ($C50A)       SmartPort ($C50D)
         |                       |                      |
    CMP #0 (A=0)            SEC                     CLC
    BCS bootcase5           BCS MakeFlag            |
         |                       |                  |
         v                       v                  v
    +--- bootcase5 <--- MakeFlag: ROR A; AND #$80; STA ProFLAG
    |
    |  1. XCE / CLC / XCE  --> Switch to 65816 Native Mode
    |  2. LDA #$C5; STA MSlot
    |  3. LDA #4; STA CmdRetry  (4 retries)
    |  4. PHB; LDA #0; PHA; PLB  (DBR = $00)
    |  5. Save CYAREG; set fast mode; disable slot 6 motor detect
    |  6. JSL SPdriver+6 ($FF5606)  --> Full driver in bank $FF
    |
    |  --- Return from bank $FF ---
    |
    |  7. Restore CYAREG (original speed)
    |  8. SEC / XCE  --> Switch back to Emulation Mode
    |  9. RTS (ProDOS/SP) or JMP $0801 (boot)
    v
```

## Native/Emulation Mode Switching

The slot ROM must operate in the caller's emulation mode context but dispatch to a native-mode driver:

```asm
; Entry: Emulation mode (E=1)
    XCE         ; Exchange C and E: saves carry in E, loads E(=1) into C
    CLC         ; Clear carry = native mode request
    XCE         ; Exchange again: C(=0)->E sets native mode, E(=1)->C preserves entry state
    SEP #$30    ; Force 8-bit M and X flags in native mode

; Exit: Restore emulation mode
    PHP         ; Save error carry from driver
    SEC         ; Set carry = emulation mode request
    XCE         ; Switch back to emulation mode (E=1)
    PLP         ; Restore carry (error status)
```

## CYAREG Save/Restore

The system speed register (`$C036`) is modified for SmartPort I/O and restored on exit:

```asm
; Save and modify:
    LDA |cyareg         ; Read current CYAREG ($C036)
    STA >CyaSave        ; Save in bank $E1 screenhole ($E10FCA)
    AND #%11111011      ; Clear bit 2: disable slot 6 motor detection
    ORA #%10000000      ; Set bit 7: enable fast mode (2.8 MHz)
    STA |cyareg         ; Write modified value

; Restore:
    LDA >CyaSave        ; Retrieve saved value
    STA |cyareg         ; Write back original speed setting
```

## Data Tables

### PARMCTAB - SmartPort Command Parameter Table

Each byte encodes the parameter count (bits 0-3) and data direction (bit 7):

| Index | Command     | Value  | Parms | Direction     |
|-------|-------------|--------|-------|---------------|
| `$00` | Status      | `$03`  | 3     | Receive       |
| `$01` | Read        | `$03`  | 3     | Receive       |
| `$02` | Write       | `$83`  | 3     | Send          |
| `$03` | Format      | `$01`  | 1     | Receive       |
| `$04` | Control     | `$83`  | 3     | Send          |
| `$05` | Init        | `$01`  | 1     | Receive       |
| `$06` | Open        | `$01`  | 1     | Receive       |
| `$07` | Close       | `$01`  | 1     | Receive       |
| `$08` | Char Read   | `$04`  | 4     | Receive       |
| `$09` | Char Write  | `$84`  | 4     | Send          |
| `$0A` | SetFmtOpts  | `$83`  | 3     | Send          |
| `$0B` | GetFmtOpts  | `$03`  | 3     | Receive       |
| `$0C` | RawRead     | `$84`  | 4     | Send          |

### SHIFT1-4 - GCR Bit Decode Tables

Four 16-byte tables for 3.5" disk GCR nibble decoding. Each table extracts a different bit pair from the encoded nibble by mapping values to `$80` or `$00`:

| Table  | Pattern                                           | Bits Extracted |
|--------|---------------------------------------------------|----------------|
| SHIFT1 | `80 80 80 80 80 80 80 80 00 00 00 00 00 00 00 00`| Bits 6-5       |
| SHIFT2 | `80 80 80 80 00 00 00 00 80 80 80 80 00 00 00 00`| Bits 4-3       |
| SHIFT3 | `80 80 00 00 80 80 00 00 80 80 00 00 80 80 00 00`| Bits 2-1       |
| SHIFT4 | `80 00 80 00 80 00 80 00 80 00 80 00 80 00 80 00`| Bit 0          |

These tables must not straddle page boundaries due to 65816 indexed addressing timing constraints during disk reads.

### PREAMBLE / SYNCTAB - CBus Sync Pattern

Used for SmartPort CBus packet synchronization. Sent in reverse order:

```
Sync bytes (sent first):  $3F $CF $F3 $FC $FF
Packet Begin Mark (last): $C3
```

The bit pattern ensures the receiving device achieves byte-boundary synchronization regardless of its initial sampling phase.

## ProDOS Device ID Bytes (Page End)

Located at the end of the slot ROM page, required by ProDOS for device identification:

| Address | Label     | Value  | Meaning                                    |
|---------|-----------|--------|--------------------------------------------|
| `$C5FB` | PCID2     | `$C0`  | Extended SmartPort commands supported       |
| `$C5FC` | (blocks)  | `$0000`| Total blocks = 0 (forces Status call)      |
| `$C5FE` | PDIDBYTE  | `$BF`  | Block device, read/status, up to 8 volumes |
| `$C5FF` | (entry)   | `$0A`  | Low byte of PRODOSENTRY offset             |

PDIDBYTE bit layout: `1 0 1 1 1 1 1 1` = block device, read-capable, status-capable, online-capable, 8 volumes max.

## Key Memory Locations

| Address      | Name      | Purpose                                   |
|--------------|-----------|-------------------------------------------|
| `$07F8`      | MSlot     | Current active slot identifier (`$C5`)    |
| `$C036`      | CYAREG    | System speed / motor detect control       |
| `$C035`      | SHADOW    | Video shadow register                     |
| `$E10FB0`    | ProFLAG   | Entry mode flags (bit 7=ProDOS, bit 6=Boot)|
| `$E10FC9`    | CmdRetry  | Command retry counter (initial value: 4)  |
| `$E10FCA`    | CyaSave   | Saved CYAREG for restoration              |
| `$FF5606`    | SPdriver+6| Full SmartPort driver entry in bank $FF   |