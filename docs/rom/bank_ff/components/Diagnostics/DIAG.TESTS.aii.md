# DIAG.TESTS.aii -- Hardware Test Implementations for Apple IIGS Power-On Diagnostics

| Property | Value |
|----------|-------|
| Component | DIAG.TESTS.aii -- Hardware Test Implementations for Apple IIGS Power-On Diagnostics |
| Location | Bank $FF |
| Address Range | $FF6400 - $FF75FF |
| Size | 4,608 bytes |


## Purpose

This file contains the implementations of all eleven hardware tests executed by the Apple IIGS Power-On Self Test (POST) system. Each test exercises a distinct hardware subsystem -- from main RAM integrity to serial port functionality to interrupt controller operation. Together, they verify that the machine's core logic is functional before the operating system loads.

The tests are invoked by the sequencer (DIAG.ROM.SEQ) via a dispatch table, each entered with `JSL` in native 8-bit mode with the data bank register set to $00. Every test returns carry clear for pass or carry set for failure, with error details placed in `TST_STATUS` or `ErrCode1`/`ErrCode2`.

The file also contains the BANKTBL table (used by both MOVIRAM and RAM_ADDR) and shared subroutines like `GETVERSION`, `BANK_0`, and the clock chip interface routines.

## Test Summary Table

```
+------+----------------+---------+----------+-----------------------------------------------+
| Test | Label          | Author  | Date     | Verifies                                      |
+------+----------------+---------+----------+-----------------------------------------------+
|  1   | MOVIRAM        | R.Carr  | Sep 1985 | Main RAM data integrity (moving inversions)   |
|  2   | SER_TST        | J.R.    | Nov 1985 | Z8530 SCC register R/W and internal loopback  |
|  3   | SOFT_SW        | K.Grabe | Oct 1985 | Mega II soft switches and STATEREG coupling   |
|  4   | FPI_SPEED      | K.Grabe | Sep 1985 | CPU fast/slow clock speed ratio               |
|  5   | CUSTOM_IRQ     | J.R.    | Nov 1985 | Mega II and VGC interrupt generation          |
|  6   | ROM_CHECKSUM   | K.Grabe | Feb 1986 | 128KB ROM checksum across banks $FC-$FF       |
|  7   | CLOCK          | K.Grabe | Mar 1986 | Real-time clock register R/W                  |
|  8   | BAT_RAM        | K.Grabe | Mar 1986 | Battery-backed NVRAM integrity                |
|  9   | FDB            | K.Grabe | Feb 1986 | Keyboard microcontroller ROM checksum         |
| 10   | SHADOW_TST     | J.R.    | Mar 1986 | Text page shadow RAM and CYA POC bit          |
| 11   | RAM_ADDR       | R.Carr  | Mar 1986 | RAM address line uniqueness                   |
+------+----------------+---------+----------+-----------------------------------------------+
```

Additional contributors: BS Soh (April 1988) expanded MOVIRAM, SHADOW_TST, and RAM_ADDR for the Gyro (ROM 03) hardware revision with up to 1MB RAM, and R. Montagne (November 1986) rewrote RAM_ADDR to fix I/O shadowing access issues.

---

## 1. Moving Inversions RAM Test (MOVIRAM)

### Overview

The Moving Inversions test is a 16-bit adaptation of the classic Apple IIe RAM test from the early 1980s. It detects stuck-at faults (bits permanently 0 or 1), address faults (two addresses mapping to the same cell), and capacitive coupling between adjacent cells.

### Algorithm

The algorithm operates in three phases per data pattern, with a "modification stride" that creates a spatially varying pattern to detect coupling:

```
Phase 1: FILL with inverted data
  +---------+---------+---------+---------+---------+
  | ~data   | ~data   | ~data   | ~data   | ~data   |  ... entire range
  +---------+---------+---------+---------+---------+

Phase 2: ALTERNATING WRITE (stride = mod)
  Every (mod+1)th cell gets 'data', others keep '~data':
  +---------+---------+---------+---------+---------+
  | ~data   | ~data   | data    | ~data   | ~data   |  (mod=2 example)
  +---------+---------+---------+---------+---------+
              stride-->|

Phase 3: VERIFY (compare expected vs actual)
  Read each cell; if position is at stride boundary, expect 'data'
  Otherwise expect '~data'. Mismatch => error.

  Then mod is decremented and phases 2-3 repeat.
  When mod wraps to negative, 'data' is inverted ($00 -> $FF)
  and the entire outer loop repeats with the complementary pattern.
```

### Why Moving Inversions Catches Common Faults

```
Fault Type         | How Detected
-------------------+----------------------------------------------------
Stuck-at-0         | Writing $FF, reading back $00 at that bit position
Stuck-at-1         | Writing $00, reading back non-zero
Address fault      | Two different addresses alias to same cell; the
  (A-line short)   | alternating stride pattern means one address writes
                   | data while the alias still holds ~data. Verify
                   | catches the overwrite.
Cell coupling      | Adjacent cells affect each other under certain
  (bridging)       | patterns. The strided alternation of data/~data
                   | creates the worst-case electric field between
                   | neighboring cells in DRAM.
```

### Memory Ranges Tested

The test operates in two modes depending on hardware revision:

**Standard IIgs (ROM 01):**

Four banks are tested via BANKTBL: $00, $01, $E0, $E1.

For each bank, three regions are checked:
```
Region 1: $0400 - $BFFF   (Main RAM, avoids zero page and stack)
Region 2: $D000 - $DFFF   (Language card bank 1, selected via lcbank1)
Region 3: $D000 - $FFFF   (Language card bank 2, selected via lcbank2)
```

The zero page ($0000-$03FF) is tested separately by `DoZpageInd` using a bit-walking technique (single-bit march through all 8 positions) to avoid corrupting the test's own workspace.

**Gyro (ROM 03, version >= 6):**

