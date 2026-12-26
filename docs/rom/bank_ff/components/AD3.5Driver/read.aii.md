# read.aii -- AD3.5 Driver GCR and MFM Read Routines

| Property | Value |
|----------|-------|
| Component | read.aii -- AD3.5 Driver GCR and MFM Read Routines |
| Location | Bank $FF |
| Address Range | $FF3400 - $FF55FF |
| Size | 8,704 bytes |


## Purpose

This file implements all sector read operations for the Apple IIgs 3.5" floppy disk
driver, supporting both GCR (Group Coded Recording, 400K/800K) and MFM (Modified
Frequency Modulation, 720K/1440K) disk formats. It contains:

- Extra bits shift tables (ASHIFT, BSHIFT, CSHIFT) for GCR decoding
- GCR address field reader (RdAddr_GCR)
- GCR data field reader (ReadData_GCR) with buffered path
- DirectRead optimization (reads directly to user buffer)
- MFM address field reader (mfmRdAddr)
- MFM data field reader (mfmReadData)

All read routines are timing-critical: the 65816 CPU at 2.8 MHz must keep pace
with data arriving from the disk at fixed intervals. A single missed byte means
the entire sector must be re-read on the next disk rotation.

---

## GCR Encoding Scheme

### The 6-and-2 Problem

The 3.5" GCR format must encode arbitrary 8-bit bytes onto magnetic media, but the
analog read channel requires frequent flux transitions (1-bits) to maintain clock
synchronization. The solution splits each byte into a 6-bit "base" and 2-bit "extra"
component:

```
Original Data:  3 bytes (A, B, C) = 24 bits
                AAAAAAAABBBBBBBBCCCCCCCC

Split:          6-bit bases:    aaaaaa, bbbbbb, cccccc  (18 bits)
                2-bit extras:   AA, BB, CC              (6 bits)

Pack extras:    One nibble:     00AABBCC                (6 bits)

GCR encode:     Each 6-bit value -> one 7-bit disk byte (via NIBTAB)

Result:         4 disk nibbles per 3 data bytes (25% overhead)
```

### Sector Data Layout

A complete GCR data field contains 525 source bytes packed into 700 disk nibbles
(175 groups of 4):

```
+--------+--------+--------+--------+--------+-----+--------+--------+
|  D5    |  AA    |  AD    | sector | grp 1  | ... | grp175 |checksum|
| (mark) | (mark) | (mark) | (mark) |4 nibbles|    |4 nibbles|4 nibs |
+--------+--------+--------+--------+--------+-----+--------+--------+
                                                              |
                                                     +--------+--------+
                                                     |  DE    |  AA    |
                                                     |(bslip1)|(bslip2)|
                                                     +--------+--------+

Each group of 4 nibbles:
  [extra] [A] [B] [C]
    |      |   |   |
    |      |   |   +-- 6-bit base of byte C
    |      |   +------ 6-bit base of byte B
    |      +---------- 6-bit base of byte A
    +----------------- top 2 bits of A, B, and C packed

Total source bytes: 175 * 3 = 525
  Breakdown: 1 sector mark + 12 tag bytes + 512 data bytes = 525
```

### Buffer Mapping After Read

```
BUF1[1..175]:   175 "A" bytes (first of each triple)
BUF2[1..175]:   175 "B" bytes (second of each triple)
BUF3[2..176]:   175 "C" bytes (third of each triple)

After MergeIt reassembles:
  Byte 0:   tag[0]  = BUF1[1]     (sector mark is discarded)
  Byte 1:   tag[1]  = BUF2[1]
  Byte 2:   tag[2]  = BUF3[2]
  ...
  Byte 12:  data[0] = BUF1[5]
  ...
  Byte 523: data[511] = BUF3[176]
```

---

## Shift Table Explanation (ASHIFT / BSHIFT / CSHIFT)

These three 64-entry lookup tables decode the packed extra-bits nibble. Each table
extracts one 2-bit pair and pre-shifts it to bits [7:6], ready to be OR'd with the
6-bit base value to reconstruct the full 8-bit data byte.

### Extra Nibble Bit Layout

```
Extra nibble (6 bits, decoded from disk): 00AABBCC
                                            ||||||
                                            ||||++-- C's top 2 bits
                                            ||++---- B's top 2 bits
                                            ++------ A's top 2 bits
```

