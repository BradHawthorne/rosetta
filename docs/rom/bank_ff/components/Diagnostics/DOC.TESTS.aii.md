# DOC.TESTS.aii -- Ensoniq 5503 DOC Sound Chip Diagnostics

| Property | Value |
|----------|-------|
| Component | DOC.TESTS.aii -- Ensoniq 5503 DOC Sound Chip Diagnostics |
| Location | Bank $FF |
| Address Range | $FF6400 - $FF75FF |
| Size | 4,608 bytes |


## Purpose

This file implements a comprehensive hardware diagnostic suite for the Ensoniq 5503 DOC (Digital Oscillator Chip) as integrated into the Apple IIGS. The test validates the dedicated 64KB sound RAM, the DOC's internal registers, the Sound GLU (Gate Logic Unit) interface, and the chip's functional ability to generate waveforms and produce interrupts.

The DOC diagnostics are test number `$0C` in the IIGS self-test/burn-in sequence. They execute in full 65816 native mode and report errors via the standard `tst_status` mechanism.

These diagnostics originate in the Apple IIGS ROM firmware (1986).

---

## Ensoniq 5503 DOC Architecture

The Ensoniq 5503 was a custom wavetable synthesis chip designed for Apple (a variant also appeared in the Ensoniq Mirage sampler keyboard). The Apple IIGS was among the first personal computers to include built-in wavetable synthesis hardware, giving it audio capabilities far beyond the single-bit speaker of earlier Apple II models.

### System Block Diagram

```
                    +------------------+
                    |   65C816 CPU     |
                    |   (Bank $00)     |
                    +--------+---------+
                             |
                     I/O Bus ($C03C-$C03F)
                             |
                    +--------+---------+
                    |    Sound GLU     |
                    | (Gate Logic Unit)|
                    |                  |
                    | Control ($C03C)  |
                    | Data    ($C03D)  |
                    | Addr Lo ($C03E)  |
                    | Addr Hi ($C03F)  |
                    +----+--------+----+
                         |        |
              DOC Regs   |        |  Sound RAM
              ($00-$E2)  |        |  ($0000-$FFFF)
                    +----+--+  +--+----+
                    |Ensoniq|  | 64 KB |
                    |  5503 +--+ Sound |
                    |  DOC  |  |  RAM  |
                    +---+---+  +-------+
                        |
                   +---------+
                   |   DAC   |
                   |(Digital |
                   | to      |
                   | Analog) |
                   +----+----+
                        |
                   Audio Output
                   (Speaker/Jack)
```

### Wavetable Synthesis Principle

Unlike FM synthesis or simple tone generation, wavetable synthesis reads pre-computed waveform samples from RAM and plays them back through a DAC at programmable frequencies. Each oscillator:

1. Maintains a position pointer into a waveform table in sound RAM
2. Advances that pointer by the frequency register value each sample period
3. Reads the byte at the current position from sound RAM
4. Outputs it through the volume-scaled DAC

When a waveform byte of `$00` is encountered, the oscillator halts and (optionally) generates an interrupt. This is the fundamental mechanism the functional test exploits.

### 32 Independent Oscillators

The DOC contains 32 fully independent oscillators (numbered 0-31, or `$00`-`$1F`). Each oscillator has its own:

- Frequency register (16-bit: low byte + high byte)
- Volume register (8-bit)
- Waveform table pointer (sets starting address in sound RAM)
- Control register (halt/run, IRQ enable, mode bits)
- Table size/resolution register

Oscillators can be paired for stereo or AM/FM modulation, though the diagnostics test them independently.

### 64KB Dedicated Sound RAM

The sound RAM is completely separate from the IIGS main memory system. It occupies its own 64KB address space (`$0000`-`$FFFF`) accessible only through the Sound GLU interface. The CPU cannot directly address this RAM -- all access is mediated through the `$C03C`-`$C03F` I/O registers.

### Interrupt Generation

When an oscillator is configured with interrupts enabled and encounters a halt condition (reads `$00` from its waveform table), it:

1. Stops playback
2. Sets its bit in the DOC interrupt register (`$E0`)
3. Asserts the sound IRQ line to the CPU

The CPU reads register `$E0` to identify which oscillator triggered the interrupt.

---

## Sound GLU Interface ($C03C-$C03F)

The Sound GLU is the bridge between the 65816 CPU bus and the Ensoniq DOC subsystem. All DOC register and sound RAM access must pass through these four I/O locations.

### Register Map

```
$C03C: Sound GLU Control Register (SGCONTROL)
$C03D: Sound GLU Data Register    (SGDATA)
$C03E: Sound Address Low          (SGADDRL)
$C03F: Sound Address High         (SGADDRH)
```

### Control Register Bit Layout ($C03C)