After the four-bank test, the code queries the keyboard microcontroller version number. If version >= 6 (Gyro), it tests banks $01 through $0F (the expansion to 1MB):
```
ExpBank loop:
  Bank $01: $0000 - $FFFF  (entire 64K)
  Bank $02: $0000 - $FFFF
  ...
  Bank $0F: $0000 - $FFFF
```

The border color (`CLOCKCTL`) is incremented for each bank as a visual progress indicator.

### Bank Table (BANKTBL)

```
BANKTBL:  DC.B  $00, $01, $E0, $E1
```

These four banks represent the complete RAM complement of a 256K IIgs:
- `$00`: Main RAM bank (lower 64K)
- `$01`: Auxiliary RAM bank (upper 64K, used by 80-column/SHR)
- `$E0`: Mega II shadow RAM (hardware mirror of bank $00 writes)
- `$E1`: Mega II shadow RAM (hardware mirror of bank $01 writes)

Banks $E0/$E1 are tested independently because a shadow register fault could cause bank $00/$01 writes NOT to propagate, leaving $E0/$E1 with stale data.

### Indirect Long Addressing

The test uses the 65816's `[loc],y` addressing mode (indirect long indexed by Y) for all memory accesses. The 3-byte pointer at `loc` ($04-$06 in zero page) holds the bank number in `loc+2`, enabling cross-bank access without changing the data bank register.

### Error Reporting

On failure:
- `ErrCode1` = bank number where failure occurred
- `ErrCode2` = XOR of expected and actual values (identifies which bits failed)
- Carry set on return

---

## 2. Serial Port Test (SER_TST)

### Z8530 SCC Architecture

The Zilog Z8530 Serial Communications Controller provides two independent serial channels (A and B) used for the modem and printer ports on the Apple IIGS:

```
                        Z8530 SCC
            +---------------------------------+
            |                                 |
  SCCCmd  --|-->  Channel A   Channel B  <--|--> SCCCmd
  (ChAIndex) |   WR0-WR15   WR0-WR15       | (ChBIndex)
            |   RR0-RR15   RR0-RR15        |
            |       |           |           |
  SCCData --|-->  TxFIFO     TxFIFO    <--|--> SCCData
            |     RxFIFO     RxFIFO         |
            |       |           |           |
            |   +-Baud Gen-+ +-Baud Gen-+   |
            |   | (divider) | | (divider) |  |
            +---------------------------------+
                      |              |
                   TX/RX A        TX/RX B
```

Register access protocol: Write the register number to SCCCmd, then immediately read/write SCCCmd for register data.

### Test Structure

`SER_TST` runs three sub-tests in sequence:

1. **SCCRegRW** -- Register Read/Write test
2. **BaudIRQ** -- Baud rate generator interrupt (conditional, BAUD_SWITCH)
3. **IntLoop** -- Internal loopback data test

### Register R/W Test (SCCRegRW)

Tests four SCC write registers by writing all 256 byte values and reading them back:

```
Register | Mask | Purpose
---------|------|------------------------------------------
WR2      | $FF  | Interrupt vector (channel A only)
WR12     | $FF  | Baud rate time constant low byte
WR13     | $FF  | Baud rate time constant high byte
WR15     | $FA  | External/status interrupt control
```

WR15 uses mask $FA because bits 0 and 2 are not readable (they are strobe/status bits in the SCC design). Only bits 1, 3-7 are read/write.

