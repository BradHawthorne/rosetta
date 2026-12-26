# write.aii - GCR/MFM Write and Raw Read Routines

| Property | Value |
|----------|-------|
| Component | write.aii - GCR/MFM Write and Raw Read Routines |
| Location | Bank $FF |
| Address Range | $FF3400 - $FF55FF |
| Size | 8,704 bytes |


## Purpose

This module implements the disk write path for the Apple IIGS 3.5" floppy driver, supporting both GCR (800K) and MFM (1440K) encoding modes. It also contains the MergeIt buffer recombination routine and RawRead diagnostic commands.

The file contains four major functional blocks:

1. **WritePrep** -- Splits and checksums 512-byte user data into triple nibble buffers
2. **WriteData~GCR** -- Writes a single GCR data field via the IWM
3. **mfmWriteData** -- Writes a single MFM data field via the ISM (SWIM)
4. **MergeIt** -- Recombines triple buffers into contiguous user buffer after GCR read
5. **RawRead** -- Extended command for capturing raw un-decoded disk bytes

---

## WritePrep: Data Splitting and Checksum

### Overview

The Apple 3.5" GCR format uses "6-and-2" nibblization: each byte on disk must have bit 7 set and no two consecutive zero bits. Since raw 8-bit data violates these constraints, WritePrep transforms 512 bytes of user data into three parallel buffers of 6-bit values plus a rolling XOR checksum.

### Data Splitting Diagram

```
User Buffer (512 bytes = 171 groups of 3, except last group is partial)
+---+---+---+---+---+---+---+---+---+---+---+---+--
| A | B | C | A | B | C | A | B | C | A | B | C |...
+---+---+---+---+---+---+---+---+---+---+---+---+--
  |   |   |   |   |   |   ...
  |   |   |   |   |   |
  v   v   v   v   v   v
+------+------+------+
| buf1 | buf2 | buf3 |   Three 175-byte buffers in bank $E1
+------+------+------+   ($0C00, $0D00, $0E00)

Each byte stored = data XOR running_checksum:
  buf1[x] = byteA XOR csumc
  buf2[x] = byteB XOR csuma
  buf3[x] = byteC XOR csumb
```

### Rolling Checksum Algorithm

Three checksum accumulators (csuma, csumb, csumc) are maintained across all groups. The update sequence for each 3-byte group is:

```
1. ROL csumc         (rotate left with bit 7 wrapping to bit 0)
2. csuma += byteA    (with carry from ROL)
3. csumb += byteB    (with carry from previous ADC)
4. csumc += byteC    (with carry from previous ADC)
```

The rotate between processing byte C and byte A provides the "rolling" quality -- the checksum is position-dependent, catching transposition errors.

### Fourth Checksum Byte (wcsum)

After all groups are processed, a fourth checksum byte is synthesized from the top 2 bits of each accumulator:

```
wcsum format: [AA BB CC CC]
  bits 7-6: top 2 bits of csuma
  bits 5-4: top 2 bits of csumb
  bits 3-2: top 2 bits of csumc
  bits 1-0: top 2 bits of csumc (duplicated)

Construction uses an EOR/AND/EOR bit-merge trick:
  1. A = csumc >> 2                    ; 00CCCCCC
  2. A = (A EOR csumb) AND $3F EOR csumb  ; BBCCCCCC  (replace low 6 with csumb)
  3. A = A >> 2                        ; 00BBCCCC
  4. A = (A EOR csuma) AND $3F EOR csuma  ; AABBCCCC  (replace low 6 with csuma)
  5. A = A >> 2                        ; 00AABBCC
  6. Store as wcsum
```

### Nibble Priming (16-bit Accumulator Trick)

Before entering the timing-critical write loop, the first group's bytes are "primed" into Cbyte1/Cbyte2/Cbyte3 and the B accumulator. The 65816's 16-bit accumulator mode is exploited to build the extra-bits nibble:

```
65816 Accumulator: [B byte : A byte]
                    hidden   visible

For each data byte:
  1. LDA bufN+175        ; load data byte into low A
  2. STA CbyteN          ; save low 6 bits
  3. REP #$20            ; switch to 16-bit accumulator
  4. ASL A               ; shift bit 7 of low byte -> bit 0 of B
  5. ASL A               ; shift bit 6 of low byte -> bit 0 of B (prev -> bit 1)
  6. SEP #$20            ; return to 8-bit (B retains shifted bits)

After all three bytes:
  B = [00 A7A6 B7B6 C7C6]  = 6-bit extra nibble for NIBTAB lookup
```

---

## GCR Write Sequence

### Timing Constraints

At GCR data rate, each nibble byte must be written within approximately 32 microseconds. The code interleaves NIBTAB lookups and bit-shifting with IWM polling to avoid dead wait loops.

### Write Sequence Diagram

```
Time --->

  |<-- Sync -->|<--- Data Marks (8 bytes) --->|<-- Sector# -->|
  |    $FF     | datamarks[7]...datamarks[0]  | nibtab[sect]  |
  |            | ($FF,$D5,$AA,$AD,...)        | OR'd with $80 |
  |            |                              |               |
  +----+-------+------------------------------+---------------+
  |    |                                                      |
  | IWM Write Mode Entry                                      |
  | (BIT L6SET)                                               |
  |                                                           |
  +-----------------------------------------------------------+

  |<------------ 174 groups x 4 nibbles = 696 nibbles -------->|
  |<+2 extra>=698|
  | For each group:                                             |
  |   Extra | ByteA | ByteB | ByteC                             |
  |   bits  | low6  | low6  | low6                              |
  |         |       |       |                                   |
  +----+----+----+----+----+----+----+----+----+----+----+------+

  |<-- Checksum (4 nibbles) -->|<-- Bitslip (2 bytes) -->|
  | csumc | csumb | csuma | wcsum | bsmarks[2..0]       |
  | AND $3F each, via NIBTAB  | ($DE, $AA)              |
  |                            |                         |
  +----------------------------+-------------------------+

  |<-- Underrun wait -->|<-- Exit write mode -->|
  | BIT L6CLR until BVS | BIT L7CLR            |
  | (V flag = underrun) | (returns to read)    |
  +---------------------+-----------------------+
```

### IWM Polling Protocol

```
Write byte to IWM:
  1. BIT L6CLR        ; read IWM status register
  2. BPL (loop)       ; if bit 7 = 0, buffer not ready (keep polling)
  3. STA L6SET        ; bit 7 = 1: write the byte to output shift register

Underrun detection:
  1. BIT L6CLR        ; read status
  2. BVS (loop)       ; bit 6 = 1: FIFO still has data (keep waiting)
                      ; bit 6 = 0: underrun = all bytes flushed to disk
```

---

## MFM Write Sequence

### ISM FIFO Architecture

The ISM (SWIM in ISM mode) has a 2-byte FIFO buffer for write operations:

```
  IsmHndShR bit 7: 0 = FIFO full (wait), 1 = room for 1+ bytes
  IsmHndShR bit 6: 0 = 2 empty slots, 1 = less than 2 empty
  IsmHndShR bit 5: 1 = underrun error occurred
```

### MFM Write Timing Diagram

```
  |<- Splice Gap (22 bytes @1MHz timing) ->|
  | SpliceCnt(16) * 17 slow cycles = 272us |
  |                                         |
  +--- Preload FIFO with 2x $00 -----------+

  |<---- Sync (12 bytes $00) ---->|<- Marks (3x $A1) ->|<- DAM ->|
  | (2 preloaded + 10 written)    | via IsmMarkW       | $FB via |
  | PLL lock-on pattern           | (missing clock!)   | IsmDataW|
  +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+

  |<------------- 512 bytes user data ----------------->|
  | LDA [cmdbuffl],Y -> STA IsmDataW (raw, no nibblize) |
  | ISM handles MFM encoding in hardware                |
  +-----------------------------------------------------+

  |<- CRC (2 bytes) ->|<- Gap (4x $4E) ->|<- Drain FIFO ->|
  | STZ IsmCRCW       | gapByte to DataW  | BVC wait       |
  | (auto-generated!) |                   | (2 empty)      |
  +-------------------+-------------------+----------------+

  |<-- Stop Write -->|
  | $18 -> IsmMode0W |
  | (clr WRITE+ACT)  |
  +-----------------+
```