### ASHIFT: Extract bits [5:4], shift to [7:6]

```
Index (decimal) | Bits [5:4] | Output
0-15            | 00         | 0   ($00)
16-31           | 01         | 64  ($40)
32-47           | 10         | 128 ($80)
48-63           | 11         | 192 ($C0)

Pattern: changes every 16 entries
```

### BSHIFT: Extract bits [3:2], shift to [7:6]

```
Index (decimal) | Bits [3:2] | Output
0-3, 16-19, 32-35, 48-51   | 00 | 0   ($00)
4-7, 20-23, 36-39, 52-55   | 01 | 64  ($40)
8-11, 24-27, 40-43, 56-59  | 10 | 128 ($80)
12-15, 28-31, 44-47, 60-63 | 11 | 192 ($C0)

Pattern: changes every 4 entries, repeats every 16
```

### CSHIFT: Extract bits [1:0], shift to [7:6]

```
Index (decimal) | Bits [1:0] | Output
0, 4, 8, 12, ...           | 00 | 0   ($00)
1, 5, 9, 13, ...           | 01 | 64  ($40)
2, 6, 10, 14, ...          | 10 | 128 ($80)
3, 7, 11, 15, ...          | 11 | 192 ($C0)

Pattern: changes every single entry, repeats every 4
```

### Reconstruction Example

```
Extra nibble decoded value: 45 (binary: 101101)
  ASHIFT[45] = 128 (bits[5:4]=10, shifted to $80)
  BSHIFT[45] = 192 (bits[3:2]=11, shifted to $C0)
  CSHIFT[45] = 64  (bits[1:0]=01, shifted to $40)

Byte A: dnibtab[disk_byte] = $2A (6-bit base: 00101010)
        OR ASHIFT[45]      = $80
        Result             = $AA (10101010)

Byte B: dnibtab[disk_byte] = $0F (6-bit base: 00001111)
        OR BSHIFT[45]      = $C0
        Result             = $CF (11001111)

Byte C: dnibtab[disk_byte] = $35 (6-bit base: 00110101)
        OR CSHIFT[45]      = $40
        Result             = $75 (01110101)
```

---

## Address Field Format (GCR)

```
        +----+----+----+------+------+------+------+------+----+----+
On disk:| D5 | AA | 96 | csum | fmt  | side | sect | trk  | DE | AA |
        +----+----+----+------+------+------+------+------+----+----+
        |<-- marks -->|  |<-------- 5 info nibbles ------->|<-bslip>|
                         |                                 |
                         |  All GCR-encoded (8->6 bit via  |
                         |  DNIBTAB during read)           |

Field byte meanings:
  D5 AA 96:  Self-sync address prologue (unique, cannot occur in data)
  csum:      XOR of (fmt, side, sect, trk) -- verifies integrity
  fmt:       Format byte (bit 5 = double-sided flag)
  side:      Side byte (bit 5 = side 1, bit 0 = cylinder MSB)
  sect:      Sector number within track (0-based)
  trk:       Cylinder number, lower 6 bits (bits [5:0])
  DE AA:     Bitslip epilogue (detects byte misalignment)

Storage in sectinfo[] (reverse order):
  sectinfo[4] = csum   (first byte read)
  sectinfo[3] = fmt    (= fmtfnd)
  sectinfo[2] = side   (= sidefnd)
  sectinfo[1] = sect   (= sectfnd)
  sectinfo[0] = trk    (= trkfnd)
```

### Checksum Verification

```
Running XOR:
  csum_calc = 0
  csum_calc ^= decoded_csum
  csum_calc ^= decoded_fmt
  csum_calc ^= decoded_side
  csum_calc ^= decoded_sect
  csum_calc ^= decoded_trk

  If field is valid: csum_calc == 0
  (because csum was chosen during format to make XOR of all 5 == 0)
```

---

## Data Field Format (GCR)

```
+----+----+----+------+-----------+--- ... ---+-----------+----+----+
| D5 | AA | AD | sect | group 1   |           | group 175 | DE | AA |
+----+----+----+------+-----------+--- ... ---+-----------+----+----+
|<-- marks -->| |mark| |<-- 700 data nibbles -->|<-4 csum->|<-bslip>|
                                                  nibbles

Each data group (4 nibbles):
  +-------+-------+-------+-------+
  | extra | nib_A | nib_B | nib_C |
  +-------+-------+-------+-------+

Checksum group (final 4 nibbles):
  +-------+--------+--------+--------+
  | extra | csum_C | csum_B | csum_A |
  +-------+--------+--------+--------+
```