```
  Bit:   7       6       5       4       3       2       1       0
       +-------+-------+-------+-------+-------+-------+-------+-------+
       | Busy  | Dev   | Auto  |       |                               |
       | Flag  | Sel   | Inc   | Rsvd  |      System Volume (0-F)      |
       | (R/O) | 0=DOC | Addr  | (=0)  |                               |
       |       | 1=RAM | Ptr   |       |                               |
       +-------+-------+-------+-------+-------+-------+-------+-------+

  Bit 7 (Read-Only): Busy flag
       0 = DOC subsystem ready for access
       1 = DOC subsystem busy, CPU must wait

  Bit 6: Device Select
       0 = CPU accesses DOC internal registers via data port
       1 = CPU accesses Sound RAM via data port

  Bit 5: Auto-Increment Address Pointer
       0 = Address pointer holds after each data access
       1 = Address pointer increments after each data access

  Bit 4: Reserved (must be 0)

  Bits 3-0: System Volume DAC
       $0 = Off (muted)
       $F = Full volume
```

### Predefined Control Modes (from equates)

```
+----------------+------+-------------------------------------------+
| Equate Name    | Value| Function                                  |
+----------------+------+-------------------------------------------+
| DOC_NO_INC     | $04  | DOC registers, no auto-inc, vol=4         |
| DOC_INCR       | $24  | DOC registers, auto-inc, vol=4            |
| RAM_INCR       | $64  | Sound RAM, auto-inc, vol=4                |
+----------------+------+-------------------------------------------+
```

Note: The code also uses `$40` (RAM, no auto-inc, vol=0) and `$60` (RAM, auto-inc, vol=0) directly.

### Data Register ($C03D)

Bidirectional 8-bit data port. When writing, data flows to either a DOC register or a sound RAM location (depending on bit 6 of the control register). When reading, data flows from the selected device. The address register determines which register or RAM location is accessed.

### Address Registers ($C03E, $C03F)

Form a 16-bit address pointer:
- When accessing DOC registers: only the low byte matters (register numbers `$00`-`$E2`)
- When accessing Sound RAM: full 16-bit address (`$0000`-`$FFFF`)

If auto-increment is enabled (bit 5 of control), the address pointer advances by one after each data read or write. This allows efficient sequential access to RAM or register blocks.

### Busy Bit and Timing Constraints

The code frequently reads the control register immediately after writing it:
```asm
STA |sgcontrol      ; write control mode
LDA |sgcontrol      ; short delay (timing constraint)
LDA |sgdata         ; first read may be stale
```

The DOC subsystem requires a brief settling time after mode changes. The code also uses a "double-read" technique for data (`ReadData` subroutine) because the first read after an address change may return stale data from the previously latched value.

---

## DOC Register Map

The Ensoniq 5503 contains 227 addressable registers (`$00`-`$E2`):

```
+-------------+---------------------+-------+----------------------------------+
| Address     | Name                | R/W   | Function                         |
+-------------+---------------------+-------+----------------------------------+
| $00 - $1F  | Frequency Low       | R/W   | Low byte of oscillator frequency |
|             | (DOC_FREQL)         |       | (32 oscillators)                 |
+-------------+---------------------+-------+----------------------------------+
| $20 - $3F  | Frequency High      | R/W   | High byte of oscillator freq     |
|             | (DOC_FREQH)         |       | (32 oscillators)                 |
+-------------+---------------------+-------+----------------------------------+
| $40 - $5F  | Volume              | R/W   | Oscillator volume (0-255)        |
|             | (DOC_VOLUME)        |       | (32 oscillators)                 |
+-------------+---------------------+-------+----------------------------------+
| $60 - $7F  | Wavetable Data      | R/O   | Current sample being output      |
|             | (DOC_WAVE_DATA)     |       | (32 oscillators, read-only)      |
+-------------+---------------------+-------+----------------------------------+
| $80 - $9F  | Wavetable Pointer   | R/W   | Base address in sound RAM        |
|             | (DOC_WAVE_PTR)      |       | (32 oscillators)                 |
+-------------+---------------------+-------+----------------------------------+
| $A0 - $BF  | Control             | R/W*  | Oscillator mode, halt, IRQ       |
|             | (DOC_CONTROL)       |       | (32 oscillators)                 |
+-------------+---------------------+-------+----------------------------------+
| $C0 - $DF  | Table Size/Resol.   | R/W*  | Waveform table size & resolution |
|             | (DOC_BANK_RES)      |       | (32 oscillators)                 |
+-------------+---------------------+-------+----------------------------------+
| $E0         | Interrupt Register  | R/O   | Which oscillator interrupted     |
|             | (DOC_IRQ_REG)       |       |                                  |
+-------------+---------------------+-------+----------------------------------+
| $E1         | Oscillator Enable   | R/W   | Number of active oscillators     |
|             | (DOC_OSC_ENB)       |       |                                  |
+-------------+---------------------+-------+----------------------------------+
| $E2         | A/D Converter       | R/O   | Analog input level               |
|             | (DOC_AD_CONV)       |       |                                  |
+-------------+---------------------+-------+----------------------------------+
```

