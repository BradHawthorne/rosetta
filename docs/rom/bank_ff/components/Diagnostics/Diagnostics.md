# Apple IIGS Diagnostics Documentation

| Property | Value |
|----------|-------|
| Component | Apple IIGS Diagnostics Documentation |
| ROM Versions | 2.0 (Feb 1987) |
| ROM Region | Power-On Self Test (POST) |
| Address Range | $FF6400 - $FF75FF |
| Size | 4,608 bytes |


ROM Address: $FF6400 - $FF7BFF (~6KB)
Version: 2.0 (Feb 1987)

## Overview

The Apple IIGS ROM Diagnostics provide comprehensive hardware testing for both **Burn-In** (manufacturing) and **Self-Test** (user) modes. The diagnostics test all major subsystems including RAM, ROM, I/O controllers, and sound hardware.

## Memory Layout

### ROM Code ($FF6400-$FF7BFF)

| Address Range | Size | Function | Description |
|---------------|------|----------|-------------|
| $FF6400-$FF6402 | 3 | Jump | BRA to sequencer (skip table) |
| $FF6403-$FF6420 | 30 | TST_TAB | Test pointer table |
| $FF6421-$FF67FF | ~1000 | ROM.SEQ | Test sequencer code |
| $FF6800-$FF6FFF | 2048 | DIAG.TESTS | Individual test routines |
| $FF7000-$FF7BFF | 3072 | DOC.TESTS | Sound/DOC diagnostics |

## Entry Points

### Main Entry

**DIAGNOSTICS** ($FF6400) - Called from Monitor reset handler
```
Entry:  Native mode, interrupts disabled
Exit:   Does not return (STP or loops)
```

The diagnostics are entered automatically when:
- DIAGTYPE pin indicates Burn-In mode
- Open-Apple + Control + Reset in some configurations

### External Sequencer Entry

**EXT_SEQ** - Allows external software to run selected tests
```
Entry:  Native 16-bit mode
        C = test mask (16-bit, each bit enables one test)
Exit:   Does not return normally
```

## Test Pointer Table (TST_TAB)

| Index | Test | Pointer Target |
|-------|------|----------------|
| 1 | ROM_CHECKSUM | $FC/$FD/$FE/$FF checksum |
| 2 | MOVIRAM | Moving inversions RAM |
| 3 | SOFT_SW | Softswitch/STATEREG |
| 4 | RAM_ADDR | RAM addressing |
| 5 | FPI_SPEED | Fast/slow speed |
| 6 | SER_TST | Serial Z8530 |
| 7 | CLOCK | Real time clock |
| 8 | BAT_RAM | Battery RAM |
| 9 | FDB | Front Desk Bus |
| 10 | SHADOW_TST | Shadow register |
| 11 | CUSTOM_IRQ | Interrupts |
| 12 | DOC_EXEC | Sound/DOC |

## Operating Modes

### Burn-In Mode

Factory testing mode activated when DIAGTYPE signal is low:

1. **Initialization**
   - Read NVR for test configuration
   - Verify "KRG" signature in VALID_CHK
   - Load BI_ALT_MASK for test selection
   - Load CYCLES_MAX for iteration count

2. **Execution**
   - Run all enabled tests
   - Track pass/fail in BI_STATUS
   - Increment BI_COUNTER each cycle
   - Record first/last fail cycle

3. **Completion**
   - Write status to NVR
   - Set POWER_OFF annunciator
   - Execute STP instruction

### Self-Test Mode

User diagnostic mode (DIAGTYPE high):

1. **Initialization**
   - Use SELF_MASK for test selection
   - Clear $E00800-$E0BFFF and $E10800-$E1BFFF

2. **Execution**
   - Run all enabled tests
   - Display progress via border color changes
   - Show test number on screen

3. **Pass Completion**
   - Display "System Good"
   - Generate 1 KHz tone
   - Wait for Open-Apple to restart

4. **Fail Completion**
   - Display "System Bad: AABBCCDD"
   - Send status to serial port 1 at 1200 baud
   - Generate 6 KHz tone
   - Halt

## Individual Tests

### Test 1: ROM Checksum (ROM_CHECKSUM)

Verifies integrity of ROM banks $FC, $FD, $FE, $FF.

**Algorithm:**
1. First run register-based RAM test (DoZPageInd)
2. Calculate 16-bit sum of each 64KB bank
3. Combine checksums; result must equal $1234

**Error Codes:**
- BBCC = calculated checksum (should be $1234)
- DD = $01 if RAM error prevented test

### Test 2: Moving Inversions RAM (MOVIRAM)

Tests RAM data integrity using moving inversions pattern.

**Algorithm:**
1. Test banks $00, $01, $E0, $E1
2. For each bank, test $0400-$BFFF and LC $D000-$FFFF
3. Write patterns, read back, verify
4. Test expansion RAM ($02-$0F) on Gyro systems