### Splice Point Timing

The gap between reading the address field (mfmRdAddr) and writing the data field must be precisely positioned. The splice timing loop runs at 1 MHz for accuracy:

```
Switch to 1 MHz:
  LDA cyareg ; save fast/slow state
  AND #$7F   ; clear bit 7 = slow mode
  STA cyareg

Timing loop (17 slow cycles per iteration):
  @20: LDA IsmHndShR    ; 4 cycles (timing padding only)
       LDA IsmHndShR    ; 4 cycles
       LDA IsmHndShR    ; 4 cycles
       DEY              ; 2 cycles
       BNE @20          ; 3 cycles = 17 total

Total: 16 iterations * 17us = 272us
Plus overhead: ~90us measured from loop end to first bit on disk
```

### Mark Bytes (Missing Clock)

MFM address marks use a deliberate clock violation that cannot occur in normal data:

```
Normal $A1 in MFM:    1|0|1|0|0|0|0|1  (with clock bits between)
Mark $A1 (IsmMarkW):  Same data bits but one clock pulse is suppressed

The missing clock is impossible in valid MFM encoding, making it
an unambiguous synchronization marker. Three consecutive $A1 marks
establish byte boundary alignment.
```

---

## MergeIt: Buffer Recombination

### Purpose

After a GCR read decodes disk nibbles into the triple buffers, MergeIt recombines them into the caller's contiguous buffer.

### Merge Diagram

```
Source (ascending index, X = 1..175):
  buf1[1], buf2[1], buf3[1], buf1[2], buf2[2], buf3[2], ...

Destination (descending index, Y = 511..0 or 523..0):
  [cmdbuffl][511] = buf1[1]
  [cmdbuffl][510] = buf2[1]
  [cmdbuffl][509] = buf3[1]
  [cmdbuffl][508] = buf1[2]
  ...
  [cmdbuffl][0]   = buf3[170]

For 524-byte Mac blocks:
  Same pattern but Y starts at 523 (12 extra tag bytes)
```

### Processor Mode Switching

MergeIt uses 65816 native mode with 16-bit index registers for the copy loop (Y must reach 523 for Mac blocks), then restores the original processor state:

```
Entry:    PHP / XCE / PHP         ; save emulation mode state
Setup:    CLC / XCE               ; enter native mode
          REP #$10 / SEP #$20    ; 16-bit index, 8-bit accumulator
Loop:     ... copy loop ...
Exit:     PLA / XBA / PLA        ; retrieve saved Y from stack
          PLP / XCE / PLP        ; restore original mode
Return:   X = low byte count, Y = high byte count
```

---

## RawRead: Diagnostic Disk Capture

### Command Modes

| Mode | Sector Byte | Description |
|------|-------------|-------------|
| PatrnRawRd | = 0 | Search for arbitrary byte pattern, then read N nibbles |
| SectRawRd | = 1..N | Find specific sector's address mark, then read N nibbles |

### Control List Format

```
Offset  Size  Field
------  ----  -----
0       1     List size (8..18 bytes)
1       1     Reserved
2       1     Track (bits 7-1 = cylinder, bit 0 = side)
3       1     Reserved
4       1     Sector (0 = pattern mode, 1+ = sector mode)
5       1     Reserved
6-7     2     Read count (number of raw nibbles to capture)
8       1     Pattern length (PatrnRawRd only)
9       1     Reserved
10+     0-8   Pattern bytes (PatrnRawRd only)
```