### Control Register Bits ($A0-$BF)

```
  Bit:   7       6       5       4       3       2       1       0
       +-------+-------+-------+-------+-------+-------+-------+-------+
       |       |       |       |  IRQ  |       |  Osc  |  Osc  |  Halt |
       | Rsvd  | Rsvd  | Rsvd  | Enab  | Rsvd  | Mode1 | Mode0 |  Bit  |
       +-------+-------+-------+-------+-------+-------+-------+-------+

  Bit 0: Halt
       0 = Oscillator running
       1 = Oscillator halted

  Bits 2-1: Oscillator Mode
       00 = Free-running
       01 = One-shot (halt when table wraps)
       10 = Sync AM
       11 = Swap

  Bit 3: IRQ Enable
       0 = No interrupt on halt
       1 = Generate interrupt on halt
```

### The DataMask Table

Not all register bits are readable/writable. The `DataMask` table defines which bits are testable for each register group:

```
+------------------+----------+-----------+------------------------------------+
| Address Range    | Mask     | Binary    | Explanation                        |
+------------------+----------+-----------+------------------------------------+
| $00 - $1F       | $FF      | 11111111  | Freq low: all bits R/W             |
| $20 - $3F       | $FF      | 11111111  | Freq high: all bits R/W            |
| $40 - $5F       | $FF      | 11111111  | Volume: all bits R/W               |
| $60 - $7F       | $00      | 00000000  | Wave data: READ-ONLY, skip test    |
| $80 - $9F       | $FF      | 11111111  | Wave pointer: all bits R/W         |
| $A0 - $BF       | $F6      | 11110110  | Control: bit 0 & 3 not testable*   |
| $C0 - $DF       | $7F      | 01111111  | Table size: bit 7 read-only        |
| $E0 - $FF       | $00      | 00000000  | IRQ/Enable/ADC: read-only, skip    |
+------------------+----------+-----------+------------------------------------+

* Control register mask $F6: Bit 0 (halt) cannot be freely tested because
  writing halt=0 starts the oscillator which changes state. Bit 3 (IRQ enable)
  may also trigger side effects. The mask isolates only safely testable bits.
  (Note: The actual value $F6 = 11110110 skips bits 0 and 3.)
```

The mask is indexed by the upper 3 bits of the register address:
```asm
ROL a           ; shift address bits into position
ROL a
ROL a
ROL a
AND #%00000111  ; extract 3-bit group index
TAX             ; X = index into DataMask table
```

---

## Test Suite

The five sub-tests execute sequentially. If any test fails, execution jumps to `REPORT` with the error code in the accumulator. Carry set indicates failure; carry clear indicates success.

### Test Execution Flow

```
DOC_EXEC
    |
    +-- doc_init()           Set DOC to known state
    |
    +-- ram_data()           Error $01: RAM data lines
    |       |
    |       +-- (pass) --+
    |       +-- (fail) --> REPORT with A=$01
    |                    |
    +-- doc_ram()        |   Error $02: RAM address lines
    |       |            |
    |       +-- (pass) --+
    |       +-- (fail) --> REPORT with A=$02
    |                    |
    +-- reg_data()       |   Error $03: DOC register data lines
    |       |            |
    |       +-- (pass) --+
    |       +-- (fail) --> REPORT with A=$03
    |                    |
    +-- ctrl_reg()       |   Error $04: Sound GLU control logic
    |       |            |
    |       +-- (pass) --+
    |       +-- (fail) --> REPORT with A=$04
    |                    |
    +-- doc_sound_tst()  |   Error $05: Functional sound test
            |            |
            +-- (pass) --+
            +-- (fail) --> (carries error internally)
            |
            v
         REPORT --> EXIT_DOC_EXEC
```

---

### (a) RAM Data Test (ram_data)

**Purpose**: Verify that all 8 data lines to each of the 65,536 sound RAM locations are functioning correctly. A stuck-at or bridged data line will cause a mismatch.

**Algorithm**: Walking-1s pattern at every RAM address.

```
For each address Y from $0000 to $FFFF:
    For each bit position (0 through 7):
        Write pattern with single bit set (01, 02, 04, 08, 10, 20, 40, 80)
        Read back (using double-read technique)
        Compare: if mismatch, FAIL
```

**Walking-1s Pattern Sequence**:
```
  Pass 0: 00000001  ($01)
  Pass 1: 00000010  ($02)
  Pass 2: 00000100  ($04)
  Pass 3: 00001000  ($08)
  Pass 4: 00010000  ($10)
  Pass 5: 00100000  ($20)
  Pass 6: 01000000  ($40)
  Pass 7: 10000000  ($80)
```

**Why Walking-1s Catches Stuck Lines**:
- A stuck-at-0 line will fail when that bit is supposed to be 1
- A stuck-at-1 line will fail when that bit is supposed to be 0
- A bridged pair of lines will fail when only one of the pair should be set