---

## Read Timing Analysis

At 2.8 MHz, one CPU cycle = 357 ns. Bytes arrive from the GCR disk approximately
every 32 us (varies by speed zone). This gives ~90 available CPU cycles between
consecutive byte arrivals.

### Cycles Per Nibble Group (Normal ReadData_GCR)

```
Operation                          Cycles (typical)
---------                          ------
RDE: Read byte C
  LDX l6clr / BPL (poll)          6-11 (hardware sync)
  LDA dnibtab,x                   4
  LDX exindex                     3
  ORA cshift,x                    5
  EOR csumb                       3
  STA buf3+1,y                    6-9
  ADC csumc / STA csumc           6
                                   ----
  Subtotal:                        33-41

RDB: Read extra nibble
  LDX l6clr / BPL (poll)          6-11
  LDA dnibtab,x                   4
  STA exindex                     3
  ASL csumc                       5
  BCC / INC csumc                 3-8
                                   ----
  Subtotal:                        21-31

RDC: Read byte A
  LDX l6clr / BPL (poll)          6-11
  LDA dnibtab,x                   4
  LDX exindex                     3
  ORA ashift,x                    5
  EOR csumc                       3
  STA buf1,y                      6-9
  ADC csuma                       3
                                   ----
  Subtotal:                        30-38

RDD: Read byte B
  LDX l6clr / BPL (poll)          6-11
  STA csuma                       2
  LDA dnibtab,x                   5
  LDX exindex                     3
  ORA bshift,x                    5
  EOR csuma                       3
  STA buf2,y                      6-9
  ADC csumb / STA csumb           6
  DEY / BNE                       5
                                   ----
  Subtotal:                        41-49

Total per group (4 nibbles):       ~125-159 cycles
Available (4 * ~90):               ~360 cycles
Margin:                            ~200+ cycles (comfortable)
```

The margin is large because the IWM buffers one byte and the BPL polling loop
absorbs the difference between actual byte arrival and processing completion.

---

## DirectRead Optimization

### When Used

DirectRead bypasses the intermediate BUF1/BUF2/BUF3 buffers, writing decoded
data directly to the user's buffer via long indirect addressing `STA [cmdbuffl],Y`.
This eliminates the post-read `MergeIt` copy step.

### Requirements (from FastBufr)

1. Not a MacRead (524-byte) operation
2. Not MFM format (MFM has its own direct path)
3. Buffer not in banks $E0-$E1 (I/O / driver RAM)
4. Buffer does not span a bank boundary (high byte != $FF in banks >= 2)
5. Buffer pages not in shadowed memory (banks 0/1 shadow check)

### Page Boundary Handling

DirectRead processes 512 bytes as two 256-byte pages:

```
Phase 1: Tag field (12 bytes, 4 groups)
  - Checksummed but NOT stored to user buffer
  - Maintains csuma/csumb/csumc running values

Phase 2: Page 1 (256 bytes to [cmdbuffl], Y = 0..255)
  - Loop: B, C, extra+A, increment Y
  - When Y wraps 255->0: fall through to crossover

Phase 3: Crossover
  - Read one "bridge" byte (B from the group spanning pages)
  - INC cmdbuffl+1 (advance to second page)
  - Store bridge byte at start of new page

Phase 4: Page 2 (256 bytes to [cmdbuffl+$100], Y = 0..255)
  - Loop: C, extra, A, B, increment Y
  - When Y wraps 255->0: fall through to checksum

Phase 5: Checksum + Bitslip verification
  - Same algorithm as normal ReadData
  - DEC cmdbuffl+1 on exit (restore original pointer)
```

### Code Alignment Requirement

The DirectRead inner loop must not have branch instructions that cross a code page
boundary (65816 incurs a 1-cycle penalty for page-crossing branches). The
`DR~ADRS` calculation inserts padding bytes ($FF) before DirectRead to ensure the
crossover code between page 1 and page 2 loops falls exactly on a page boundary:

```
DR~ADRS  = current ROM offset (within bank)
DR~ADRSL = low byte of DR~ADRS
Padding  = ((next_page * 256) + 24) - DR~ADRS bytes of $FF

This pushes the crossover instructions to straddle the page boundary,
ensuring BOTH the page 1 BNE and page 2 BNE target addresses are on
the same code page as their branch instruction.
```

---

## Checksum Algorithm (Rolling XOR Chain with Rotate)

The GCR data field uses a 3-byte rolling checksum (csuma, csumb, csumc) that
provides both error detection and a simple cipher (making raw nibble values
position-dependent):

```
For each group of 3 bytes (A, B, C):

  1. csumc = ROL(csumc)           ; rotate left through carry
     Implementation: ASL csumc; BCC +2; INC csumc

  2. decoded_A = (dnibtab[disk] OR ASHIFT[extra]) XOR csumc
     csuma = csuma + decoded_A + carry

  3. decoded_B = (dnibtab[disk] OR BSHIFT[extra]) XOR csuma
     csumb = csumb + decoded_B + carry

  4. decoded_C = (dnibtab[disk] OR CSHIFT[extra]) XOR csumb
     csumc = csumc + decoded_C + carry

After all 175 groups, the final values of csuma/csumb/csumc are compared
against 3 checksum bytes stored on disk (also encoded as an extra+3 nibbles
group). Match = valid data.
```

### DirectRead Checksum Variant

The DirectRead and tag-field code use a slightly different rotation:

```
  ADC csumc     ; add previous carry + current csumc
  CMP #$80      ; set carry = bit 7 of result
  ROL a         ; rotate: bit 7 -> carry -> bit 0
  STA csumc     ; store rotated value
```

This achieves the same logical left-rotation but uses the carry flag differently
due to register pressure constraints in the tighter loop.

---

## MFM Address Field Format

MFM uses IBM System 34 compatible encoding, completely different from Apple GCR:

```
+--------+--------+--------+--------+--------+------+------+------+------+--------+--------+
|  $00   |  $00   |  ...   |  $A1*  |  $A1*  |  $A1*|  $FE | cyl  | head | sect   | size   |
| x 12   | (sync) |        | (mark) | (mark) |(mark)| (ID) |      |      |        |        |
+--------+--------+--------+--------+--------+------+------+------+------+--------+--------+
|<------- gap/sync -------->|<- address mark ------->|<---- 4 data bytes ---->|
                                                                              |
                                                                     +--------+--------+
                                                                     | CRC hi | CRC lo |
                                                                     +--------+--------+

* $A1 mark bytes have a deliberately missing clock transition in their
  MFM encoding, making them distinguishable from regular $A1 data bytes.
  The ISM hardware detects this automatically.

Field bytes:
  $FE:    ID Address Mark (distinguishes from data mark $FB)
  cyl:    Cylinder number (0-79)
  head:   Head/side (0 or 1)
  sect:   Sector number (1-based, 1-18 for 1.44MB HD)
  size:   Sector size code (2 = 512 bytes)
  CRC:    CRC-16/CCITT computed by ISM hardware
```

---

## MFM Data Field Format

```
+--------+--------+--------+--------+--------+------+------+----------+--------+--------+
|  $4E   |  $00   |  ...   |  $A1*  |  $A1*  |  $A1*|  $FB | 512 bytes| CRC hi | CRC lo |
| x 22   | x 12   |        | (mark) | (mark) |(mark)|(data)|  (data)  |        |        |
+--------+--------+--------+--------+--------+------+------+----------+--------+--------+
|<------ inter-field gap --------->|<- data mark -------->|            |
                                                                       |
                                                          CRC covers marks + data

Field bytes:
  $4E x 22: Gap 2 (inter-field gap between address and data fields)
  $00 x 12: Sync field (PLL resync)
  $A1* x 3: Mark bytes (missing clock, hardware-detected)
  $FB:      Data Address Mark ($FB = normal, $F8 = deleted)
  512 bytes: Raw sector data (no nibblization, no tags)
  CRC:      CRC-16/CCITT (hardware computed, covers $A1 marks through data)
```

### MFM Read Timing

At 500 Kbit/s (HD mode), one byte arrives every 16 us (2 us per bit, 8 bits):

