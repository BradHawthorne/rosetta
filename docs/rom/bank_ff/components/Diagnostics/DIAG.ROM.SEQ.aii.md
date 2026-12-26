# DIAG.ROM.SEQ.aii -- ROM Diagnostic Test Sequencer

| Property | Value |
|----------|-------|
| Component | DIAG.ROM.SEQ.aii -- ROM Diagnostic Test Sequencer |
| Location | Bank $FF |
| Address Range | $FF6400 - $FF75FF |
| Size | 4,608 bytes |


## Source File

`GSFirmware/Diagnostics/DIAG.ROM.SEQ.aii`

## Authors and Revision History

| Date       | Author           | Version     | Notes                                       |
|------------|------------------|-------------|---------------------------------------------|
| 07 Jan 86  | Karl Grabe (Cork)| Created     | Initial sequencer                           |
| 17 Feb 86  | KRG              | Alpha 1.0   |                                             |
| 10 Mar 86  | KRG              | Alpha 2.0   |                                             |
| 26 Mar 86  | KRG              | Beta 1.0    |                                             |
| 23 Apr 86  | KRG              | Beta 2.0    |                                             |
| 14 May 86  | KRG              | Beta 3.0    |                                             |
| 23 May 86  | KRG              | VER 1.0     |                                             |
| 29 Sep 86  | Fern Bachman     |             | Fixed crash in FDB file (INDEX8 MEMORY8)    |
| 08 Jan 87  | FAB              | VER 2.0     | Zero E0/E1, continuous burn-in, sound diags |
| 05 Feb 87  | FAB              | VER 2.0     | BI_SELF_MASK changed to BI_ALT_MASK (Singapore request) |

---

## 1. Purpose

This file implements the **Power-On Self-Test (POST) sequencer** for the Apple IIGS ROM
diagnostics system. It serves as the master control loop that:

1. Determines whether the machine is in **Burn-In** (factory aging) or **Self-Test** (user diagnostic) mode by reading the DIAGTYPE hardware signal or soft switches.
2. Initializes the hardware environment (clears banks $E0/$E1, replaces the death manager, configures annunciators).
3. Dispatches up to 12 hardware tests via a pointer table with a bitmask-controlled skip/run mechanism.
4. Collects pass/fail results and either cycles (burn-in) or halts with audio/visual indication (self-test).
5. Manages NVR (battery-backed RAM) storage of burn-in statistics for the post-burn-in tester to read.
6. Provides serial port output of failure codes for factory test equipment.

The sequencer resides in ROM bank `$FF` (address range `$FF6400`+) and runs in 65816 native mode.

---

## 2. Execution Flow