**The ReadData Double-Read Technique**:
```asm
READDATA    EQU *
    LDA |sgdata     ; First read: flush stale latch
    LDA |sgdata     ; Second read: actual current data
    RTS
```

The Sound GLU data port may hold stale data from a previous access cycle. Reading twice ensures the address has been fully decoded and the correct RAM/register contents are latched. This is a hardware timing characteristic of the GLU-to-DOC interface.

**Setup**: The test uses RAM access without auto-increment (`$40` in control), manually setting the address for each location via `STY |sgaddrl`. Since Y is 16-bit, this writes both address bytes simultaneously.

---

### (b) RAM Address Test (doc_ram)

**Purpose**: Verify that all 16 address lines to sound RAM are independently decoded. This detects both opens (floating address line) and shorts (two address lines tied together).

**Algorithm**: Power-of-2 address probing with unique data.

```
For each address line N (bit 0 through bit 15):
    test_addr = (1 << N)
    1. Clear all 64KB of sound RAM to $00
    2. Write $A5 to address test_addr
    3. Scan all 64KB sequentially:
       - If $A5 found at test_addr: expected, continue scan
       - If $A5 found at any other address: ADDRESS FAULT
    4. Shift to next power-of-2
```

**How Shorts vs Opens Are Detected**:

```
Short between address lines A3 and A5:
  Write $A5 to address $0008 (bit 3 set)
  Due to short, also writes to $0028 (bits 3+5 set)
  Scan finds unexpected $A5 at $0028 --> FAIL

Open on address line A7:
  Write $A5 to address $0080 (bit 7 set)
  Due to open, line floats -- actual write goes to $0000
  Scan finds $A5 at wrong address --> FAIL
```

**Checking Logic Detail**:
```asm
RAMADDR2    EQU *
    INX             ; adjust for auto-inc address advance
    INX             ; (two bytes: addr was incremented by read)
    CPX |sgaddrl    ; is current scan addr = test addr?
    PHP
    DEX             ; restore X
    DEX
    PLP
    BEQ RamAddr3    ; if at test_addr, ignore (expected data)
```

The auto-increment feature advances the address pointer after each read. The code compensates for this by comparing the incremented address against the test address (which itself was incremented by the initial write).

---

### (c) Register Data Test (reg_data)

**Purpose**: Verify data line integrity to all DOC internal registers, respecting read-only constraints.

**Algorithm**: Walking-1s through each register, masked by the `DataMask` table.

```
For each DOC register address from $00 to $DF:
    mask = DataMask[address >> 5]
    If mask == $00: skip (register is read-only)
    For each bit position (0 through 7):
        test_data = (1 << bit) AND mask
        Write test_data to register
        Read back (double-read)
        Apply mask to read value
        Compare: if mismatch, FAIL
```

**Register Address Grouping**:

The DOC's 224 addressable registers (`$00`-`$DF`) are organized in groups of 32. The upper 3 bits of the register address select which group, and thus which mask entry applies:

```
Address bits:  7  6  5  4  3  2  1  0
               |__|__|
                  |
                  +-- Selects DataMask[0..7]
```

The conversion from register address to mask index:
```asm
LDA |sgaddrl        ; current register address
ROL a               ; shift upper bits down to positions 0-2
ROL a
ROL a
ROL a
AND #%00000111      ; isolate 3-bit index
TAX                 ; X indexes into DataMask table
```

---

### (d) Control Register Test (ctrl_reg)

**Purpose**: Verify that bit 6 of the Sound GLU control register correctly selects between DOC register space and sound RAM space. This ensures the two address spaces are independent.

**Algorithm**: Write unique values to the same address in each space, then verify independence.

```
 1. Set address pointer to $0000
 2. Select DOC registers (control bit 6 = 0)
 3. Write $A5 to DOC register $00
 4. Select Sound RAM (control bit 6 = 1)
 5. Write $5A to RAM address $0000
 6. Switch back to DOC registers
 7. Read DOC register $00: must be $A5
 8. Switch to Sound RAM
 9. Read RAM $0000: must be $5A
```

**Why Complementary Patterns ($A5/$5A)**:
```
  $A5 = 10100101
  $5A = 01011010
```
These are bitwise complements. If the control register fails to properly select between DOC and RAM, both reads would return the same value -- but $A5 and $5A can never be confused with each other, guaranteeing detection of a select failure regardless of which space is actually being accessed.

---

### (e) Functional Sound Test (doc_sound_tst)

**Purpose**: Verify that the DOC can actually play waveforms and generate interrupts. This is the only test that exercises the chip's primary function (audio synthesis).

**Algorithm**: Start all 32 oscillators with a sawtooth waveform; each should play through the table, encounter the implicit halt point, and generate an IRQ. Count interrupts to verify all 32 oscillators function.

**Detailed Flow**:

```
doc_sound_tst
    |
    +-- doc_init()              Reset DOC to known state
    +-- make_waves()            Fill RAM with sawtooth pattern
    +-- Clear irq_counter       Reset interrupt count to 0
    +-- Clear fail_timer        Reset timeout watchdog
    +-- Set osc_busy = 32       32 oscillators to start
    +-- Install doc_irq         Point IRQ vector at handler
    +-- CLI                     Enable CPU interrupts
    |
    +-- reg_init(volume=$80)    Set all volumes to mid-level
    |   (X=$40, Y=$20)         Registers $40-$5F, 32 of them
    |
    +-- Start oscillators:      Write frequency $08 to regs $20+
    |   For osc 0 through 31:
    |       write_reg(A=$08+N, X=$20+N)
    |       [Each oscillator begins playing]
    |
    +-- Main polling loop:
    |   +-- Check osc_busy flag
    |   |   (set by main, cleared by IRQ handler)
    |   +-- Check irq_counter >= 32?
    |   |       YES --> SUCCESS (carry clear)
    |   |       NO  --> Start next oscillator
    |   +-- Decrement fail_timer (16-bit)
    |   |       If zero --> TIMEOUT (error $05)
    |   +-- Loop back
    |
    +-- Restore system volume
    +-- Return with carry status
```

**Expected Behavior Timeline**:

```
Time -->

Osc 0:  [start]----[playing sawtooth]----[hits $00]--[HALT]--[IRQ]
Osc 1:  ........[start]----[playing]----[hits $00]--[HALT]--[IRQ]
Osc 2:  ................[start]----[playing]----[HALT]--[IRQ]
  ...
Osc 31: ........................................[start]--[HALT]--[IRQ]

IRQ Counter: 0     1      2      3  ...  31     32 = SUCCESS
```

---

## Stack Frame Technique (DOC_EXEC)

### Stack Allocation Diagram

The DOC diagnostics use a stack-based "zero page" technique to create an isolated workspace. This avoids conflicts with other diagnostics or system code that may use fixed zero-page locations.

```
Before DOC_EXEC:               After stack frame setup:

  Stack Pointer (S) --+          S (new, 16 bytes lower)
                      |          |
                      |          +-- [16 bytes workspace]
                      v          |       Offset 0: irq_counter (2 bytes)
                   +------+      |       Offset 2: fail_timer  (2 bytes)
                   | ...  |      |       Offset 4: cycle_counter (2 bytes)
                   +------+      |       Offset 6: osc_busy    (2 bytes)
                                 |       Offset 8: TestData    (2 bytes)
                                 |       ...
                                 v
                              +------+
                              | PHB  |  Saved data bank
                              +------+
                              | PHD  |  Saved direct register
                              +------+
                              | ...  |  Previous stack contents
                              +------+
```

### Setup Code Explained

```asm
DOC_EXEC:
    CLC
    XCE                 ; Enter native mode (16-bit capable)
    REP #$30            ; m=0, x=0 (full 16-bit registers)
    PHB                 ; Save current data bank
    PHD                 ; Save current direct page register
    TSC                 ; A = current stack pointer
    SEC
    SBC #$10            ; Subtract 16: allocate 16 bytes on stack
    TCS                 ; S = new stack pointer (16 bytes lower)
    INC A               ; Point A to byte 0 of allocated space
    PHA
    PLD                 ; Direct register now points to our workspace
    PEA $0000           ; Push $00 twice for data bank
    PLB                 ; B = $00 (bank 0 for I/O access)
    PLB                 ; (PEA pushes 2 bytes, need 2 PLBs)
```

### Why This Approach

1. **Variable isolation**: Each invocation of DOC_EXEC gets its own workspace, preventing interference from other test routines
2. **Re-entrancy safe**: Multiple calls would each allocate independent storage
3. **No fixed addresses**: Unlike using absolute addresses in page zero or page three, the stack frame works regardless of system state
4. **Direct page access**: By setting the Direct Register (D) to point at the allocated space, zero-page addressing modes (`LDA dp`) access the local variables efficiently

### Local Variable Offsets

```
+--------+------------------+------+------------------------------------------+
| Offset | Name             | Size | Purpose                                  |
+--------+------------------+------+------------------------------------------+
|   0    | irq_counter      |  2   | Count of DOC interrupts received         |
|   2    | fail_timer       |  2   | Timeout watchdog (16-bit decrement)      |
|   4    | cycle_counter    |  2   | (Reserved for extended use)              |
|   6    | osc_busy         |  2   | Oscillator busy flag / active count      |
|   8    | TestData         |  2   | Temp for masked test pattern comparison  |
|  $07   | TheData          |  1   | Walking-1 pattern byte (shared zp $07)   |
+--------+------------------+------+------------------------------------------+
```

Note: `TheData` at offset `$07` is a pre-existing zero-page equate from the diagnostics framework (`THEDATA EQU $07`), used by the RAM and register data tests which operate in 8-bit mode with the direct page still set to the stack frame.

---

## Initialization (doc_init)

The `doc_init` routine places the DOC in a completely quiescent state. This is called before testing begins and again after testing completes (to silence any residual audio).