```
At 2.8 MHz: 16 us = ~45 CPU cycles per byte

Inner loop (mfmReadData @40):
  BIT IsmHndShR:        6 cycles (9 max with sync)
  BPL *-3:              3 cycles (taken) or 2 (fall through)
  INY:                  2 cycles
  LDA IsmDataR:         6 cycles
  STA [cmdbuffl],Y:     6 cycles (fast RAM)
  CPY #511:             3 cycles
  BCC @40:              3 cycles (taken)
  ---------------------------------
  Total:                29-33 cycles (of 45 available)
  Margin:               12-16 cycles

The ISM also provides double-buffering, giving an extra 16 us of
slack if one iteration is slow.
```

---

## GCR vs MFM Comparison

| Feature | GCR (400K/800K) | MFM (720K/1440K) |
|---------|-----------------|-------------------|
| Controller | IWM | ISM (SWIM) |
| Encoding | 6-and-2 nibblization | Raw bytes, clock/data separation |
| Bit rate | Variable (speed zones) | Fixed 500 Kbit/s (HD) |
| Byte rate | ~31 us (inner tracks) | 16 us |
| Sectors/track | 8-12 (varies by zone) | 18 (fixed) |
| Sector size | 512 + 12 tag bytes | 512 bytes only |
| Sync method | Self-sync bytes ($FF 10-bit) | $00 bytes + missing-clock marks |
| Address marks | D5 AA 96 (data patterns) | $A1 (missing clock, hw detect) |
| Data marks | D5 AA AD | $A1 $A1 $A1 $FB |
| Checksum | Software XOR chain (3 bytes) | Hardware CRC-16 |
| Error detect | XOR + bitslip check | CRC-16 + underrun bit |
| Nibble tables | DNIBTAB/NIBTAB required | Not needed (raw bytes) |
| Tag bytes | 12 bytes per sector | None |
| Index mark | None used | $C2 $C2 $C2 $FC (skipped) |
| Sides | 1 or 2 | Always 2 |

---

## MFM Mark Pattern Tables

Stored in reverse order (X counts down from 2 to 0):

```
mfmIndexMarks:  $FC, $C2, $C2      Track start: C2 C2 C2 FC
mfmAddrMarks:   $FE, $A1, $A1      Sector ID:   A1 A1 A1 FE
mfmDataMarks:   $FB, $A1, $A1, $A1 Sector data: A1 A1 A1 FB
```

---

## Key Routines

| Routine | Entry Conditions | Outputs | Notes |
|---------|-----------------|---------|-------|
| `RdAddr` | MFMflag set/clear, drive ready | sectinfo[0..4], C=err | Dispatches to GCR or MFM |
| `RdAddr_GCR` | IWM in read mode | trkfnd, sectfnd, sidefnd, fmtfnd | XOR checksum + bitslip |
| `ReadData` | Address field just read | BUF1/2/3 filled (or user buf) | Dispatches to GCR or MFM |
| `ReadData_GCR` | DRswtch checked | BUF1/2/3 or direct to user | 175-group decode loop |
| `DirectRead` | Buffer in fast RAM | 512 bytes in user buffer | Two-page, aligned loop |
| `mfmRdAddr` | ISM selected, drive ready | trkfnd, sectfnd, sidefnd | CRC-16 hw check |
| `mfmReadData` | ISM selected, marks found | 512 bytes in user buffer | 16-bit Y index, ISM FIFO |
| `rdmode` | side variable set | IWM in read mode | Selects head 0 or 1 |

### Error Codes Returned in error2

| Constant | Meaning | Source |
|----------|---------|--------|
| `adrerror` | Address field error (checksum/bitslip/timeout) | RdAddr_GCR, mfmRdAddr |
| `dcserror` | Data checksum error | ReadData_GCR, DirectRead, mfmReadData |
| `dbserror` | Data bitslip error | ReadData_GCR, DirectRead |

---

## Cross-References

| File | Relationship |
|------|-------------|
| `mainline.aii` | READBLK calls RdAddr + ReadData; FastBufr sets DRswtch |
| `write.aii` | WriteData_GCR uses same buffer/checksum format |
| `subroutines.aii` | WaitRdyTO, SelectISM, DeSelectISM, SelectIWM, ReadBit, EnableISM |
| `equates.aii` | Hardware registers (IWM/ISM), buffer addresses, error codes, timing constants |
| `AD35driver.aii` | Master include; defines Rel~Org, Bnk~Org for alignment calculations |