```
                         ENTRY: ST_SEQ_B
                              |
                              v
                  +-------------------------+
                  | SEI (disable interrupts)|
                  | Clear banks E0/E1       |
                  |   ($0800..$BFFF)        |
                  | Install TST_DEATH_MGR   |
                  | Set Data Bank = 0       |
                  | Init border, color,     |
                  |   speaker, annunciators |
                  +-------------------------+
                              |
                              v
                   +--------------------+
                   | Read DIAGTYPE pin  |     (or BI_FLAG/SW2 in debug)
                   +--------------------+
                     |                |
              BPL (hi=0)         BMI (lo=1)
              No burn-in          Burn-In
                     |                |
                     v                v
            +--------------+   +------------------+
            | SELF_TST:    |   | RD_BI_NVR_88_66  |
            | LDA #SELF_   |   | (load NVR to     |
            |     MASK     |   |  bank 0 RAM)     |
            +--------------+   +------------------+
                     |                |
                     |                v
                     |         +--------------+
                     |         | SELF=SW0 hi? |
                     |         +--------------+
                     |          |           |
                     |       BMI(yes)    (no)
                     |          |           |
                     |          v           v
                     |   +------------+ +-------------------+
                     |   |BI_SELF_TST:| | NXT_BI_CYCLE:     |
                     |   |Use BI_ALT_ | | Validate NVR      |
                     |   |MASK, no NVR| | (check "KRG" sig) |
                     |   +------------+ +-------------------+
                     |          |           |         |
                     |          |           |     BAD_NVR:
                     |          |           |     TST_STATUS=$FFFF
                     |          |           |     -> FAIL_SELF
                     |          |           v
                     |          |    +---------------+
                     |          |    | Use BI_ALT_   |
                     |          |    | MASK from NVR |
                     |          |    +---------------+
                     |          |           |
                     +----------+-----------+
                              |
                              v
                  +-------------------------+
                  | EXT_SEQ:                |
                  | STA TST_MASK            |
                  | Load TST_TAB pointer    |
                  | Compute test count      |
                  +-------------------------+
                              |
                              v
               +==============================+
               |        NXT_TST:              |
               | Reset stack to $01FF         |
               | Clear PORT_ON, TST_STATUS    |
               | Load test pointer from table |
               | Compute test number          |
               | JSL DO_TEST                  |
               +==============================+
                              |
                    +---------+---------+
                    |                   |
                 SEC (fail)         CLC (pass)
                    |                   |
                    v                   |
            +---------------+           |
            | TST_FAIL:     |           |
            | Set BI_FAIL   |           |
            | Update masks  |           |
            | PRINT_STATUS  |           |
            +---------------+           |
                    |                   |
                    v                   |
          +------------------+          |
          | In Burn-In?      |          |
          +------------------+          |
           |              |             |
        (yes)          (no)             |
           |              |             |
           v              v             |
     FAIL_BI_CONT    FAIL_SELF:         |
     (continue)      Print msg          |
           |         Serial out         |
           |         6kHz tone          |
           |         STP (halt)         |
           |                            |
           +----------------------------+
                        |
                        v
               +-----------------+
               | TEST_PASS:      |
               | PRINT_STATUS    |
               | DEC TST_COUNT   |
               +-----------------+
                        |
                +-------+-------+
                |               |
            (count>=0)     (count<0)
                |               |
                v               v
           BRL NXT_TST    END_TST_SEQ
                                |
                                v
                     +-------------------+
                     | In Burn-In?       |
                     +-------------------+
                      |              |
                   (yes)          (no)
                      |              |
                      v              v
              +-------------+  PASS_SELF_STOP88:
              | BI_FAIL set?|  "System Good"
              +-------------+  1kHz tone
               |          |    Wait for OA
               v          v      to repeat
          BI_CYCLE_    INC
          FAIL:        BI_PASSES
          Record       |
          cycle info   |
               |       |
               +---+---+
                   |
                   v
            +---------------+
            | INC BI_COUNTER|
            | DEC CYCLE_    |
            |     COUNT     |
            +---------------+
                   |
            +------+------+
            |             |
         (!=0)         (==0)
            |             |
            v             v
       NXT_BI_CYCLE  FIN_CYCLES:
       (loop back)   WR_BI_NVR
                     POWER_OFF
                     STP or loop
```

---

## 3. Mode Detection Logic

The DIAGTYPE signal is active-low: a physical burn-in connector pulls it to ground. The MSB
of the soft-switch read at `$C046` determines burn-in vs. self-test.

```
Decision Tree:

  Read $C046 (DIAGTYPE)
        |
        +--- BPL (bit 7 = 0) ---> SELF_TST
        |                         Use SELF_MASK
        |                         No NVR access
        |
        +--- BMI (bit 7 = 1) ---> Burn-In Path
                                        |
                                        v
                              Read BUTN0 ($C061)
                                    (SW0)
                                        |
                       +----------------+--------+
                       |                         |
                    BPL (0)                   BMI (1)
                  "Normal BI"              "BI Self Test"
                       |                         |
                       v                         v
              NXT_BI_CYCLE               BI_SELF_TST
              - Validate NVR             - Use BI_ALT_MASK
              - Use BI_ALT_MASK            from NVR
                from NVR                 - Run once
              - Cycle multiple           - No NVR write
                times                      (Singapore mode)
              - Write NVR on
                completion
```

### Full Soft-Switch Truth Table

```
 _________________________________________________________________
|DIAGTYPE*|   SW0   |   SW1   |         MODE                     |
|=========|=========|=========|==================================|
|    0    |    0    |    0    |  Normal Power Up (no diags)      |
|---------|---------|---------|----------------------------------|
|    0    |    0    |    1    |  Control Panel                   |
|---------|---------|---------|----------------------------------|
|    0    |    1    |    0    |  Cold Restart                    |
|---------|---------|---------|----------------------------------|
|    0    |    1    |    1    |  Self Diagnostic, no NVR write   |
|---------|---------|---------|----------------------------------|
|    1    |    0    |    X    |  BI Diagnostic, write NVR        |
|---------|---------|---------|----------------------------------|
|    1    |    1    |    X    |  Self Diagnostic, no NVR write   |
|---------|---------|---------|----------------------------------|
| BI_FLAG | BI_ALT  |  SELF   |  <-- Software equate names       |
|---------|---------|---------|----------------------------------|
|  9/10   |  5/6    |  ----   |  <-- BI Connector pins           |
|_________|_________|_________|__________________________________|

* DIAGTYPE is active-low (hardware-inverted): bit7=1 means connector present
```

### Debug Mode (SEQ_DEBUG != 0)