### Complete Reset Sequence

```
doc_init:
    |
    +-- Enable all 32 oscillators
    |   (Write 62 to register $E1)
    |   Value 62 = enable oscillators 0-31 (encoding: pairs - 1)
    |
    +-- Clear frequency registers $00-$5F (96 regs)
    |   (Frequency Low $00-$1F = 0, Freq High $20-$3F = 0,
    |    Volume $40-$5F = 0)
    |
    +-- Set table size/resolution $C0-$DF to $3F (32 regs)
    |   ($3F = 32KB buffer size, giving maximum table length)
    |
    +-- Set waveform pointers $80-$8F to $00 (osc 0-15)
    |   (First 16 oscillators point to base $0000)
    |
    +-- Set waveform pointers $90-$9F to $80 (osc 16-31)
    |   (Second 16 oscillators point to base $8000)
    |
    +-- Set control registers $A0-$BF to $01 (32 regs)
    |   ($01 = halted, no IRQ, free-run mode)
    |
    +-- Flush pending interrupts:
    |   Select DOC register mode, no auto-increment
    |   Point address to $E0 (IRQ register)
    |   Read register 34 times ($22 = 34 decimal)
    |
    +-- Increment clockctl (change border color as progress indicator)
    |
    +-- Return
```

### Why 34 Reads of the IRQ Register

The DOC interrupt register (`$E0`) uses a priority-encoded scheme. Reading it acknowledges the highest-priority pending interrupt and reveals the next one. With 32 oscillators potentially having pending interrupts from being enabled, we need at least 32 reads to clear all of them. The code reads 34 times (32 + 2 margin) to ensure complete flushing even if timing races cause an extra interrupt to latch during the flush sequence:

```asm
    LDX #$22            ; 34 decimal = $22 hex
@10:
    LDA |sgdata         ; Read IRQ register (acknowledges one interrupt)
    DEX
    BPL @10             ; Loop 35 times (0 through 34 inclusive = 35)
                        ; Actually BPL loops from $22 down to $00 = 35 reads
```

Note: `BPL @10` executes while X >= 0, so with X starting at `$22` (34), the loop runs 35 times (34, 33, ..., 1, 0) -- providing even more margin.

---

## Sawtooth Waveform (make_waves)

The `make_waves` routine fills all 64KB of sound RAM with a sawtooth waveform pattern that the functional test oscillators will play.

### Pattern Structure

```
Address: $0000  $0001  $0002  $0003  ... $00FE  $00FF  $0100  $0101 ...
Data:    $01    $01    $02    $03    ... $FE    $FF    $01    $01   ...
          ^      ^      ^      ^                              ^
          |      |      |      |                              |
     [replaced] [1]   [2]    [3]  ..ascending..         [replaced again]
```

The pattern is: `$01, $01, $02, $03, $04, ..., $FE, $FF`, repeating every 256 bytes throughout the entire 64KB.

### Why $00 Is Replaced With $01

```asm
@1:
    CMP #$00            ; check for zeroes
    BNE @2              ; write it if not zero
    INC A               ; make it a one (replace $00 with $01)
    STA sgdata          ; write to the ram
    DEX                 ; decrement the count
@2:
    STA sgdata          ; write to the ram
    INC A               ; next value
    DEX                 ; decrement count
    BNE @1              ; write 65536 patterns
```

A byte value of `$00` in the waveform table signals the oscillator to halt. If we wrote `$00` into the waveform, oscillators would halt immediately at the start of each 256-byte cycle instead of playing through the entire table. By replacing `$00` with `$01`:

1. Oscillators play through the full ascending ramp
2. They eventually wrap around due to table pointer overflow
3. The halt occurs predictably at the table boundary (based on table size register)

### How Oscillators Read Waveform Tables

```
  Oscillator N with:
    - Wave Pointer = $00 (or $80 for osc 16-31)
    - Table Size = $3F (32KB)
    - Frequency = $08

  Each sample clock:
    1. current_pos += frequency_register
    2. sample = SoundRAM[wave_pointer + (current_pos >> resolution_shift)]
    3. If sample == $00: HALT (and IRQ if enabled)
    4. Else: output sample * volume to DAC
```

The table size register (`$C0`-`$DF`) controls both the table length and resolution:

```
  Bits 5-3: Table size (power of 2, from 256 bytes to 32KB)
  Bits 2-0: Resolution (frequency shift amount)
  Bits 7-6: Bank select (for >32KB configurations)
```

With `$3F`, the table is 32KB and resolution is maximum, giving the oscillator the longest possible playback before wrapping and halting.

---

## Interrupt Handler (doc_irq)

The `doc_irq` routine is installed as the hardware interrupt vector during the functional test. It processes DOC oscillator halt interrupts.

### Handler Flow