**Patterns:** $00, $FF, alternating bits

**Error Codes:**
- BB = failed bank
- CC = failed bit position

### Test 3: Softswitch (SOFT_SW)

Tests Mega II softswitches and STATEREG register.

**Algorithm:**
1. For each softswitch pair (set/clear):
   - Set the switch
   - Verify read switch returns correct state
   - For STATEREG-linked switches:
     - Verify STATEREG bit matches
     - Test TRB/TSB operations
   - Clear the switch
   - Verify cleared state

**Tested Switches:**
- INTC3ROM/SLOTC3ROM
- 80COL
- TEXT/MIX
- HIRES
- ALTCHAR
- 80VID
- ALTZP (STATEREG bit 7)
- PAGE2 (STATEREG bit 6)
- RAMRD (STATEREG bit 5)
- RAMWRT (STATEREG bit 4)
- LCBNK2 (STATEREG bit 3)
- LCRAM (STATEREG bit 2)
- ROMBANK (STATEREG bit 1)
- CXROM (STATEREG bit 0)

### Test 4: RAM Address (RAM_ADDR)

Tests RAM address line uniqueness.

**Algorithm:**
1. Write unique pattern (address + bank) to each location
2. Read back and verify no aliasing
3. Test banks $00, $01, $E0, $E1
4. Test expansion banks on Gyro systems

**Error Codes:**
- BB = failed bank
- CC/DD = failed address

### Test 5: FPI Speed (FPI_SPEED)

Verifies CPU speed switching works correctly.

**Algorithm:**
1. Enable fast mode (CYAREG bit 7)
2. Count VERTCNT changes in loop
3. Verify count within FAST_LIM range
4. Enable slow mode (CYAREG = 0)
5. Count VERTCNT changes
6. Verify count within SLOW_LIM range

**Error Codes:**
- BB = $01: stuck slow mode
- BB = $02: stuck fast mode
- CC = measured speed value

### Test 6: Serial (SER_TST)

Tests Z8530 SCC chip functionality.

**Sub-tests:**
1. **SCCRegRW** - Register read/write test
   - Test WR2, WR12, WR13, WR15 for both channels
2. **BaudIRQ** - Baud rate generator interrupt (optional)
   - Verify zero-count interrupts
3. **IntLoop** - Internal loopback test
   - Send/receive data through internal loopback
   - Verify data integrity

**Error Codes:** See EQUATES.md for full list

### Test 7: Clock (CLOCK)

Tests real-time clock register read/write.

**Algorithm:**
1. Save current time
2. Write test pattern ($0001) to clock
3. Shift bit through all 32 positions
4. Verify each write reads back correctly
5. Restore original time

**Error Codes:**
- BB = bit position that failed
- DD = $01 if tool error

### Test 8: Battery RAM (BAT_RAM)

Tests battery-backed RAM integrity.

**Sub-tests:**
1. **Address Uniqueness** - Each byte gets unique value (its address)
2. **Pattern Test** - Test with $AA, $55, $00, $FF, $CC, $33

**Algorithm:**
1. Save current NVR to BRAM_TEMP
2. Run address test
3. Run pattern tests (6 patterns)
4. Restore NVR from BRAM_TEMP

**Error Codes:**
- BB = $01: address test failed, CC = address
- BB = $02: pattern test failed, CC = pattern, DD = address

### Test 9: FDB (Front Desk Bus)

Tests ADB keyboard microcontroller ROM.

**Algorithm:**
1. Read keyboard micro version
2. Determine ROM range based on version (GS vs Gyro)
3. Read entire FDB ROM into FDB_BUF
4. Calculate checksum
5. Compare against FDB_REV2 ($F772) or FDB_REV3 ($2672)

**Error Codes:**
- BBCC = calculated checksum
- DD = $01 if tool error

### Test 10: Shadow (SHADOW_TST)

Tests shadow register memory mapping.

**Algorithm:**
1. **Text Page 1 Test:**
   - Write pattern to banks $00/$01
   - Inhibit shadowing (SHADOW bit 0)
   - Write different pattern
   - Verify banks $E0/$E1 have original pattern
2. **Text Page 2 Test (Gyro only):**
   - Similar test for $0800-$0BFF
3. **CYAREG POC Test (Gyro only):**
   - Verify Power-On-Clear bit is read/writable

**Error Codes:**
- $01 = Page 1 error
- $02 = Page 2 error
- $03 = FDB call error
- $04 = CYAREG POC bit error

### Test 11: Interrupts (CUSTOM_IRQ)

Tests Mega II and VGC interrupt generation.

**Sub-tests:**
1. **MEGATstIRQ** - Mega II interrupts
   - VBL (vertical blank) interrupt
   - 1/4 second interrupt