When `SEQ_DEBUG` is non-zero at assembly time, the code substitutes `BI_FLAG` (BUTN2/SW2)
for `DIAGTYPE`. This allows testing burn-in logic without a physical connector. Note that
`BI_FLAG` sense is inverted relative to `DIAGTYPE`: `BMI` means burn-in for the flag,
`BPL` means burn-in for DIAGTYPE.

---

## 4. Test Dispatch Mechanism

### Pointer Table Structure

The test pointer table at `TST_TAB` begins with a single byte encoding the number of
pointer entries (in raw byte count, divided by 2 to yield test count), followed by 16-bit
pointers to each test routine (all in bank `$FF`):

```
TST_TAB:
  +------+------------------------------------------+
  | Byte | Count byte: (TST_TAB_E - TST_TAB - 3)   |
  +------+------------------------------------------+
  | Word | Pointer to ROM_CHECKSUM      (Test 01)   |
  +------+------------------------------------------+
  | Word | Pointer to MOVIRAM           (Test 02)   |
  +------+------------------------------------------+
  | Word | Pointer to SOFT_SW           (Test 03)   |
  +------+------------------------------------------+
  | Word | Pointer to RAM_ADDR          (Test 04)   |
  +------+------------------------------------------+
  | Word | Pointer to FPI_SPEED         (Test 05)   |
  +------+------------------------------------------+
  | Word | Pointer to SER_TST           (Test 06)   |
  +------+------------------------------------------+
  | Word | Pointer to CLOCK             (Test 07)   |
  +------+------------------------------------------+
  | Word | Pointer to BAT_RAM           (Test 08)   |
  +------+------------------------------------------+
  | Word | Pointer to FDB               (Test 09)   |
  +------+------------------------------------------+
  | Word | Pointer to SHADOW_TST        (Test 0A)   |
  +------+------------------------------------------+
  | Word | Pointer to CUSTOM_IRQ        (Test 0B)   |
  +------+------------------------------------------+
  | Word | Pointer to DOC_EXEC          (Test 0C)   |
  +------+------------------------------------------+
  | Word | Pointer to EXT_SEQ (external entry)      |
  +------+------------------------------------------+
```

### Mask-Rotation Skip/Run Technique

The 16-bit `TST_MASK` register controls which tests execute. The technique uses a
rotate-right-through-carry (`ROR`) to shift each test's enable bit into the carry flag:

```
DO_TEST:
    STZ  ST_FAIL           ; Assume pass
    ROR  TST_MASK          ; Shift bit 0 into Carry
    BCC  TST_RTS           ; If Carry=0: skip test, return CLC (pass)
    ...                    ; If Carry=1: execute test
    JMP  (TST_PTR)         ; Dispatch to test routine

Mask bit layout (16-bit, LSB = first test):

  Bit:  15 14 13 12 11 10  9  8  7  6  5  4  3  2  1  0
        |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
        |  |  |  |  SND IRQ SHD FDB BAT CLK SER SPD ADR RAM SSW ROM
        |  |  |  +-- (unused)
        |  |  +----- (unused)
        |  +-------- (unused)
        +----------- (unused)

Each iteration:
  1. ROR shifts the mask right by one bit
  2. The old bit 0 goes into Carry
  3. Carry=1 -> run test; Carry=0 -> skip test
  4. After the test (or skip), the sequencer increments ZP_PNTR
     to point to the next table entry
```

### Standard Test Masks

| Mask Name     | Binary Value               | Hex    | Usage                        |
|---------------|----------------------------|--------|------------------------------|
| BI_MASK       | `%1111111111111111`         | $FFFF  | Full burn-in, all tests      |
| SELF_MASK     | `%1111111111111111`         | $FFFF  | Self-test, all tests         |
| BI_SELF_MASK  | `%1111111100111111`         | $FF3F  | BI self (skip CLK & BAT)     |
| BI_ALT_MASK   | (from NVR)                 | varies | Pre-BI tester programmed     |

### Test Entry/Exit Contract

- **Entry**: Native mode, MEM8, IND8, Data Bank = 0, stack at $01FF
- **Return**: `RTL` instruction; Carry set = FAIL, Carry clear = PASS
- **Fail detail**: Write error codes to `TST_STATUS+1..+3` before returning SEC

---

## 5. NVR (Battery RAM) Data Structure

Non-volatile RAM is used to persist burn-in statistics across power cycles. The pre-burn-in
functional tester programs the NVR before the board enters the burn-in oven; the
post-burn-in tester reads it after the board exits.

### Memory Layout (Bank $00, starting at $0300)