```
doc_irq:
    |
    +-- Save A, X, P
    |
    +-- Read DOC IRQ register ($E0)
    |   via read_reg (X = $E0)
    |
    +-- Check bit 7 of IRQ register:
    |   Bit 7 = 1: NOT a sound interrupt (spurious)
    |       --> Branch to exit (@8)
    |   Bit 7 = 0: Valid sound interrupt
    |       --> Continue processing
    |
    +-- Extract oscillator number:
    |   ASL A    ; shift out bit 7
    |   LSR A    ; shift back (clears bit 7)
    |   LSR A    ; shift out bit 0 (unused)
    |   AND #$1F ; keep oscillator number (0-31)
    |
    +-- Reset fail_timer to 0 (interrupt received = not stuck)
    |
    +-- Halt the oscillator (without generating another IRQ):
    |   Register = oscillator_number + $A0 (control register base)
    |   Write $01 (halted, no IRQ enable)
    |
    +-- Increment irq_counter
    +-- Clear osc_busy flag (signal main loop)
    |
    +-- Restore P, X, A
    +-- CLC (indicate interrupt handled)
    +-- RTI
```

### DOC Interrupt Register Format ($E0)

```
  Bit:   7       6       5       4       3       2       1       0
       +-------+-------+-------+-------+-------+-------+-------+-------+
       |  IRQ  |                                               | Rsvd  |
       | Valid |          Oscillator Number (0-31)              |       |
       | 0=yes |                                               |       |
       +-------+-------+-------+-------+-------+-------+-------+-------+

  Bit 7: Interrupt status
       0 = Valid interrupt pending; bits 6-1 contain oscillator number
       1 = No interrupt pending (register contents invalid)

  Bits 6-1: Oscillator number (0-31) that caused the interrupt
  Bit 0: Reserved/unused
```

### Halt-Without-IRQ Write-Back

```asm
    CLC
    ADC #doc_control    ; A = oscillator_num + $A0
    TAX                 ; X = control register for this oscillator
    LDA #$01            ; $01 = halted, IRQ disabled
    JSR write_reg       ; stop this oscillator permanently
```

Writing `$01` (bit 0 set = halted, bit 3 clear = no IRQ) prevents the oscillator from re-triggering. If we wrote `$09` (halt + IRQ enable), reading the IRQ register might immediately re-assert the interrupt line.

### osc_busy Flag Coordination

The main loop and IRQ handler coordinate via the `osc_busy` flag:

```
Main Loop:                          IRQ Handler:

  osc_busy = $FF  (busy)            ...
  Start oscillator N                [oscillator halts]
  Poll: BIT osc_busy                [interrupt fires]
        BNE (wait)                    STZ osc_busy  (clear = done)
  [osc_busy cleared by IRQ]         ...
  Check irq_counter
  Start next oscillator
```

---

## Utility Routines

### reg_init: Bulk Register Writes

```
Input:  A = value to write to all registers
        X = first register number
        Y = count of consecutive registers

Action: Writes A to registers X, X+1, X+2, ..., X+Y-1
        Uses auto-increment mode for efficiency
```

```asm
REG_INIT:
    PHX                 ; save first register number
    PHP                 ; save processor status
    SEP #$30            ; force 8-bit mode
    STX |sgaddrl        ; set starting register address
    LDX #Doc_incr       ; DOC mode with auto-increment
    STX |sgcontrol      ; configure Sound GLU
@1:
    STA sgdata          ; write value to current register
    DEY                 ; decrement count
    BNE @1              ; loop until all written
    PLP                 ; restore processor status
    PLX                 ; restore X
    RTS
```

### read_reg: Single Register Read

```
Input:  X = register number to read

Output: A = register contents (after double-read)
```

### write_reg: Single Register Write

```
Input:  A = data to write
        X = register number

Action: Calls reg_init with Y=1 (single register)
        Preserves A and X
```

Note: `write_reg` switches to 16-bit mode internally (`REP #$30`) to call `reg_init` with Y as a 16-bit value of `$0001`. This is required because `reg_init` operates in its own forced 8-bit mode (via `SEP #$30`) and expects to be called with valid state.

### clrram: Zero All 64KB Sound RAM

```
Input:  (16-bit X mode required)

Action: Writes $00 to all 65,536 bytes of sound RAM
        Uses auto-increment mode
        Preserves X
```

```asm
CLRRAM:
    PHX                 ; save X
    LDX #0              ; counter = 65536 (wraps from 0)
    STZ |sgaddrl        ; address = $0000
    STZ |sgaddrh
CLRRAM0:
    STZ |sgdata         ; write $00 to current address
    DEX                 ; decrement 16-bit counter
    BNE clrram0         ; loop until wrap (65536 iterations)
    PLX
    RTS
```

---

## Error Codes