2. **VGCTstIRQ** - VGC interrupts
   - 1 second interrupt
   - Scan line interrupts (if VGC_SWITCH enabled)

**Algorithm:**
1. Install custom IRQ handler
2. Enable specific interrupt
3. Wait for interrupt with timeout
4. Verify interrupt flag and source
5. Restore original IRQ handler

**Error Codes:** See EQUATES.md for full list

### Test 12: Sound/DOC (DOC_EXEC)

Tests Ensoniq DOC sound chip and Sound GLU.

**Sub-tests:**
1. **ram_data** - DOC RAM data lines
2. **doc_ram** - DOC RAM address lines
3. **reg_data** - DOC register data lines
4. **ctrl_reg** - Sound GLU control register
5. **Doc_sound_tst** - Functional sound test

**Functional Test Algorithm:**
1. Initialize DOC to known state
2. Create sawtooth waveform in RAM
3. Enable all 32 oscillators
4. Verify each generates interrupt
5. Verify all 32 oscillators function

**Error Codes:**
- $01 = RAM data test fail
- $02 = RAM address test fail
- $03 = Register data test fail
- $04 = Control register test fail
- $05 = Sound IRQ timeout

## Sequencer Flow

```
ST_SEQ_B
   │
   ├─► SEI (disable interrupts)
   │
   ├─► Clear banks $E0/$E1 ($800-$BFFF)
   │
   ├─► Install TST_DEATH_MGR
   │
   ├─► Check DIAGTYPE
   │   ├─► In Burn-In? → RD_BI_NVR → validate → EXT_SEQ
   │   └─► Self-Test? → SELF_TST → EXT_SEQ
   │
   └─► EXT_SEQ:
       │
       ├─► Initialize test mask and count
       │
       └─► NXT_TST loop:
           │
           ├─► Reset stack, clear status
           │
           ├─► DO_TEST: Check mask bit
           │   ├─► Bit clear → Skip (CLC)
           │   └─► Bit set → JMP (TST_PTR)
           │
           ├─► Test returns with carry:
           │   ├─► CLC → TEST_PASS
           │   └─► SEC → TST_FAIL
           │
           ├─► TST_FAIL:
           │   ├─► Print status on screen
           │   ├─► In BI → FAIL_BI_CONT (continue)
           │   └─► Self → FAIL_SELF (halt with tone)
           │
           ├─► TEST_PASS:
           │   └─► DEC TST_COUNT; if not zero → NXT_TST
           │
           └─► END_TST_SEQ:
               ├─► In BI → check cycle count → NXT_BI_CYCLE or FIN_CYCLES
               └─► Self → PASS_SELF_STOP88 (tone + "System Good")
```

## Output Methods

### Screen Output

- 40-column text mode
- Border color changes with each test
- Status display: "AABBCCDD" at line 24
- Pass message: "System Good"
- Fail message: "System Bad: AABBCCDD"

### Serial Output

On failure, sends status to Port 1 at 1200 baud:
```
*AABBCCDD<CR><LF>
```

### Annunciators

| Signal | Pass | Fail |
|--------|------|------|
| AN0 (PASS_LED) | Set | Clear |
| AN1 (POWER_OFF) | Set (done) | Set (done) |
| Disk Phase 1 | High | Low |
| Disk Phase 2 | Low (done) | Low (done) |

## Audio Feedback

| Condition | Frequency | Duration |
|-----------|-----------|----------|
| Pass | 1 KHz | Continuous |
| Fail | 6 KHz | Continuous |

## Death Manager

The diagnostics install a custom death manager at TST_DEATH_MGR that:
1. Resets stack pointer
2. Records current test in TST_STATUS
3. Sets DD = $01 (death manager called)
4. Jumps to TST_FAIL

This catches tool errors during tests.

## Conditional Assembly Options

| Option | Default | Description |
|--------|---------|-------------|
| BAUD_SWITCH | 0 | Include baud rate IRQ test |
| VGC_SWITCH | 0 | Include scan line IRQ test |
| SEQ_DEBUG | 0 | Use SW2 instead of DIAGTYPE |
| CHECKSUM | 1 | Perform ROM checksum test |
| USE_FDB_TOOL | 0 | Use bank $FF FDB tool code |

## Bank Tables

### RAM Banks Tested

| Index | Bank | Description |
|-------|------|-------------|
| 0 | $00 | Main bank 0 |
| 1 | $01 | Main bank 1 |
| 2 | $E0 | I/O bank 0 |
| 3 | $E1 | I/O bank 1 |
| 4+ | $02-$0F | Expansion (Gyro only) |

## Gyro (IIgs+) Detection

The diagnostics detect Gyro systems by checking keyboard micro version:
- Version < 6: Original IIgs
- Version >= 6: Gyro (expanded RAM testing, text page 2 shadow test)

## References

- Apple IIGS Hardware Reference
- Zilog Z8530 SCC Technical Manual