```
$0300  +-------------------+-------------------+
       | BI_STATUS (4 bytes)                    |
       | Test failure results: AABBCCDD format  |
       | AA=test#, BB/CC/DD=error codes         |
$0304  +-------------------+-------------------+
       | BI_FAILMASK (2 bytes)                  |
       | OR-accumulation of all failed test     |
       | bits (1 bit per test that ever failed) |
$0306  +-------------------+-------------------+
       | BI_COUNTER (2 bytes)                   |
       | Cumulative cycle count for entire      |
       | burn-in session                        |
$0308  +-------------------+-------------------+
       | BI_PASSES (2 bytes)                    |
       | Number of cycles that passed all tests |
$030A  +-------------------+-------------------+
       | BI_FIRSTF (2 bytes)                    |
       | BI_COUNTER value at first failure      |
       | (0 if no failures yet)                 |
$030C  +-------------------+-------------------+
       | BI_LASTF (2 bytes)                     |
       | BI_COUNTER value at most recent failure|
$030E  +-------------------+-------------------+
       | CYCLES_MAX (2 bytes)                   |
       | Number of test cycles to run per       |
       | burn-in power-on session               |
$0310  +-------------------+-------------------+
       | VALID_CHK (3 bytes): "KRG"             |
       | Signature validating NVR was properly  |
       | initialized by pre-BI tester           |
$0313  +-------------------+-------------------+
       | BI_ALT_MASK (2 bytes)                  |
       | Test mask programmed by pre-BI tester  |
       | Controls which tests run in burn-in    |
$0315  +-------------------+-------------------+
       (NVR_END)
```

### NVR Transfer Mechanism

The NVR image in CMOS battery RAM is mapped through the BRAM tool calls. The transfer
uses the 65816 block-move instruction (`MVN`):

```
RD_BI_NVR_88_66:
    JSL  TOREADBR          ; Read NVR to BRAMBUFFER (bank $E1)
    LDX  #NVR_FREE         ; Source: BRAMBUFFER offset $0361
    LDY  #BI_STATUS        ; Dest: bank $00 at $0300
    LDA  #NVR_END-NVR_BEG  ; Byte count
    MVN  BRAMBUFFER,$00    ; Block move E1:src -> 00:dst

WR_BI_NVR_66_88:
    (reverse direction, then JSL TOWRITEBR to commit)
    Skipped if SELF=high (BI self-test mode, no NVR writes)
```

### Validation Signature