WR2 is tested on channel A only (it is shared between channels in the Z8530 architecture; writing to channel B's WR2 has different semantics).

The test sequence for each register:
```
for data = 0 to 255:
    write register_number to SCCCmd[channel]    ; point to register
    write (data AND mask) to SCCCmd[channel]    ; write data
    write register_number to SCCCmd[channel]    ; point again for read
    read SCCCmd[channel]                        ; read back
    compare with (data AND mask)
    if mismatch: error code $01
```

### Internal Loopback Test (IntLoop)

Configures each channel for internal loopback (TX output internally connected to RX input) and sends all 256 byte values:

```
     +-------------------+
     |  SCC Channel      |
     |                   |
     |  TX Buffer ----+  |
     |                |  |
     |  Loopback  <---+  |
     |    Path            |
     |                |  |
     |  RX Buffer <---+  |
     |                   |
     +-------------------+
```

**Register Setup Table (TBL2):**

```
Register | Value | Function
---------|-------|--------------------------------------------------
WR9      | $00   | Disable all SCC interrupts (test uses polling)
WR4      | $4C   | x16 clock mode, 2 stop bits (async framing)
WR11     | $D0   | TX and RX clocked from baud rate generator
WR12     | $5E   | Time constant low byte (sets baud rate)
WR13     | $00   | Time constant high byte
WR14     | $13   | Loopback mode enabled, baud rate gen from PCLK
WR3      | $C1   | RX 8 bits/char, RX enabled
WR5      | $6A   | TX 8 bits/char, TX enabled, RTS asserted
```

The `$13` in WR14 is critical: bit 4 enables loopback mode, bit 1 selects PCLK as the baud generator source, and bit 0 enables the baud rate generator.

**Loopback test per byte:**
```
1. Wait for TX buffer empty (RR0 bit 2)     ; timeout => error $05
2. Write data byte to SCCData               ; transmit
3. Wait for "All Sent" (RR1 bit 0)          ; timeout => error $06
4. Wait for RX character available (RR0 bit 0) ; timeout => error $07
5. Read SCCData, compare with sent data     ; mismatch => error $08
6. Check RR1 bits 4-6 for framing/overrun/parity ; nonzero => error $09
7. Decrement data byte, repeat until wrap to 0
```

### Baud Rate Interrupt Test (BaudIRQ, conditional)

When `BAUD_SWITCH <> 0`, this test verifies the SCC can generate interrupts on baud rate generator zero-count. It configures very long time constants ($FFFF) and measures the time between two consecutive interrupts, comparing against expected values with a tolerance window. This test was excluded from production ROM due to space constraints.

---

## 3. Soft Switch Test (SOFT_SW)

### What Are Soft Switches?

Apple II-family soft switches are memory-mapped toggle registers. Reading or writing specific addresses changes the hardware state. Unlike normal memory, there is no data value involved -- the address itself IS the command:

```
Example:
  STA $C051    ; Turn on TEXT mode (TXTSET)
  STA $C050    ; Turn off TEXT mode (TXTCLR)
  LDA $C01A    ; Read TEXT mode status (bit 7 = current state)
```

Each soft switch typically has three addresses: SET (turn on), CLEAR (turn off), and READ (query current state). The read address returns bit 7 = current state.

### STATEREG ($C068)

The Mega II chip maintains a hardware register called STATEREG that mirrors the state of 8 soft switches. This provides an alternative way to read/set switch states via individual bits:

```
STATEREG ($C068):
+-----+-----+-----+-----+-----+-----+-----+-----+
| Bit7| Bit6| Bit5| Bit4| Bit3| Bit2| Bit1| Bit0|
+-----+-----+-----+-----+-----+-----+-----+-----+
|ALTZP|PAGE2|RAMRD|RAMWRT|LCBNK2|LCRAM|ROMBNK|CXROM|
+-----+-----+-----+-----+-----+-----+-----+-----+

Setting a STATEREG bit should set the corresponding soft switch.
Clearing a STATEREG bit should clear the corresponding soft switch.
```

### Table-Driven Approach (SOFT_TAB)

The test uses a table of 3-byte entries: (clear_addr, set_addr, read_addr):

```
SOFT_TAB:
  Entry 0:  SETINTC3ROM, SETSLOTC3ROM, RDC3ROM      ; No STATEREG bit
  Entry 1:  CLR80COL,    SET80COL,     RD80COL      ; No STATEREG bit
  Entry 2:  TXTCLR,      TXTSET,       RDTEXT       ; No STATEREG bit
  Entry 3:  MIXCLR,      MIXSET,       RDMIX        ; No STATEREG bit
  Entry 4:  LORES,       HIRES,        RDHIRES      ; No STATEREG bit
  Entry 5:  CLRALTCHAR,  SETALTCHAR,   ALTCHARSET   ; No STATEREG bit
  Entry 6:  CLR80VID,    SET80VID,     RD80VID      ; No STATEREG bit
  -------- STATEREG-coupled switches below (mask = $01, shifted left) --------
  Entry 7:  SETSTDZP,    SETALTZP,     RDALTZP      ; Bit 7 (ALTZP)
  Entry 8:  TXTPAGE1,    TXTPAGE2,     RDPAGE2      ; Bit 6 (PAGE2)
  Entry 9:  RDMAINRAM,   RDCARDRAM,    RDRAMRD      ; Bit 5 (RAMRD)
  Entry 10: WRMAINRAM,   WRCARDRAM,    RDRAMWRT     ; Bit 4 (RAMWRT)
  Entry 11: LCBANK1,     LCBANK2,      RDLCBNK2     ; Bit 3 (LCBNK2)
  Entry 12: ROMIN,       LCBANK1,      RDLCRAM      ; Bit 2 (LCRAM)
  Entry 13: NOT_SW,      ROMBANK                    ; Bit 1 (skip test)
  Entry 14: SETSLOTCXROM,SETINTCXROM,  RDCXROM      ; Bit 0 (CXROM)
```

Entry 13 (ROMBANK, bit 1) has `NOT_SW` as its clear address, signaling the test to skip it (ROMBANK is write-only and cannot be toggled through standard soft switch protocol).

### Test Algorithm Using TRB/TSB

For STATEREG-coupled switches, the 65816's TRB (Test and Reset Bits) and TSB (Test and Set Bits) instructions provide atomic test-and-modify:

```
Test flow for STATEREG-coupled soft switches:
  1. Set soft switch via STA $C0xx,X
  2. Read soft switch via ASL $C0xx,X  (shift bit 7 into carry)
  3. If carry clear => FAIL (switch did not set)
  4. TRB STATEREG  (test if STATEREG bit is set, then clear it)
     - If Z=1 (bit was NOT set) => FAIL (STATEREG not tracking)
  5. ASL read_switch  (should now read as cleared)
     - If carry set => FAIL (STATEREG clear did not propagate)
  6. TSB STATEREG  (test if STATEREG bit is clear, then set it)
     - If Z=1 (bit WAS set before) => FAIL
  7. ASL read_switch  (should now read as set again)
     - If carry clear => FAIL (STATEREG set did not propagate)
  8. Clear the soft switch via STA $C0xx,X
  9. Verify it reads as cleared
```

This verifies bidirectional coupling: soft switch -> STATEREG, and STATEREG -> soft switch.

### Special Case: Inverted Bits (STATE_INV)

Bit 2 (LCRAM) has inverted polarity in STATEREG relative to the soft switch sense. The code detects this with `BIT #%00001100` and branches to `STATE_INV` which uses TSB instead of TRB (complementary logic). In practice this path was not exercised on production Mega II chips (noted in the comments as "Not branched to on new production Mega //").

### Cleanup

On exit, `NORMSTATE` writes $0C to STATEREG to restore the default power-on state (language card bank 2 RAM, ROM visible).

---

## 4. FPI Speed Test (FPI_SPEED)

### How VERTCNT Provides a Fixed Time Reference

The Mega II video generator counts scan lines at a fixed rate determined by the 14.318 MHz master crystal (divided down to the NTSC horizontal rate of 15,734 Hz). The VERTCNT register ($C02E) increments once per scan line regardless of CPU speed:

```
  Master Crystal (14.318 MHz)
        |
        v
  +-----+-----+
  | Video      |
  | Counter    |-----> VERTCNT ($C02E)
  | Generator  |       increments every ~63.5 us
  +-----+-----+
        |
        v
  Horizontal/Vertical sync signals
```

Because VERTCNT is driven by the crystal oscillator, it serves as an absolute time reference against which CPU speed can be measured.

### The Loop-Counting Technique (FIND_SPEED)

```asm
FIND_SPEED:
    LDX #0                ; Zero the loop counter
    LDA >VERTCNT          ; Sample current scan line
LBL01:
    CMP >VERTCNT          ; Wait for it to change
    BEQ LBL01             ; (synchronize to line boundary)
    LDA >VERTCNT          ; Capture the new value
LBL02:
    INX                   ; Count iterations
    CMP >VERTCNT          ; Has VERTCNT changed again?
    BEQ LBL02             ; No: keep counting
    RTS                   ; X = loops per scan line
```

The number of INX iterations that fit in one scan-line period is proportional to CPU clock speed. The FPI (Fast Processor Interface) automatically slows the CPU to 1 MHz when accessing the $C0xx I/O page, so the VERTCNT reads themselves always take the same wall-clock time. The difference in X between fast and slow modes reflects only the INX-CMP-BEQ inner loop speed.

### Expected Values

```
Mode    | CYAREG bit 7 | Expected X  | Tolerance
--------+--------------+-------------+----------
Fast    |      1       | $19 or $1A  | +/- 1
Slow    |      0       | $0C or $0D  | +/- 1

FAST_LIM:  two acceptable values packed as hi/lo bytes
SLOW_LIM:  two acceptable values packed as hi/lo bytes
```

The two acceptable values per mode account for the +/- 1 scan-line jitter possible depending on where in the scan line the synchronization catches.

### Why Both Modes Are Tested

The test verifies:
1. **Fast mode works**: CYAREG bit 7 actually speeds up the FPI (otherwise stuck slow)
2. **Slow mode works**: Clearing CYAREG bit 7 actually slows down the FPI (otherwise stuck fast)
3. **Speed ratio is correct**: The fast/slow ratio should be approximately 2.8:1, confirming both clock domains and the FPI speed multiplexer function correctly

Error reporting:
- `TST_STATUS+1` = 1 if fast mode failed, 2 if slow mode failed
- `TST_STATUS+2` = actual X value measured

---

## 5. Interrupt Test (CUSTOM_IRQ)

### Architecture

The test verifies that three independent interrupt sources in the Apple IIGS can generate IRQs that reach the CPU:

```
  +------------------+           +------------------+
  |   Mega II        |           |    VGC           |
  |                  |           |                  |
  | INTEN/INTFLAG    |           | VGCINT/SCANINT   |
  | +-- VBL IRQ      |           | +-- 1-sec IRQ    |
  | +-- 1/4 sec IRQ  |           | +-- Scan-line IRQ|
  +--------+---------+           +--------+---------+
           |                              |
           v                              v
     +-----------+                 +-----------+
     | IRQ Line  |-------+---------| IRQ Line  |
     +-----------+       |         +-----------+
                         v
              +---------------------+
              |    65816 CPU        |
              |  (INTMGRV vector)   |
              +---------------------+
```

### Interrupt Vector Redirection Technique

Each sub-test saves the current interrupt manager vector (INTMGRV, a 3-byte long address at a fixed system location), installs its own handler, enables the specific interrupt source, waits for the interrupt to fire (with timeout), then restores the original vector:

```
Save:    LDA >INTMGRV+1,+2,+3  ->  IRQTemp1,2,3
Install: LDA #<Handler; STA >INTMGRV+1  (etc. for all 3 bytes)
Enable:  write to INTEN or VGCINT
Wait:    poll CusIRQCnt (incremented by handler) with timeout
Restore: copy IRQTemp1,2,3 back to INTMGRV
```

### Mega II VBL Interrupt Test

Vertical Blank occurs once per video frame (~60 Hz NTSC). The test:
1. Clears VBL interrupt flag (write to CLRVBLINT)
2. Enables VBL interrupt (bit 3 of INTEN)
3. Waits for CusIRQCnt to reach 1 (handler increments it)
4. Timeout: error code $01
5. Verifies INTFLAG bit 3 was set in the handler: error code $02 if not

### Mega II 1/4 Second Interrupt Test

After VBL passes:
1. Enables 1/4-second interrupt (bit 4 of INTEN)
2. Waits for CusIRQCnt to reach 2
3. Timeout: error code $03
4. Verifies INTFLAG bit 4: error code $04 if not

The handler (`MEGAIntHnd`) clears INTEN, reads INTFLAG into CusIRQsts, and increments CusIRQCnt, all as an atomic operation (interrupts disabled during handler via RTI restoring saved P).

### VGC 1-Second Interrupt Test

The Video Graphics Controller has its own interrupt system separate from the Mega II:
1. Disables all VGC interrupts (STZ VGCINT)
2. Clears scan-line IRQ flags (STZ SCANINT)
3. Enables 1-second interrupt (bit 2 of VGCINT = $04)
4. Waits up to ~4 seconds (CNT3 = $10 outer loops)
5. Timeout: error code $05
6. Checks VGCINT readback for bits 2, 6, 7 all set ($C4 mask): error code $06

The VGC handler (`VGCIntHnd`) reads VGCINT register into CusIRQsts, clears VGCINT, and increments CusIRQCnt.

### VGC Scan-Line Interrupt Test (conditional, VGC_SWITCH)

When `VGC_SWITCH <> 0`, the test also verifies per-scan-line interrupts:

```
For each scan line 0-255:
  1. Set IRQ bit (bit 6) in SCB at $019D00+line
  2. Enable scan-line interrupt (bit 1 of VGCINT)
  3. Wait for CusIRQCnt to match current line number
  4. Timeout: error code $07
  5. Verify VGCINT readback = $B2: error code $08 if not
  6. Handler clears the IRQ bit in the SCB entry
```

The Scan Control Byte (SCB) table at $019D00 has one byte per scan line in super hi-res mode. Bit 6 of each SCB enables an interrupt when the video reaches that line. This test was excluded from production ROM due to space and time constraints (256 iterations).

---

## 6. ROM Checksum Test (ROM_CHECKSUM)

### Preliminary RAM Test

Before computing the checksum, the code runs `DoZpageInd` (the bit-walking zero page test from MOVIRAM) on bank $00 to confirm that the RAM workspace needed for the 16-bit checksum accumulator is functional. If RAM fails here, the error is reported distinctly (TST_STATUS+3 = $01, meaning "can't do ROM test because bad RAM").

### 128KB Checksum Across Banks $FC-$FF

The Apple IIGS ROM occupies four 64K banks:

```
Bank $FC: 64K ROM   --+
Bank $FD: 64K ROM     |  Total = 256K (128K used, mirrored)
Bank $FE: 64K ROM     |
Bank $FF: 64K ROM   --+
                       |
                       v
              CAL_CHECKSUM: 16-bit ADC across all bytes
```

The checksum algorithm is a simple 16-bit running addition:
```asm
CAL_CHECKSUM:
    LDA #$0000          ; Initialize sum to zero
    CLC
CAL_CHECKSUM2:
    DEY                 ; Adjust to even byte boundary
N_NXT_CHK:
    ADC (CHK_BEG),Y    ; Add 16-bit word at current position
    DEY                 ;
    BEQ CHK_END         ; When Y reaches 0, add final word
    DEY                 ;
    BNE N_NXT_CHK       ; Continue
CHK_END:
    ADC (CHK_BEG),Y    ; Add bytes at address 0
    RTS
```

This sums all words in the bank in descending address order (Y counts down from $FFFF to $0000). The data bank register is set to each ROM bank in turn ($FC, $FD, $FE, $FF), and the partial sum carries forward between banks.

### Why Expected Value Is $1234

The ROM image is manufactured with specific padding bytes chosen so that the total 16-bit sum equals exactly $1234. This is an arbitrary but memorable sentinel. During ROM development, a post-processing tool adjusts unused ROM bytes (typically in a reserved area) to make the checksum come out to $1234.

When `CHECKSUM = 0` (debug builds), the checksum comparison is skipped with `BRA GOOD_ROM`, allowing developers to test with incomplete ROM images.

### Error Reporting

On failure:
- `TST_STATUS+1` = actual computed checksum (16-bit)
- Screen location `LINE1+$100` gets "RM" characters (visible if system halts before text output is available)

---

## 7. Clock Test (CLOCK)

### Clock Register Architecture

The Apple IIGS real-time clock stores time as a 32-bit binary value in four bytes (CLKWDATA for write, CLKRDATA for read). The clock chip interface is accessed through the toolbox calls TOWRITETIME and TOREADTIME.

### Bit-Walking Technique

The test walks a single '1' bit through all 32 positions of the clock register:

```
Iteration:  Pattern written (CLKWDATA):
    0       00000000 00000000 00000000 00000001
    1       00000000 00000000 00000000 00000010
    2       00000000 00000000 00000000 00000100
    ...
   15       00000000 00000000 10000000 00000000
   16       00000000 00000001 00000000 00000000
    ...
   31       10000000 00000000 00000000 00000000
```

This verifies that each bit position in the clock register can independently hold a 1 while all other bits hold 0. A stuck bit or address decode fault will cause a mismatch.

### Write-Read-Compare with Retry

```asm
NXT_CLK_BIT:
    JSR WR_RD_CMP_TIME    ; Write pattern, read back, compare
    BEQ CLK_CONT          ; Match? Continue
    ; Retry: the seconds counter may have incremented during write-read gap
    JSR WR_RD_CMP_TIME    ; Try again
    BNE CLK_ERR           ; Still mismatch? Real error.
```

The retry handles a race condition: the clock hardware may increment the seconds counter between the write and the readback, changing one bit. A single retry resolves this because the increment only happens once per second, and the test executes in microseconds.

### Time Save/Restore

The current time is saved before testing and restored afterward to avoid resetting the user's clock:

```
Before test:
    TOREADTIME -> CLKRDATA -> save to BRAM_WORK

After test:
    BRAM_WORK -> CLKWDATA -> TOWRITETIME
```

The data bank register is set to $E1 (where CLKRDATA/CLKWDATA reside) for the duration of the test.

---

## 8. Shadow Register Test (SHADOW_TST)

### What Shadow RAM Is

The Apple IIGS has a hardware mechanism that automatically copies writes to banks $00/$01 into corresponding addresses in banks $E0/$E1. This "shadowing" allows the Mega II chip (which can only see banks $E0/$E1) to display text and lo-res graphics that programs write to banks $00/$01:

```
  CPU writes to Bank $00:$0400     CPU writes to Bank $01:$0400
         |                                  |
         v                                  v
  +------+------+                   +------+------+
  | Bank $00    |                   | Bank $01    |
  | (Main RAM)  |                   | (Aux RAM)   |
  +------+------+                   +------+------+
         |                                  |
    (Shadow HW)                        (Shadow HW)
         |                                  |
         v                                  v
  +------+------+                   +------+------+
  | Bank $E0    |                   | Bank $E1    |
  | (Mega II    |                   | (Mega II    |
  |  visible)   |                   |  visible)   |
  +------+------+                   +------+------+
```

The SHADOW register ($C035) controls which address ranges are shadowed. Individual bits enable/disable shadowing for text page 1, text page 2, hi-res pages, super hi-res, etc.

### Test Algorithm (ShdText)

For text page 1 ($0400-$07FF, SHADOW bit = $09) and text page 2 ($0800-$0BFF, SHADOW bit = $28, Gyro only):

```
Step 1: Enable shadowing (SHADOW = $00)
        Write Pattern1 to bank $00
        Write Pattern1 to bank $01
        (Shadow hardware copies to $E0, $E1)

Step 2: Disable shadowing (set ShdBit in SHADOW register)
        Write Pattern2 to bank $01
        Write Pattern2 to bank $00
        (Shadow hardware does NOT copy)

Step 3: Verify bank $00 has Pattern2  (direct write succeeded)
        Verify bank $01 has Pattern2  (direct write succeeded)
        Verify bank $E0 has Pattern1  (shadow correctly BLOCKED)
        Verify bank $E1 has Pattern1  (shadow correctly BLOCKED)
```

If any verification fails, the shadow hardware is not correctly controlled by the SHADOW register.

The patterns (ShadPatt1, ShadPatt2) are 16-bit values written word-by-word across the 1K text page. ShdLenght (sic) defines the number of bytes in the page.

### CYA Register Power-On-Clear Bit Test (Gyro Only)

On Gyro hardware (version >= 6), the test additionally verifies bit 6 of CYAREG ($C036), the Power-On-Clear (POC) bit:

```
1. Read CYAREG, save original value
2. Clear bit 6: AND #$BF, write back
3. Read CYAREG: bit 6 must be 0 (verifies clearable)
4. Set bit 6: ORA #$40, write back
5. Read CYAREG: bit 6 must be 1 (verifies settable)
6. Restore original CYAREG value
```

Error codes:
- $01: Text page 1 shadow failure
- $02: Text page 2 shadow failure
- $03: FDB (GETVERSION) call error
- $04: CYAREG POC bit failure

---

## 9. Battery RAM Test (BAT_RAM)

### NVR Save/Restore

The 256-byte battery-backed NVRAM (Non-Volatile RAM) contains user settings (control panel preferences, slot assignments, etc.). The test saves the entire NVR contents before testing and restores them afterward:

```
Before: READ_NVR -> BRAM_TEMP (256-byte backup)
After:  BRAM_TEMP -> WRITE_NVR (restore)
```

The NVR is accessed through the clock chip interface using extended addressing commands (EXMEMCMD = $38). Each byte requires a multi-step protocol:
1. Send extended memory command (sector + address bits encoded)
2. Send address byte
3. Read or write data byte
4. Toggle CLOCKCTL transfer bits

### Address Uniqueness Test

```asm
    LDY #255
NXT_BAT_ADR:
    TYA                     ; Use address as data (Y=255,254,...,1)
    STA |BRAM_WORK-1,Y      ; Store in RAM buffer
    DEY
    BNE NXT_BAT_ADR
    JSR WR_RD_CMP           ; Write buffer to NVR, read back, compare
```

This stores each address's own value at that address. If two NVR addresses alias (address line fault), one will overwrite the other, and the readback will show the wrong value.

### 6-Pattern Data Test

After the address test, six patterns are written to the entire NVR buffer and verified:

```
BAT_PAT:  DC.B  $AA, $55, $00, $FF, $CC, $33

Pattern | Binary       | Tests
--------|------------- |------------------------------------------
  $AA   | 10101010     | Alternating bits (detects adjacent shorts)
  $55   | 01010101     | Complement of $AA
  $00   | 00000000     | All zeros (stuck-at-1 detection)
  $FF   | 11111111     | All ones (stuck-at-0 detection)
  $CC   | 11001100     | 2-bit alternation pattern
  $33   | 00110011     | Complement of $CC
```

### Write-Read-Compare (WR_RD_CMP)

The verification subroutine:
1. Copies BRAM_WORK buffer (256 bytes) to NVR via WRITE_NVR
2. Reads NVR back into BRAM_WORK1 (different buffer)
3. Compares BRAM_WORK to BRAM_WORK1, byte by byte
4. Skips last 4 bytes (NVR checksum bytes maintained by hardware)

The MVN (block move) instruction copies the buffer into bank $E1 at BRAMBUFFER, then TOWRITEBR transfers it to the clock chip's extended memory.

### Error Reporting

- `TST_STATUS+1` = 1: Address uniqueness failure, +2 = failing address
- `TST_STATUS+1` = 2: Pattern failure, +2 = pattern value, +3 = failing address

---

## 10. FDB/ADB Test (FDB)

### Keyboard Microcontroller Architecture

The Apple IIGS Front Desk Bus (FDB, later renamed ADB -- Apple Desktop Bus) uses a dedicated microcontroller to manage keyboard, mouse, and other input devices. This microcontroller has its own internal ROM containing the ADB protocol handler:

```
  +----------------------------+
  |  Keyboard Microcontroller  |
  |                            |
  |  ROM: $1400 - $1FFF (IIgs)|
  |  ROM: variable    (Gyro)  |
  |  RAM: $0000 - $0050       |
  |                            |
  |  DATAREG <--> CPU          |
  |  KMSTATUS --> CPU          |
  +----------------------------+
         |
         v
  ADB Bus (keyboard, mouse, etc.)
```

### ROM Dump Technique

The test reads the microcontroller's ROM byte-by-byte into main RAM (FDB_BUF) by sending read-memory commands:

**Direct FDB_CMD method (USE_FDB_TOOL = 0):**
```
For each address in ROM range:
  1. FDB_CMD($09)           ; Read memory command
  2. FDB_CMD(addr_low)      ; Low byte of address
  3. FDB_CMD(addr_high)     ; High byte of address
  4. FDB_RDATA()            ; Read response byte
  5. Store byte in FDB_BUF
```

**Tool-based method (USE_FDB_TOOL = 1):**
Uses the firmware's FDB tool entry point by constructing a synthetic stack frame that mimics a JSL to the tool, with command $09 and the POINTER variable as input.

The FDB_CMD routine handles flow control:
```asm
FDB_CMD:
    SEI                     ; No interrupts during FDB access
    LDA KMSTATUS            ; Check command register status
    ROR A                   ; Bit 0 into carry
    BCS FDB_ERR             ; If set, register not empty (busy)
    STA DATAREG             ; Send command/data byte
    LDX #7500               ; Timeout: 7500 iterations
@1: DEX
    BEQ FDB_ERR             ; Timeout
    LDA KMSTATUS
    ROR A                   ; Wait for command accepted
    BCS @1                  ; Still busy
    CLC                     ; Success
    RTS
```

The 7500-iteration timeout equals approximately 30ms at fast CPU speed (7500 * 13 cycles / 2.8 MHz).

### Checksum Verification

After dumping the ROM, `CAL_CHECKSUM` (shared with ROM_CHECKSUM test) computes a 16-bit sum and compares against two known-good values:

```
FDB_REV2:  Expected checksum for revision 2 keyboard micro
FDB_REV3:  Expected checksum for all later revisions
```

### Gyro vs IIgs ROM Start Address

```
Hardware  | Version | ROM Start   | ROM End | ROM Size
----------|---------|-------------|---------|----------
IIgs      | < 6     | FDB_ROM_B   | FDB_ROM_E | FDB_ROM_E - FDB_ROM_B
Gyro      | >= 6    | FDB_ROM_GYRO_A | FDB_ROM_E | FDB_ROM_E - FDB_ROM_GYRO_A
```

The Gyro keyboard microcontroller has a larger ROM with a different start address, detected via the GETVERSION command (command $0D to the micro, returns version byte in DATAREG).

### GETVERSION Subroutine

```
Direct method:
  FDB_CMD($0D)      ; "Report version" command
  FDB_RDATA()       ; Returns version number (e.g., 3=IIgs, 6+=Gyro)
  STA KEY_VERSION   ; Cache for other tests

Tool method:
  Constructs stack frame for FDB tool command $0D with
  data length = 1, result stored in RESULT buffer
```

The version number is cached in KEY_VERSION and reused by MOVIRAM, RAM_ADDR, and SHADOW_TST to determine whether to run expanded (Gyro) tests.

---

## 11. RAM Address Test (RAM_ADDR)

### Address Line Uniqueness Algorithm

Unlike MOVIRAM which tests data integrity, RAM_ADDR tests that each address accesses a physically distinct memory cell. The pattern stored at each address encodes that address itself:

```
Pattern = address + bank_number

Example (bank $01):
  Address $0400: stores $0400 + $0001 = $0401  (16-bit)
  Address $0402: stores $0402 + $0001 = $0403
  Address $0404: stores $0404 + $0001 = $0405
  ...
```

If two addresses map to the same physical cell (due to a stuck address line), one write will overwrite the other's value. The comparison phase detects this:

```
Write Phase:                    Compare Phase:
  for addr = start to end:        for addr = start to end:
    pattern = addr + bank           expected = addr + bank
    [bank:addr] = pattern           if [bank:addr] != expected:
                                      ERROR (address aliasing)
```

### Write Phase / Compare Phase Separation

The write and compare phases are completely separated (not interleaved). This is critical:

```
WRONG approach (interleaved):
  Write A, Read A, Write B, Read B ...
  - Cannot detect: A and B alias to same cell
    (B's write hasn't happened yet when A is verified)

CORRECT approach (RAM_ADDR's method):
  Write A, Write B, Write C, ... Write N    <- All writes first
  Read A, Read B, Read C, ... Read N        <- Then all reads
  - If A and B alias: B's write overwrote A
    Reading A returns B's pattern, DETECTED!
```

### Shadow Register Manipulation

Before writing test patterns to banks $00/$01, the code disables shadowing to prevent the test patterns from being copied to banks $E0/$E1 (which might interfere with the subsequent $E0/$E1 address test):

```asm
    LDA |shadow            ; Save current shadow register
    PHA
    LDA #%01111111         ; Disable all shadowing
    STA |shadow
    ...
    (perform test)
    ...
    PLA                    ; Restore shadow register
    STA $E0C035            ; Write to absolute shadow location
```

The final restore uses the absolute address `$E0C035` because the data bank register may not be set correctly at that point.

### Write and Compare Subroutines

```asm
WRITEIT:
    STX RamEndAddr
WRITELP1:
    TYX                    ; Save Y (current address)
    TYA                    ; A = current address (16-bit)
    CLC
    ADC RamBank            ; Add bank number to make pattern unique
    TXY                    ; Restore Y
    STA [loc],Y            ; Write pattern to bank:address
    INY
    INY                    ; Next word (16-bit values)
    CPY RamEndAddr
    BCC WRITELP1
    RTS

CMPIT:
    STX RamEndAddr
CMPLP1:
    TYX                    ; Save Y
    TYA                    ; Recompute expected pattern
    CLC
    ADC RamBank
    TXY                    ; Restore Y
    CMP [loc],Y            ; Compare with actual
    BNE CMPERROR           ; Mismatch!
    INY
    INY
    CPY RamEndAddr
    BCC CMPLP1
    CLC
    RTS
```

### Memory Ranges Tested

**Standard IIgs:**
```
For each bank in BANKTBL ($00, $01, $E0, $E1):
  Region 1: $0400 - $BFFE  (main RAM, word-aligned)
  Region 2: $D000 - $FFFE  (language card, bank 1)
```

**Gyro (version >= 6):**
```
Additional banks $02 through $0F:
  Region: $0000 - $FFFE  (full 64K per bank)
```

### Error Reporting

On failure:
- `ErrCode1` = 16-bit expected pattern (covers bank info)
- `ErrCode2` = address where mismatch occurred (Y register, combined with high byte via XBA)

---

## 12. Error Codes Table

```
+----------------+------+-----------------------------------------------------+
| Test           | Code | Meaning                                             |
+----------------+------+-----------------------------------------------------+
| MOVIRAM        | bank | ErrCode1=bank#, ErrCode2=failed bits XOR            |
|                | $FF  | FDB version query failed (cannot determine HW rev)  |
+----------------+------+-----------------------------------------------------+
| SER_TST        | $01  | Register R/W mismatch                               |
| (SCCRegRW)     |      |                                                     |
+----------------+------+-----------------------------------------------------+
| SER_TST        | $02  | Baud rate IRQ #1 timeout                            |
| (BaudIRQ)      | $03  | Baud rate IRQ #2 timeout                            |
|                | $04  | Crystal frequency out of tolerance                  |
+----------------+------+-----------------------------------------------------+
| SER_TST        | $05  | TX buffer empty timeout                             |
| (IntLoop)      | $06  | All Sent status timeout                             |
|                | $07  | RX character available timeout                      |
|                | $08  | Loopback data mismatch                              |
|                | $09  | Framing, overrun, or parity error                   |
+----------------+------+-----------------------------------------------------+
| SOFT_SW        |  --  | TST_STATUS+1=STATEREG bit, +2=soft switch offset    |
+----------------+------+-----------------------------------------------------+
| FPI_SPEED      |  --  | TST_STATUS+1: 1=stuck fast, 2=stuck slow            |
|                |      | TST_STATUS+2: measured X value                      |
+----------------+------+-----------------------------------------------------+
| CUSTOM_IRQ     | $01  | VBL interrupt timeout                               |
| (Mega II)      | $02  | VBL interrupt flag not set in INTFLAG               |
|                | $03  | 1/4 second interrupt timeout                        |
|                | $04  | 1/4 second interrupt flag not set                   |
+----------------+------+-----------------------------------------------------+
| CUSTOM_IRQ     | $05  | VGC 1-second interrupt timeout                      |
| (VGC)          | $06  | VGC 1-second IRQ flags incorrect                    |
|                | $07  | Scan-line interrupt timeout (VGC_SWITCH only)       |
|                | $08  | Scan-line IRQ status incorrect (VGC_SWITCH only)    |
+----------------+------+-----------------------------------------------------+
| ROM_CHECKSUM   |  --  | TST_STATUS+1=actual checksum (expected $1234)       |
|                |      | TST_STATUS+3=$01 if RAM too bad to compute checksum |
+----------------+------+-----------------------------------------------------+
| CLOCK          |  --  | (carry set, no additional code; bit-walk failed)    |
+----------------+------+-----------------------------------------------------+
| SHADOW_TST     | $01  | Text page 1 shadow failure                          |
|                | $02  | Text page 2 shadow failure (Gyro only)              |
|                | $03  | FDB GETVERSION call failure                         |
|                | $04  | CYAREG POC bit 6 failure (Gyro only)                |
+----------------+------+-----------------------------------------------------+
| BAT_RAM        |  --  | TST_STATUS+1: 1=address fail (+2=addr)              |
|                |      | TST_STATUS+1: 2=pattern fail (+2=pattern, +3=addr)  |
+----------------+------+-----------------------------------------------------+
| FDB            |  --  | TST_STATUS+1=bad checksum value                     |
|                |      | TST_STATUS+3=$01 if FDB tool communication failed   |
+----------------+------+-----------------------------------------------------+
| RAM_ADDR       | bank | ErrCode1=expected pattern, ErrCode2=failing addr    |
|                | $FF  | FDB version query failed                            |
+----------------+------+-----------------------------------------------------+
```

---

## Shared Subroutines and Tables

### BANKTBL

```asm
BANKTBL:  DC.B  $00, $01, $E0, $E1
```

Used by both MOVIRAM and RAM_ADDR. The X register indexes into this table (3 down to 0) to select which bank to test.

### GETVERSION

Queries the keyboard microcontroller version number. Returns:
- Carry clear, A = version number (cached in KEY_VERSION)
- Carry set = communication failure

Version < 6: Standard IIgs (ROM 01/02)
Version >= 6: Gyro (ROM 03), enables expanded RAM tests

### BANK_0

Sets the data bank register to $00 using PHK; PLB (since the code runs in bank $FF, a separate routine handles bank-zero access for soft switch reads).

### CAL_CHECKSUM

Shared 16-bit additive checksum used by both ROM_CHECKSUM and FDB tests. Operates on a contiguous range within one bank, accumulating into the 16-bit accumulator.

### Clock Chip Interface (XTNDBRAM, ACCCLOCK)

Low-level routines for reading/writing the clock chip's extended battery RAM. These encode the 8-bit address into a sector/offset format required by the clock chip protocol, then toggle CLOCKCTL bits to perform the transfer.

---

## Design Patterns Across All Tests

1. **Timeout loops**: Every test that waits for hardware uses decrementing counters (CNT1, CNT2) to prevent infinite hangs. Typical timeout structure: inner DEC CNT1; BNE; outer DEC CNT2; BNE.

2. **Border color progress**: Tests that iterate over banks increment CLOCKCTL to change the screen border color, providing visual progress indication (each bank gets a different border color).

3. **Version-based expansion**: The GETVERSION call gates Gyro-specific code paths. This allows a single ROM image to correctly test both 256K IIgs and 1MB Gyro hardware.

4. **Save/restore discipline**: Tests that modify system state (clock, NVR, shadow register, interrupt vectors) always save before and restore after, preventing test side effects.

5. **Carry convention**: All tests use carry set = failure, carry clear = success. The sequencer checks carry immediately after the RTL return.

6. **Error stratification**: ErrCode1 typically identifies the subsection of a test that failed, ErrCode2 provides the specific failing value or address, and TST_STATUS+3 may provide additional context.

---

## Authors and Revision History

- **R. Carr** (September 1985): MOVIRAM original, RAM_ADDR original
- **J.R.** (November 1985): SER_TST, CUSTOM_IRQ, SHADOW_TST
- **Karl Grabe** (Apple Computer Ltd., Cork, Ireland, 1985-1986): SOFT_SW, FPI_SPEED, ROM_CHECKSUM, CLOCK, BAT_RAM, FDB
- **R. Montagne** (November 1986): RAM_ADDR rewrite for I/O shadow fix
- **BS Soh** (April 1988): Gyro (ROM 03) expansions to MOVIRAM, RAM_ADDR, SHADOW_TST, FDB
- **MS Askins** (February 1989): SHADOW_TST RTL fix and carry-flag cleanup