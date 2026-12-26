# Slot 6 Disk II Boot ROM ($C600-$C6FF)

| Property | Value |
|----------|-------|
| Component | Slot 6 Disk II Boot ROM ($C600-$C6FF) |
| Location | Bank $FF |
| Address Range | $FF5600 - $FF63FF |
| Size | 3,584 bytes |


## Purpose

The 256-byte slot ROM page for Slot 6 implements the Disk II (5.25" floppy) boot code. This is one of the most critical and historically significant pieces of Apple II firmware -- it reads the boot sector (Track 0, Sector 0) from a 5.25" disk and transfers control to the loaded code.

## The "Sacred Code" at $C65E

The sector read loop from RDHD1 through the de-nibblize routine (DENIB1) **must** reside at exactly `$C65E`. ProDOS, commercial software, and copy-protection schemes depend on this code being at that fixed address. The original developers marked this code with the warning:

> "The following code is sacred in its present form. To change it would cause volcanos to erupt, the ground to shake, and ProDOS not to boot!"

Three bytes of zero padding before RDHD0 (`DCB.B $3,0`) and alignment of the preceding code maintain this critical offset.

## Execution Flow

```
$C600: Boot Entry
    |
    v
Initialize (PLD=$0000, DBR=$00, MSlot=$C6, disable IRQ)
    |
    v
JSL D2RECAL (bank $FF)  -->  Seek track 0, build DNIBL table
    |
    v  (C=1: no media -> Fugit)
    |
EXTENT1: Reset retry counter
    |
    +---> RDADR: Search for address field (D5 AA 96)
    |         |
    |         v
    |     RDHD1-3: Detect 3-byte mark sequence
    |         |
    |         +---> $96 found: RDSECT (decode address field)
    |         |         |
    |         |         +---> Correct sector? SEC; PHP -> search for D5 AA AD
    |         |         |         |
    |         |         |         v
    |         |         |     RDATA: Read 342 GCR bytes + checksum
    |         |         |         |
    |         |         |         v
    |         |         |     DENIBL: Merge 2-bits back into data
    |         |         |         |
    |         |         |         v
    |         |         |     INC sector; more to read? -> EXTENT1
    |         |         |         |
    |         |         |         v (all sectors loaded)
    |         |         |     GetReady -> JMP $0801
    |         |         |
    |         |         +---> Wrong sector -> RDADR
    |         |
    |         +---> $AD found (with C=1): RDATA
    |         +---> Neither: restart -> RDADR
    |
    +---> Timeout (retry exhausted) -> Fugit -> D2BootErr
```

## GCR Address Field Detection

The 3-byte mark `D5 AA 96` identifies an address field on disk:

```asm
RDHD1:  LDA |$C08C,X       ; Read IWM data latch
        BPL RDHD1           ; Wait for valid nibble (bit 7 high)
ISMRK1: EOR #$D5            ; Test for first mark byte
        BNE RETRY0          ; Not $D5: restart

RDHD2:  LDA |$C08C,X       ; Read next nibble
        BPL RDHD2           ; Wait
        CMP #$AA            ; Test for second mark byte
        BNE ISMRK1          ; Not $AA: check if it's a new $D5
        NOP                 ; Timing pad (32-cycle nibble window)

RDHD3:  LDA |$C08C,X       ; Read third nibble
        BPL RDHD3           ; Wait
        CMP #$96            ; Address mark?
        BEQ RDSECT          ; Yes: decode address field
        ; ... check for $AD (data mark) ...
```

The `BNE ISMRK1` after the `$AA` check is a clever optimization: if the byte is `$D5`, it gets tested by ISMRK1 as a potential new mark start, avoiding restarting the entire search.

## GCR Address Field Decode

After `D5 AA 96`, four 2-byte fields are read using odd-even encoding:

| Field    | Encoding (2 nibbles)                       | Decode Method        |
|----------|--------------------------------------------|----------------------|
| Volume   | `1_b7_1_b5_1_b3_1_b1`, `1_b6_1_b4_1_b2_1_b0` | ROL first, AND second |
| Track    | (same)                                     | (same)               |
| Sector   | (same)                                     | (same)               |
| Checksum | (same)                                     | Vol XOR Trk XOR Sec |

```asm
RDSEC2: LDA |$C08C,X       ; Read odd-bits nibble
        BPL RDSEC2
        ROL A               ; Shift odd bits into position
        STA BOOTTMP         ; Save in $3C

RDSEC3: LDA |$C08C,X       ; Read even-bits nibble
        BPL RDSEC3
        AND BOOTTMP         ; AND reconstructs original byte
```

## GCR Data Field - 6-and-2 Decode Algorithm

After `D5 AA AD`, 342 encoded bytes + 1 checksum byte are read in three phases:

### Phase 1: Read 86 "2-bit" Bytes into NBUF1

```
    Read 86 ($56) nibbles backward (Y from $55 to $00)
    Each nibble XOR-decoded via DNIBL table
    Stored in NBUF1 ($300-$355)
    Contains the low 2 bits for each of 256 data bytes
```

### Phase 2: Read 256 "6-bit" Bytes into Buffer

```
    Read 256 nibbles forward (Y from $00, wrapping to $00)
    Each nibble XOR-decoded via DNIBL table
    Stored at ($26),Y (buffer at $0800+)
    Contains the upper 6 bits of each data byte
```

### Phase 3: Checksum Verification

```
    Read 1 final nibble, XOR-decode
    Running XOR must equal $00
    Non-zero = checksum error -> retry sector
```

### De-Nibblize (DENIBL): Merge 2-bits Back

```
    For each of 256 data bytes (Y = $00 to $FF):
        LSR NBUF1,X    ; Shift bit 0 out of NBUF1 entry
        ROL A          ; Rotate into data byte (bit 0)
        LSR NBUF1,X    ; Shift next bit out
        ROL A          ; Rotate into data byte (bit 1)
        STA ($26),Y    ; Store completed 8-bit byte

    X cycles through NBUF1 ($56 entries), wrapping via BMI/LDX
    Each NBUF1 byte provides bits for 3 data bytes
```

## DNIBL Table Usage

The DNIBL table at `$356-$3D5` (128 bytes) provides O(1) decode of GCR nibbles:

```asm
    LDY |$C08C,X        ; Read raw nibble into Y (value $80-$FF)
    EOR DNIBL-$80,Y     ; XOR with decode table (index = nibble - $80)
                        ; Result: decoded 6-bit value XORed with running checksum
```

Only 64 of 128 possible nibble values are valid GCR bytes. The table is built algorithmically by `D2RECAL` in bank `$FF` rather than stored as a ROM constant.

## Boot Sector Read Loop - Timing Constraints

At 1 MHz, each disk nibble arrives every ~32 microseconds (~32 clock cycles). The BPL wait loops and subsequent decode logic must complete within this window:

| Operation                  | Approx. Cycles | Notes                          |
|----------------------------|----------------|--------------------------------|
| `LDA \|$C08C,X`           | 5              | Absolute indexed read          |
| `BPL` (taken, same page)  | 3              | Loop overhead                  |
| `EOR DNIBL-$80,Y`         | 5              | Table lookup + XOR             |
| `STA ($26),Y`             | 6              | Indirect indexed store         |
| Other overhead             | ~10            | Index update, branching        |
| **Total per nibble**       | ~29            | Must stay under 32             |

The NOP between RDHD2 and RDHD3 is a timing pad that ensures the next BPL loop begins at the correct cycle relative to the incoming nibble stream.

## Page Boundary Concerns

The entire boot ROM must fit in exactly 256 bytes (`$C600-$C6FF`). Key constraints:

- Three padding bytes before RDHD0 maintain the sacred `$C65E` alignment
- Two padding bytes at the end fill the page to exactly 256 bytes
- The DNIBL table is placed at `$356` (in RAM, not in this page) to avoid page-cross penalties during indexed access
- NBUF1 at `$300` is positioned so that `NBUF1,Y` access (Y from 0-85) never crosses a page boundary

## Key Memory Locations

| Address    | Name       | Purpose                                      |
|------------|------------|----------------------------------------------|
| `$03`      | (retry)    | Read retry counter (wraps $00->$FF)          |
| `$26-$27`  | (buffer)   | Sector data destination pointer ($0800+)     |
| `$2B`      | SLOTZ      | Slot * 16 value (`$60`)                      |
| `$3C`      | BOOTTMP    | Temporary storage during decode              |
| `$3D`      | (target)   | Target sector number                         |
| `$40`      | (field)    | Decoded address field value                  |
| `$41`      | (track)    | Track number from address field              |
| `$4F`      | BootDev    | Boot device slot * 16                        |
| `$0300`    | NBUF1      | 86-byte buffer for GCR "2" bits              |
| `$0356`    | DNIBL      | 128-byte de-nibblize lookup table            |
| `$0800`    | (boot blk) | Boot block load address; byte 0 = sector count |
| `$07FE`    | S6IntFlag  | Saved interrupt state                        |

## IWM Hardware Registers (Slot 6, X=$60)

| Address  | Soft-Switch      | Function                    |
|----------|------------------|-----------------------------|
| `$C0E8`  | `$C088,X` (Q6L)  | Motor OFF                   |
| `$C0E9`  | `$C089,X`        | Motor ON                    |
| `$C0EA`  | `$C08A,X`        | Drive select                |
| `$C0EC`  | `$C08C,X` (Q6L Q7L) | Read data latch          |
| `$C0EE`  | `$C08E,X` (Q6L Q7H) | Read mode register       |