The 3-byte string "KRG" (Karl R. Grabe's initials) at `VALID_CHK` acts as a magic number.
If this signature does not match, the sequencer assumes the NVR was never initialized by
the pre-BI tester and halts with `TST_STATUS = $FFFF` (battery RAM error).

---

## 6. Serial Port Output Architecture

### Why Bank-0 Download Is Needed

The Apple IIGS serial port firmware uses **Pascal 1.1 protocol** entry points located in
the `$Cn00` I/O space. These entry points are accessed via indirect jumps through slot
firmware at addresses like `$C1xD` (init) and `$C1xF` (write). The critical constraint:

> The slot firmware can only be called via `JSR` from bank `$00`. A `JSL` from bank `$FF`
> will not work because the firmware expects the return address and data bank to be in
> bank zero.

The solution is to **download a small relay routine** from ROM bank `$FF` into bank `$00`
RAM at `SER_ZBANK` ($2000):

```
Bank $FF (ROM)                          Bank $00 (RAM @ $2000)
+-------------------+                   +-------------------+
| INIT_PORT1:       |   copy bytes      | ZERO_INIT:        |
| Copy BANK_ZERO_   | ===============> | JSR (INIT_JMP)    |
|   BEG..END to     |                   | RTL               |
|   SER_ZBANK       |                   |                   |
| JSL >SER_ZBANK    | -----JSL--------> | IJ: JMP (INIT_JMP)|
|                   | <----RTL--------- |                   |
+-------------------+                   +-------------------+
                                        | ZERO_WRITE:       |
| COUT_PORT1:       |                   | JSR (WRITE_JMP)   |
| JSL >SER_ZBANK+   | -----JSL--------> | RTL               |
|   (ZERO_WRITE-    |                   |                   |
|    ZERO_INIT)     | <----RTL--------- | WJ: JMP (WRITE_   |
+-------------------+                   |         JMP)      |
                                        +-------------------+
                                              |
                                              v (via indirect JMP)
                                        +-------------------+
                                        | Slot 1 Firmware   |
                                        | $C10D: Init       |
                                        | $C10F: Write      |
                                        +-------------------+
```

### Pascal 1.1 Protocol

The Pascal 1.1 interface provides device-independent I/O through standardized entry
points at fixed offsets from the slot base address:

| Offset | Function   | Usage in Diagnostics                    |
|--------|------------|-----------------------------------------|
| $0D    | Init       | Configure port with parameters          |
| $0F    | Write      | Send one character (in A register)      |

### Port Parameters

The port is configured by copying `PORT_PARMS` to `BRAMBUFFER` before the Init call:

| Byte | Parameter           | Value | Meaning              |
|------|---------------------|-------|----------------------|
| 0    | Device type         | $00   | Printer              |
| 1    | Line length         | $00   | Unlimited            |
| 2    | Delete LF after CR  | $00   | No                   |
| 3    | Add LF after CR     | $01   | Yes                  |
| 4    | Echo                | $00   | No                   |
| 5    | Buffering           | $00   | No                   |
| 6    | Baud rate           | $07   | 1200 baud            |
| 7    | Data/Stop bits      | $06   | 8 data / 1 stop      |
| 8    | Parity              | $02   | None                 |
| 9    | DCD Handshake       | $01   | Yes                  |
| 10   | DSR Handshake       | $01   | Yes                  |
| 11   | XON/XOFF            | $00   | No                   |

### Serial Output Format

On self-test failure, the sequencer sends:
```
    *AABBCCDD<CR><LF>
```
Where `*` is a sentinel character indicating the next bytes are a fail code, and
`AABBCCDD` is the ASCII hex representation of `TST_STATUS[0..3]`.

---

## 7. Screen Output Layout

### Normal Progress Display

During test execution, `PRINT_STATUS88` displays the current test status as an 8-character
hex string at column 15 of the last text line ($7D0 + offset):

```
Text Screen Page 1 Layout (40 columns):
 ___________________________________________
|                                           |  Line 1  ($0400)
|                                           |  ...
|                                           |  Line 22 ($0750)
|                                           |  Line 23 ($07D0)
|               AABBCCDD                    |  Line 24 ($07D0+$0F)
|___________________________________________|
                ^
                Column 15 (CUR starts at 15)

Where:  AA = test number (01-0C)
        BB = error code 1
        CC = error code 2
        DD = error code 3
```

### Staggered Fail Display

When `ST_FAIL` is set (self-test failure), the fail status is printed in three additional
locations, staggered diagonally for visual emphasis even on a noisy/distorted display:

```
 ___________________________________________
| AABBCCDD                                  |  Line 1  ($0400 - $0F + CUR)
|  AABBCCDD                                 |  Line 2  ($0481 - $0F + CUR)
|   AABBCCDD                                |  Line 3  ($0502 - $0F + CUR)
|                                           |
|                                           |
|               AABBCCDD                    |  Line 24 (normal position)
|___________________________________________|
```

The staggering is achieved by writing to three addresses offset from `LINE1`:
- `LINE1 - $0F + CUR` (top-left)
- `LINE1 + $81 - $0F + CUR` (one line down, one column right)
- `LINE1 + $102 - $0F + CUR` (two lines down, two columns right)

### System Messages

| Condition   | Message            | Location      |
|-------------|-------------------|---------------|
| Pass        | ` System Good`    | Line 24       |
| Fail        | ` System Bad:`    | Line 24       |
| (followed by AABBCCDD status)                    |

---

## 8. Burn-In Cycling Logic

### Cycle Control

```
Initialization:
    CYCLES_MAX  <-- loaded from NVR (set by pre-BI tester)
    CYCLE_COUNT := CYCLES_MAX  (decremented each cycle)
    BI_COUNTER  := (persistent across power cycles, incremented each cycle)

Per-Cycle Flow:
    +-------------------------------------------+
    |  NXT_BI_CYCLE:                            |
    |    STZ BI_FAIL                            |
    |    Validate NVR signature                 |
    |    Load BI_ALT_MASK                       |
    |    -> EXT_SEQ (run all tests)             |
    +-------------------------------------------+
                |
                v
    +-------------------------------------------+
    |  END_TST_SEQ (all tests done):            |
    |    if BI_FAIL:                            |
    |      Record BI_LASTF = BI_COUNTER         |
    |      if BI_FIRSTF == 0:                   |
    |        BI_FIRSTF = BI_COUNTER             |
    |    else:                                  |
    |      INC BI_PASSES                        |
    |      Set PASS_LED                         |
    |    INC BI_COUNTER                         |
    |    DEC CYCLE_COUNT                        |
    |    if CYCLE_COUNT == 0: -> FIN_CYCLES     |
    |    else: -> NXT_BI_CYCLE                  |
    +-------------------------------------------+
                |
                v
    +-------------------------------------------+
    |  FIN_CYCLES:                              |
    |    WR_BI_NVR_66_88 (save to CMOS RAM)     |
    |    Set POWER_OFF annunciator              |
    |    if SELF (SW0) active:                  |
    |      BRL ST_SEQ_B (restart diagnostics)   |
    |    else:                                  |
    |      STP (halt CPU, wait for power-off)   |
    +-------------------------------------------+
```

### Fail-Mask Accumulation (BI_FAILMASK)

Each time a test fails, a single bit corresponding to that test number is set in
`BI_FAILMASK` using the `TSB` (Test and Set Bits) instruction. The bit position is
computed by rotating a `1` left by the test number:

```
    LDA  #$0000
    SEC                ; Set carry = 1
ROTATE:
    ROL  A             ; Shift 1-bit left
    DEX                ; X = test number
    BNE  ROTATE        ; Loop until positioned
    TSB  BI_FAILMASK   ; OR into cumulative mask
```

This allows the post-BI tester to determine exactly which tests failed during the entire
burn-in session, even if different tests failed on different cycles.

### NVR Write Suppression

NVR writes are suppressed in two cases:
1. **BI_SELF_TST mode** (SW0 high in burn-in): The `WR_BI_NVR_66_88` routine checks
   `SELF` and skips the `TOWRITEBR` call if active.
2. **Singapore continuous mode** (SW0 high after FIN_CYCLES): Instead of halting, the
   sequencer branches back to `ST_SEQ_B` to restart, running diagnostics indefinitely
   without writing NVR.

---

## 9. Pass/Fail Indication

### Tone Generation

The `TONE86` routine generates a square wave by toggling the speaker soft-switch (`SPKR`
at `$C030`) with a delay loop:

```
TONE86:
    TAY                    ; Y = period (delay count)
NXT_KICK:
    TYA                    ; Reload period
    JSR  $FCA8             ; Monitor WAIT routine (Y * 2.5us)
    BIT  SPKR              ; Toggle speaker
    DEX                    ; Decrement cycle count
    BNE  NXT_KICK          ; Continue until X=0
```

| Condition | Period (A) | Cycles (X) | Frequency     | Meaning       |
|-----------|-----------|-------------|---------------|---------------|
| Pass      | 17        | 1000        | ~1 kHz        | System Good   |
| Fail      | 5         | 10000       | ~6 kHz        | System Bad    |

After the tone completes:
- **Fail**: Checks `ST_FAIL`; if set, executes `STP` (halt processor permanently).
- **Pass**: Enters a loop (`END_SELF`) waiting for the Open-Apple key (and optionally
  Closed-Apple in self-test mode) to be pressed, then restarts diagnostics via
  `BRL ST_SEQ_B`.

### Annunciator Signals

The annunciators and disk-port phase lines provide LED-compatible status signals for
external test equipment:

```
Annunciator Truth Table:
 _______________________________________________________________
|   AN0       |   AN1       |          Meaning                  |
|  (PASS_LED) | (POWER_ON/  |                                   |
|             |  POWER_OFF) |                                   |
|=============|=============|===================================|
|   SET (1)   |  CLR (0)    | Passed last cycle, still running  |
|-------------|-------------|-----------------------------------|
|   CLR (0)   |  CLR (0)    | Failed last cycle, still running  |
|-------------|-------------|-----------------------------------|
|   SET (1)   |  SET (1)    | Pass, ready to power down         |
|-------------|-------------|-----------------------------------|
|   CLR (0)   |  SET (1)    | Fail, ready to power down         |
|_____________|_____________|___________________________________|

Cork FST uses disk port phases:
  Phase 1 (PASS_LEDD/$C0E3) = mirrors AN0
  Phase 2 (POWER_OND/$C0E4) = mirrors AN1
```

### Powerup Byte Destruction

```
    ASL  PWREDUP           ; Destroys the powerup signature byte
```

This ensures that if the test sequence is interrupted (e.g., power failure during
burn-in), the next boot will perform a cold start rather than attempting a warm restart
with potentially corrupted state.

---

## 10. Death Manager Replacement

### Purpose

During diagnostic execution, any unexpected system crash (illegal opcode, stack overflow,
tool call error) would normally invoke the Apple IIGS System Death Manager, which displays
a "SYSTEM FAILURE" message and halts. This is undesirable during burn-in because:

1. The failure information is lost (not recorded in NVR).
2. The burn-in cycle count is not updated.
3. The BI controller cannot distinguish a crash from a legitimate power-down.

### Implementation

The sequencer replaces the death manager vector at `SYSDMGRV` with its own handler:

```
Initialization:
    LDA  #TST_DEATH_MGR        ; 16-bit address within bank $FF
    STA  >SYSDMGRV+1           ; Store address (bytes 1-2 of vector)
    LDA  #^TST_DEATH_MGR       ; Bank byte ($FF)
    STA  >SYSDMGRV+3           ; Store bank

TST_DEATH_MGR:
    NTV16                      ; Ensure native 16-bit mode
    LDX  #$01FF
    TXS                        ; Reset stack (crash may have corrupted it)
    JSR  BANK_0                ; Set data bank to $00
    LDA  #0
    TCD                        ; Reset direct page to $0000
    INC  A                     ; A = 1
    STA  >TST_STATUS+3         ; DD=01: "Death manager was called"
    BRL  TST_FAIL              ; Enter standard fail path
```

The death manager handler:
- Recovers from any processor state by resetting stack, direct page, and data bank
- Records error code `$01` in `TST_STATUS+3` (the DD byte)
- Preserves the current test number in `TST_STATUS+0` (the AA byte)
- Flows into the normal `TST_FAIL` path so burn-in counters are updated

---

## 11. Key Routines Table

| Routine            | Address/Seg | Entry Conditions            | Exit Conditions              | Purpose                                    |
|--------------------|-------------|----------------------------|-----------------------------|--------------------------------------------|
| `ST_SEQ_B`         | Bank $FF    | Native mode                | Never returns               | Main entry point                           |
| `EXT_SEQ`          | Bank $FF    | A=test mask (16-bit)       | Never returns normally      | External entry for disk software           |
| `DO_TEST`          | Bank $00    | Native 16-bit              | C=0 pass, C=1 fail          | Dispatches single test via mask rotation   |
| `NXT_TST`          | Bank $FF    | NTV16                      | Via JSL DO_TEST             | Iterates through test table                |
| `TST_FAIL`         | Bank $FF    | Native, MEM8               | Halts or continues (BI)     | Failure handler                            |
| `TEST_PASS`        | Bank $FF    | Native                     | -> NXT_TST or END_TST_SEQ   | Pass/continue handler                      |
| `PASS_SELF_STOP88` | Bank $FF    | MEM8, IND16                | Loops or restarts           | Displays pass message, plays 1kHz tone     |
| `ROM_HOME_86`      | Bank $FF    | Native                     | MEM8, IND16                 | Clears screen, sets 40-col text mode       |
| `ROM_COUT88`       | Bank $FF    | MEM8, IND8, A=char         | MEM8, IND8                  | Prints char at CUR on line 24              |
| `ROM_PRBYTE88`     | Bank $FF    | MEM8, IND8, A=byte         | MEM8, IND8                  | Prints byte as 2 hex digits               |
| `PRINT_STATUS88`   | Bank $FF    | MEM8, IND8                 | MEM8, IND8                  | Prints 4-byte TST_STATUS at column 15     |
| `RD_BI_NVR_88_66`  | Bank $FF    | NTV, MEM8                  | DATA16                      | Reads NVR to bank $00 RAM                 |
| `WR_BI_NVR_66_88`  | Bank $FF    | NTV, MEM8                  | MEM8                        | Writes bank $00 RAM to NVR                |
| `INIT_PORT1`       | Bank $FF    | MEM8, IND8                 | MEM8, IND8                  | Configures serial port 1 for output       |
| `COUT_PORT1`       | Bank $FF    | MEM8, IND8, A=char         | MEM8, IND8                  | Sends character to serial port 1          |
| `BANK_0`           | Bank $FF    | Any                        | DBR=0                       | Sets data bank register to zero           |
| `TST_DEATH_MGR`    | Bank $FF    | Any (crash state)          | -> TST_FAIL                 | Crash recovery handler                    |
| `TONE86`           | Bank $FF    | MEM8, IND16, A=period, X=n | Does not return (STP/loop)  | Generates speaker tone                    |
| `FIN_CYCLES`       | Bank $FF    | MEM8                       | STP or restart              | End-of-burn-in NVR write and halt         |

---

## 12. Memory Bank Diagram

The diagnostic sequencer spans two banks with a relay mechanism for serial I/O:

```
          Bank $FF (ROM)                              Bank $00 (RAM)
     ========================                    ========================

$FF6400  +-----------------+                     $000000
         | TST_TAB         |                         |
         | (test pointers) |                         v
         +-----------------+              $000300 +-----------------+
         | ST_SEQ_B        |                      | NVR image       |
         | (sequencer      |                      | (BI_STATUS ..   |
         |  main loop)     |                      |  BI_ALT_MASK)   |
         |                 |    MVN               +-----------------+
         | NXT_TST --------|---JSL DO_TEST------->|                 |
         |                 |                      | $0300-$0340     |
         | TST_FAIL        |                      | Diagnostic vars |
         | TEST_PASS       |                      | (TST_STATUS,    |
         | END_TST_SEQ     |                      |  TST_MASK, etc) |
         |                 |                      +-----------------+
         +-----------------+
         | DO_TEST         |              $002000 +-----------------+
         | (mask rotation, |                      | SER_ZBANK       |
         |  dispatch)      |    JSL               | (downloaded     |
         +-----------------+  ========>           |  relay code)    |
         |                 |                      |                 |
         | INIT_PORT1      |  Copies              | ZERO_INIT:      |
         | (downloads      |  BANK_ZERO_BEG       |   JSR (INIT_JMP)|
         |  relay to $00)  |  ..BANK_ZERO_END     |   RTL           |
         |                 |  to SER_ZBANK        |                 |
         | COUT_PORT1      |    JSL               | ZERO_WRITE:     |
         | (calls relay)   |  ========>           |   JSR (WRITE_   |
         |                 |                      |        JMP)     |
         +-----------------+                      |   RTL           |
         |                 |                      +-----------------+
         | BANK_ZERO_BEG   |                           |
         | (template for   |                           | JSR indirect
         |  relay code)    |                           v
         | BANK_ZERO_END   |              $00C100 +-----------------+
         |                 |                      | Slot 1 Firmware |
         +-----------------+                      | (SCC serial     |
         |                 |                      |  port driver)   |
         | TST_DEATH_MGR   |                      |                 |
         |                 |                      | $C10D: Init     |
         +-----------------+                      | $C10F: Write    |
         |                 |                      +-----------------+
         | PORT_PARMS      |
         | (serial config) |              $00C030 +-----------------+
         +-----------------+                      | SPKR            |
         |                 |                      | (speaker toggle)|
         | TONE86          |   BIT                +-----------------+
         | (speaker tone)  |=========>
         +-----------------+              $E10000 +-----------------+
         |                 |                      | BRAMBUFFER      |
$FF7C00  | FillTo $7C00    |   MVN/JSL            | (NVR staging    |
         | Pointer to      |  <========>          |  area for BRAM  |
         | TST_TAB for     |                      |  tool calls)    |
         | factory testers |                      +-----------------+
         +-----------------+

  Execution flow for serial output:
  ==================================

  Bank $FF          Bank $00 @ $2000        Bank $00 @ $C1xx
  --------          ----------------        -----------------
  COUT_PORT1:       ZERO_WRITE:             Slot 1 Write:
    JSL $002000+n --> JSR ($0012) ---------> (firmware handles
    <-- RTL --------- RTL <--------RTS ----   SCC chip I/O)
```

### Why This Architecture Exists

The 65816's `JSL` (Jump Subroutine Long) pushes a 24-bit return address. However, the
Apple II slot firmware was designed for the 6502/65C02 and expects to be called with a
plain `JSR` from within bank $00. The firmware also uses absolute addressing (not long
addressing) for its internal data structures. Calling it directly from bank $FF would
result in:

1. Incorrect return address (3 bytes pushed instead of 2)
2. Data bank register pointing to $FF instead of $00
3. Firmware internal `JMP (indirect)` fetching from wrong bank

The downloaded relay code in bank $00 solves all three problems: the `JSL` from bank $FF
enters the relay, which then uses a local `JSR` through an indirect vector to reach the
firmware. The `RTL` at the end of the relay correctly returns to bank $FF.

---

## Appendix: Banks E0/E1 Clearing

Added by Fern Bachman (September 30, 1986), the initialization code zeroes memory from
`$0800` to `$BFFF` in both banks `$E0` and `$E1`. This ensures that if the user
interrupts diagnostics with Control-Open_Apple-Reset, the Memory Manager will perform a
cold start (since its work areas in these banks will be zeroed) rather than attempting a
warm start with potentially corrupt tool state.

```
    LDX  #$0800
@1: STA  >$E00000,X       ; Zero bank E0
    STA  >$E10000,X       ; Zero bank E1
    INX
    CPX  #$C000
    BCC  @1               ; Loop $0800..$BFFF
```

This clears 46,080 bytes ($B800) in each of the two banks, totaling 92,160 bytes of
tool/system work area.

---

## Appendix: Burn-In Connector Pinout (Reference)

The physical burn-in connector provides these signals to the IIGS game I/O port:

| Pin  | Signal     | Equate      | Purpose                          |
|------|-----------|-------------|----------------------------------|
| 9/10 | DIAGTYPE  | DIAGTYPE    | Burn-in mode enable (active low) |
| 5/6  | SW0       | SELF/BUTN0  | Self-test mode / NVR suppress    |
| ---  | SW1       | BUTN1       | (used in combination above)      |
| 13/14| AN0       | PASS_LED    | Pass/fail LED                    |
| 17/18| AN1       | POWER_ON/OFF| Test ongoing / ready to power off|

Cork (Ireland) additionally uses disk port phase lines for their Final System Test (FST)
fixture, mirroring AN0/AN1 on Phase 1/Phase 2 of the disk connector. This allows testing
with the computer's case fully assembled (disk port accessible, game port not).