### PatrnRawRd Flow

```
1. Extract pattern length and read count from control list
2. Set up 2000-iteration timeout (~64ms, ~1 disk revolution)
3. Search loop:
   a. Poll IWM for next disk byte (L6CLR bit 7)
   b. Compare against pattern[Y]
   c. If match: advance Y; if all matched, begin capture
   d. If mismatch: reset Y to pattern start
   e. If timeout: return ADRERROR
4. Capture loop (16-bit index mode):
   a. Poll IWM, store byte at [cmdbuffl]+Y
   b. Decrement count; loop until zero
```

### SectRawRd Flow

```
1. Compute adjusted read count (count - 5 for mark/cyl/sect bytes)
2. Search for address mark sequence (D5 AA 96):
   a. Poll IWM, compare against adrmarks table
   b. On full match: read cylinder nibble, decode sector nibble
   c. Compare sector with requested (1-based)
   d. If match: begin raw capture
   e. If mismatch: retry up to adrsret times
3. Raw capture: same as PatrnRawRd bulk copy loop
4. Reconstruct D5/AA/96 bytes at buffer[0..2] for complete image
```

---

## Key Data Structures

| Structure | Location | Purpose |
|-----------|----------|---------|
| buf1 | $E10C00 | Nibble buffer: byte A of each group |
| buf2 | $E10D00 | Nibble buffer: byte B of each group |
| buf3 | $E10E00 | Nibble buffer: byte C of each group |
| csuma/b/c | Zero page | Rolling 3-byte checksum accumulators |
| wcsum | Zero page | Fourth checksum byte (packed top bits) |
| Cbyte1/2/3 | Zero page | Primed write bytes for timing-critical loop |
| datamarks | Bank $E1 | GCR data field prologue/epilogue bytes |
| bsmarks | Bank $E1 | Bitslip detection marks ($DE, $AA) |
| nibtab | ROM | 64-entry 6-bit to disk-byte translation table |
| dnibtab | ROM | 256-entry disk-byte to 6-bit decode table |

---

## Routine Reference

| Routine | Lines | Purpose | Inputs | Outputs |
|---------|-------|---------|--------|---------|
| WritePrep | 63-295 | Split data + compute checksum | [cmdbuffl]=data ptr, X=group count, Y=offset | Cbyte1/2/3 primed, B accum=extra bits |
| WriteData | 319-323 | Dispatch GCR vs MFM write | MFMflag | Jumps to appropriate handler |
| WriteData~GCR | 361-619 | Write one GCR data field | buf1/2/3 filled, sectfnd=sector | Carry=0 success |
| mfmWriteData | 652-879 | Write one MFM data field | [cmdbuffl]=data, ISM configured | Carry=0 success, BRK on underrun |
| MergeIt | 909-1029 | Recombine triple buffers | buf1/2/3 filled, mac_flag | X=count_lo, Y=count_hi |
| RawRead | 1080-1183 | Extended raw read command | cmdadrs=control list, cmdbuffl=output | statbyte=0 success |
| PatrnRawRd | 1208-1325 | Pattern-match raw read | Control list parsed | Carry clear=ok, set=timeout |
| SectRawRd | 1354-1512 | Sector-match raw read | Control list parsed | Carry clear=ok, set=not found |

---

## Cross-References

| File | Relationship |
|------|--------------|
| `read.aii` | ReadData uses same buf1/2/3 layout; MergeIt reconstructs after read |
| `subroutines.aii` | SensnChk, MotorOn, Seek, WaitRdyTO called by RawRead |
| `subroutines.aii` | REGS_SETUP configures CYA, DISKREG before any write |
| `subroutines.aii` | EnableISM/SelectISM/DisableISM manage ISM mode for MFM writes |
| `format.aii` | Format track uses similar IWM/ISM write sequences for entire tracks |
| `equates.aii` | Defines buf1/buf2/buf3 addresses, nibtab, IWM/ISM register locations |