---

## Bit-Cell Timing Diagrams

### GCR Bit-Cell Timing

GCR encoding uses a variable data rate depending on the track zone. The bit-cell
period varies from ~2µs on outer tracks to ~1.3µs on inner tracks.

```
        Bit Cell      Bit Cell
     |<-- ~2µs -->|<-- ~2µs -->|

     │   ┌───┐   │   │         │  "1" bit: flux transition
     │   │   │   │   │         │  "0" bit: no transition
   ──┴───┘   └───┴───┴─────────┴──
       ↑               ↑
    1-bit          0-bits (max 2 consecutive)

Self-sync byte ($FF as 10-bit pattern):
  Disk:    1111111100 (FF with extra 00)
  Flux:    ▄▄▄▄▄▄▄▄░░ (8 transitions + 2 zeros)
           ↑
        This creates unique clock sync pattern

7-bit disk bytes: bit 7 always 1 (forced by OR $80)
  Ensures max 3 consecutive 0-bits between any two 1-bits
  Critical for clock recovery (PLL lock)

Zone Speed Table:
  Zone 0 (tracks 0-15):   394 RPM, ~2.0µs/bit,  ~31µs/byte
  Zone 1 (tracks 16-31):  429 RPM, ~1.8µs/bit,  ~28µs/byte
  Zone 2 (tracks 32-47):  472 RPM, ~1.6µs/bit,  ~26µs/byte
  Zone 3 (tracks 48-63):  525 RPM, ~1.5µs/bit,  ~24µs/byte
  Zone 4 (tracks 64-79):  590 RPM, ~1.3µs/bit,  ~21µs/byte
```

### MFM Bit-Cell Timing

MFM uses a fixed 500 Kbit/s data rate (HD) or 250 Kbit/s (DD).

```
      Data Bit Cell (2µs @ 500 Kbit/s)
     |<────────────────────>|
     |    Clock    Data     |
     |   Window   Window    |
     |<─ 1µs ─>|<─ 1µs ─>|

     │    C    │    D    │    "1" data bit: transition in D window
     │         │  ┌───┐  │    "0" data bit: no transition in D
   ──┴─────────┴──┘   └──┴──
                   ↑
              1-bit transition

     │    C    │    D    │    "0" after "0": clock pulse added
     │  ┌───┐  │         │    to prevent >3µs gap
   ──┴──┘   └──┴─────────┴──
        ↑
   Clock transition (only if previous bit was 0)

Missing Clock Mark ($A1):
  Normal A1:   10100001 → MFM: 01001010.01010001
  Special A1:  Same data, but clock pulse at bit 4 is MISSING
               01001010.01000001  (HW detects this)
               ↑ missing clock violates MFM rules
               Used for address/data marks; cannot occur in data

ISM FIFO Timing:
  ISM has 2-byte FIFO buffer for read
  CPU has 16µs to read each byte (at 500 Kbit/s)
  At 2.8 MHz: 16µs = 45 cycles
  Read loop must complete in <45 cycles to avoid underrun
```

### CPU Timing Budget

```
GCR Read (Zone 0, ~31µs per byte):
  At 2.8 MHz: 31µs = ~87 cycles available
  Typical inner loop:
    LDA L6CLR     ; 4 cyc - poll IWM
    BPL poll      ; 3 cyc - wait for bit 7
    AND #$7F      ; 2 cyc - strip sync bit
    TAY           ; 2 cyc - index to DNIBTAB
    LDA DNIBTAB,Y ; 4 cyc - decode nibble
    STA (ptr),Y   ; 6 cyc - store to buffer
    DEX           ; 2 cyc - count
    BNE loop      ; 3 cyc - next byte
                  ───────
                  26 cycles minimum
                  (61 cycles margin)

MFM Read (500 Kbit/s, 16µs per byte):
  At 2.8 MHz: 16µs = ~45 cycles available
  ISM handles encoding; just read bytes:
    LDA ISM_DATA  ; 4 cyc - read from ISM
    STA (ptr),Y   ; 6 cyc - store to buffer
    INY           ; 2 cyc - count
    BNE loop      ; 3 cyc - next byte
                  ───────
                  15 cycles minimum
                  (30 cycles margin, used for 16-bit index)
```