```
+------+-------------------------+-------------------------------------------+
| Code | Test                    | Meaning                                   |
+------+-------------------------+-------------------------------------------+
| $01  | ram_data                | Sound RAM data bus failure                |
|      |                         | (walking-1s mismatch at some location)    |
+------+-------------------------+-------------------------------------------+
| $02  | doc_ram                 | Sound RAM address bus failure              |
|      |                         | (data appeared at unexpected address)     |
+------+-------------------------+-------------------------------------------+
| $03  | reg_data                | DOC register data failure                 |
|      |                         | (register did not retain written pattern) |
+------+-------------------------+-------------------------------------------+
| $04  | ctrl_reg                | Sound GLU control register failure        |
|      |                         | (DOC/RAM select not independent)          |
+------+-------------------------+-------------------------------------------+
| $05  | doc_sound_tst           | Functional test timeout                   |
|      |                         | (oscillator did not halt/interrupt)       |
+------+-------------------------+-------------------------------------------+
```

Error codes are stored at `tst_status+3` with the test number `$0C` at `tst_status+0`:

```
tst_status layout:
  Byte 0: Test number ($0C = DOC diagnostics)
  Byte 1: $00 (cleared)
  Byte 2: $00 (cleared)
  Byte 3: Error sub-code ($01-$05, or $00 if pass)
```

---

## Timing Diagram: Functional Test Flow

```
Time ──────────────────────────────────────────────────────────────────────>

CPU:     [init] [make_waves] [set volumes] [start osc 0]        [start osc 1]
              |            |             |            |                |
              v            v             v            v                v
Sound RAM:   [filled with sawtooth pattern $01..$FF repeating]

Osc 0:   [halted]                       [RUNNING ~~~~~~~~~~~~> HALT]
                                          |  Playing sawtooth   |
                                          |  through 32KB table |
                                          |                     |
                                          |                     +---> IRQ fires
                                          |                           |
IRQ Handler:                                                     [read $E0]
                                                                 [halt osc 0]
                                                                 [irq_counter++]
                                                                 [osc_busy=0]

CPU:                                                             [sees osc_busy=0]
                                                                 [checks counter]
                                                                 [starts osc 1...]

Osc 1:                                                           [RUNNING ~~~> HALT]
                                                                              |
                                                                              IRQ
                                                                              |
                                                                         [irq_counter++]

... (repeats for all 32 oscillators) ...

Final:   irq_counter == 32?  YES --> CLC (success)
                              NO  --> fail_timer exhausted --> SEC, error $05
```

### Fail-Safe Timer Operation

The 16-bit `fail_timer` is decremented in the main polling loop while waiting for `osc_busy` to clear:

```asm
@5:
    REP #$20            ; 16-bit accumulator
    DEC fail_timer      ; decrement 16-bit timer
    SEP #$20            ; back to 8-bit
    BNE @6              ; if not zero, keep waiting
    LDX #$05            ; TIMEOUT -- error code $05
    SEC                 ; mark failure
```

The timer resets to `$0000` each time an interrupt arrives (in `doc_irq`). Thus, a timeout only occurs if NO interrupt fires for approximately 65,536 polling iterations. This provides a generous timeout while still catching a completely non-functional oscillator.

---

## Entry and Exit Protocol

### Entry Requirements

```
  Processor state:  e=0 (native mode)
                    m=0 (16-bit accumulator)
                    x=0 (16-bit index registers)
  All registers:    Preserved on exit
```

### Exit Protocol (EXIT_DOC_EXEC)

```asm
EXIT_DOC_EXEC:
    PHP                 ; save carry (pass/fail) on stack
    JSR doc_init        ; silence the DOC completely
    PLX                 ; carry status now in X
    TSC                 ; deallocate stack frame
    CLC
    ADC #$10            ; add back the 16 bytes
    TCS                 ; restore stack pointer
    PHX                 ; push carry status back
    PLP                 ; restore carry from status
    PLD                 ; restore original direct page
    PLB                 ; restore original data bank
    RTL                 ; long return to caller (test sequencer)
```

The careful save/restore of carry ensures the pass/fail status survives the stack frame cleanup and doc_init call.

---

## Historical Context

- **Ensoniq 5503 DOC**: Originally designed as the ES5503 for use in Ensoniq's professional synthesizers (Mirage, ESQ-1). Apple licensed a customized version for the IIGS, making it one of the first personal computers with hardware wavetable synthesis.

- **Origin**: The DOC diagnostics were added as test `$0C` to the Apple IIGS ROM diagnostic framework in 1986.

- **32 oscillators**: The full complement of 32 oscillators could generate complex multi-voice audio, enabling the IIGS to produce music quality approaching dedicated synthesizers of the era. Most contemporary personal computers were limited to simple beeps or 3-voice square wave generators.

- **Separate sound RAM**: The dedicated 64KB sound RAM (not shared with the CPU's address space) was an unusual design choice that prevented DMA contention between audio playback and CPU operations, ensuring glitch-free audio output.

- **Test philosophy**: The diagnostic progression (data bus -> address bus -> register -> control -> functional) follows classic hardware test methodology: verify the most fundamental paths first, building confidence that higher-level tests can trust lower-level hardware. A failing data bus test means register and functional tests are meaningless.