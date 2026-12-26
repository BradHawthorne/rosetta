# Apple IIGS Diagnostics Equates

| Property | Value |
|----------|-------|
| Component | Apple IIGS Diagnostics Equates |
| Source Files | `GSFirmware/Diagnostics/DIAG.MACROS.aii` |
| Address Range | $FF6400 - $FF75FF |
| Size | 4,608 bytes |


Source: `GSFirmware/Diagnostics/DIAG.MACROS.aii`

## Burn-In Annunciator Signals

The diagnostics use game I/O and disk port signals for status indication.

### Game I/O ($C05x)

| Address | Name | Description |
|---------|------|-------------|
| $C058 | CLRAN0 | Clear AN0 (FAIL_LED) |
| $C059 | SETAN0 | Set AN0 (PASS_LED) |
| $C05A | CLRAN1 | Clear AN1 (POWER_ON - test in progress) |
| $C05B | SETAN1 | Set AN1 (POWER_OFF - test complete) |

### Disk Port Phases (Cork FST)

| Address | Name | Description |
|---------|------|-------------|
| $C0E2 | FAIL_LEDD | Phase 1 low (fail) |
| $C0E3 | PASS_LEDD | Phase 1 high (pass) |
| $C0E4 | POWER_OND | Phase 2 high (test in progress) |
| $C0E5 | POWER_OFFD | Phase 2 low (test complete) |

### Button Inputs

| Address | Name | Description |
|---------|------|-------------|
| $C062 | BUTN0/SELF | Self test flag (high = self-test mode) |
| $C063 | BUTN1 | Button 1 |
| $C046 | DIAGTYPE | Burn-In connector (MSB=0: in Burn-In) |

## Annunciator Truth Table

### LED Status

| AN0 | AN1 | Mode |
|-----|-----|------|
| 1 | 0 | Passed last cycle, continue |
| 0 | 0 | Failed last cycle, continue |
| 1 | 1 | Pass, ready to power down |
| 0 | 1 | Fail, ready to power down |

### Switch Configuration

| DIAGTYPE* | SW0 | SW1 | Mode |
|-----------|-----|-----|------|
| 0 | 0 | 0 | Normal Power Up |
| 0 | 0 | 1 | Control Panel |
| 0 | 1 | 0 | Cold Restart |
| 0 | 1 | 1 | Self Diagnostic, no NVR write |
| 1 | 0 | X | BI Diagnostic 1, write NVR |
| 1 | 1 | X | Self Diagnostic, no NVR write |

*DIAGTYPE is active low (MSB=0 means high on connector)

## Test Mask Bits

Each bit enables/disables a test in the 16-bit test mask.

| Bit | Test | Description |
|-----|------|-------------|
| 0 | ROM Checksum | Bank $FC/$FD/$FE/$FF checksums |
| 1 | Moving Inversions | RAM data pattern test |
| 2 | Softswitch | Mega II & STATEREG test |
| 3 | RAM Address | RAM addressing uniqueness |
| 4 | FPI Speed | Fast/slow mode verification |
| 5 | Serial | Z8530 SCC internal loopback |
| 6 | Clock | Real Time Clock R/W |
| 7 | Battery RAM | NVR read/write test |
| 8 | FDB | Front Desk Bus/ADB test |
| 9 | Shadow | Shadow register test |
| 10 | Interrupts | Mega II & VGC IRQ test |
| 11 | Sound | DOC & Sound GLU test |
| 12-15 | (reserved) | Unused |

### Default Masks

| Name | Value | Description |
|------|-------|-------------|
| BI_MASK | $FFFF | Tests to run in Burn-In with BTN0=1 |
| SELF_MASK | $FFFF | Tests to run in self test |
| BI_SELF_MASK | $FF3F | Tests to run in BI with BTN0=0 |

## Zero Page Variables ($10-$FF)

### Diagnostic Zero Page

| Address | Name | Size | Description |
|---------|------|------|-------------|
| $10 | BAT_RAM_PTR | 4 | Battery RAM routine pointer |
| $F9 | ZP_PNTR | 2 | Zero page pointer |
| $FB | TST_PTR | 2 | Test routine pointer |
| $FD | CHK_BEG | 2 | Checksum start address |

### RAM Test Variables

| Address | Name | Description |
|---------|------|-------------|
| $04 | LOC | RAM test indirect pointer (4 bytes) |
| $07 | THEDATA | Test data pattern |
| $09 | MOD~ | Modulo counter |
| $0B | FLIP | Flipped pattern |
| $F0 | RAMBANK | RAM bank under test |
| $F2 | RAMENDADDR | RAM end address |
| $F4 | RAMBEGADDR | RAM begin address |

### Serial Test Variables

| Address | Name | Description |
|---------|------|-------------|
| $3B | CHBINDEX | SCC Channel B index |
| $3C | CHAINDEX | SCC Channel A index |
| $BE | ZER1 | Zero count reference 1 |
| $E2 | ZER2 | Zero count reference 2 |
| $FF | LIMIT | Tolerance limit |

## Bank $00 Variables ($300-$0FFF)

### NVR Image Area ($300)

| Address | Name | Size | Description |
|---------|------|------|-------------|
| $0300 | NVR_BEG | - | Non-volatile RAM image start |
| $0300 | BI_STATUS | 4 | Test results (4 bytes) |
| $0304 | BI_FAILMASK | 2 | OR of all failed tests |
| $0306 | BI_COUNTER | 2 | Cycle count done |
| $0308 | BI_PASSES | 2 | Number of passed cycles |
| $030A | BI_FIRSTF | 2 | Counter at first fail |
| $030C | BI_LASTF | 2 | Counter at last fail |
| $030E | CYCLES_MAX | 2 | Max cycles to run in BI |
| $0310 | VALID_CHK | 3 | 3-byte signature "KRG" |
| $0313 | BI_ALT_MASK | 2 | Alternate test mask from PreBI |
| $0315 | NVR_END | - | End of NVR image |

### Test Status Variables

| Address | Name | Size | Description |
|---------|------|------|-------------|
| $0315 | TST_STATUS | 6 | Current test status |
| $0316 | ERRCODE1 | 1 | Error code byte 1 |
| $0317 | ERRCODE2 | 1 | Error code byte 2 |
| $031B | BI_FAIL | 2 | True if any test fails in BI |
| $031D | ST_FAIL | 2 | True if test fails in self-test |
| $031F | TST_MASK | 2 | Test mask (what tests to run) |
| $0321 | CYCLE_COUNT | 2 | BI cycle counter |
| $0323 | TST_COUNT | 2 | Test counter for sequencer |
| $0325 | NO_TESTS | 2 | Total number of tests |
| $0327 | CUR | 2 | Cursor for ROM_COUT |
| $0329 | PORT_ON | 2 | Enable serial port output |
| $032B | KEY_VERSION | 2 | Keyboard micro version |

### Work Buffers

| Address | Name | Size | Description |
|---------|------|------|-------------|
| $0800 | BRAM_TEMP | 256 | Battery RAM contents backup |
| $0900 | BRAM_WORK | 256 | Battery RAM work area |
| $0A00 | BRAM_WORK1 | 256 | Battery RAM work area 2 |
| $0B00 | FDB_BUF | 4096 | FDB ROM read buffer |

### Serial Test Counters ($0800)

| Address | Name | Description |
|---------|------|-------------|
| $0800 | CNT1 | Counter 1 |
| $0801 | CNT2 | Counter 2 |
| $0802 | CNT3 | Counter 3 |
| $0803 | CNT4 | Counter 4 |
| $0804 | STCNT1 | Saved counter 1 |
| $0805 | STCNT2 | Saved counter 2 |
| $0806 | STCNT3 | Saved counter 3 |
| $0807 | STCNT4 | Saved counter 4 |
| $0809 | SERIRQCNT | Serial IRQ counter |
| $080A | CHHSK | Channel handshake |
| $080B | CHDTR | Channel DTR |
| $080C | DATA | Data byte |
| $080D | REGNO | Register number |
| $080E | SERMASK | Serial mask |
| $080F | MASKDATA | Masked data |

### Interrupt Test Variables ($7000)

| Address | Name | Description |
|---------|------|-------------|
| $7000 | CUSIRQCNT | Custom IRQ counter |
| $7002 | CUSIRQSTS | Custom IRQ status |
| $7004 | CUSLINENO | Scan line number |
| $7006 | CUSIRQSRCE | IRQ source |
| $7008 | IRQTEMP1 | IRQ temp 1 |
| $700A | IRQTEMP2 | IRQ temp 2 |
| $700C | IRQTEMP3 | IRQ temp 3 |

## Error Codes

### Error Message Format

Display: "System Bad: AABBCCDD"
- AA = Test number that failed
- BB = Error code 1 (test-specific)
- CC = Error code 2 (test-specific)
- DD = Error code 3 (test-specific)

### Test-Specific Error Codes

#### ROM Checksum (Test $01)
| BB/CC | DD | Description |
|-------|-----|-------------|
| checksum | $00 | Failed checksum value |
| checksum | $01 | RAM error prevented test |

#### Moving Inversions RAM (Test $02)
| BB | CC | Description |
|----|-----|-------------|
| bank | bit | Failed bank and bit position |

#### Softswitch (Test $03)
| BB | CC | Description |
|----|-----|-------------|
| STATEREG bit | softswitch addr | Failed switch address |

#### RAM Address (Test $04)
| BB | CC | Description |
|----|-----|-------------|
| bank | address | Failed bank and address |

#### FPI Speed (Test $05)
| BB | CC | Description |
|----|-----|-------------|
| $01 | value | Stuck slow mode |
| $02 | value | Stuck fast mode |

#### Serial (Test $06)
| Code | Description |
|------|-------------|
| $01 | Register R/W fail |
| $02 | Baud IRQ timeout 1 |
| $03 | Baud IRQ timeout 2 |
| $04 | Bad crystal timing |
| $05 | Tx buffer not empty |
| $06 | All sent status fail |
| $07 | Rx char not available |
| $08 | Bad data loopback |
| $09 | Frame/overrun/parity error |

#### Clock (Test $07)
| BB | DD | Description |
|----|-----|-------------|
| error | $00 | Clock bit R/W fail |
| error | $01 | Tool error |

#### Battery RAM (Test $08)
| BB | CC | DD | Description |
|----|-----|-----|-------------|
| $01 | addr | - | Address test fail |
| $02 | pattern | addr | Pattern test fail |

#### FDB (Test $09)
| BB/CC | DD | Description |
|-------|-----|-------------|
| checksum | $00 | ROM checksum fail |
| error | $01 | Tool error |

#### Shadow (Test $0A)
| Code | Description |
|------|-------------|
| $01 | Text page 1 error |
| $02 | Text page 2 error |
| $03 | FDB call error |
| $04 | CYAREG POC bit error |

#### Interrupts (Test $0B)
| Code | Description |
|------|-------------|
| $01 | VBL IRQ timeout |
| $02 | VBL IRQ flag error |
| $03 | 1/4 sec IRQ timeout |
| $04 | 1/4 sec IRQ flag error |
| $05 | 1 sec IRQ timeout |
| $06 | 1 sec IRQ flag error |
| $07 | Scan line IRQ timeout |
| $08 | Scan line IRQ flag error |

#### Sound/DOC (Test $0C)
| Code | Description |
|------|-------------|
| $01 | RAM data test fail |
| $02 | RAM address test fail |
| $03 | Register data test fail |
| $04 | Control register test fail |
| $05 | Sound IRQ timeout |

## Sound GLU Registers

| Address | Name | Description |
|---------|------|-------------|
| $C03C | SGCONTROL | Sound GLU control register |
| $C03D | SGDATA | Sound GLU data register |
| $C03E | SGADDRL | Sound GLU address low |
| $C03F | SGADDRH | Sound GLU address high |

### SGCONTROL Bits

| Bit | Description |
|-----|-------------|
| 0-3 | System volume setting |
| 4 | Reserved |
| 5 | Address mode: 0=hold, 1=increment |
| 6 | Device select: 0=DOC, 1=RAM |
| 7 | Busy bit: 1=busy, 0=free |

### DOC Control Values

| Value | Name | Description |
|-------|------|-------------|
| $04 | DOC_NO_INC | DOC select, no auto-increment, vol=4 |
| $24 | DOC_INCR | DOC select, auto-increment, vol=4 |
| $64 | RAM_INCR | RAM select, auto-increment, vol=4 |

## DOC Registers

| Offset | Name | Description |
|--------|------|-------------|
| $00-$1F | DOC_FREQL | Frequency low (32 oscillators) |
| $20-$3F | DOC_FREQH | Frequency high (32 oscillators) |
| $40-$5F | DOC_VOLUME | Volume (32 oscillators) |
| $60-$7F | DOC_WAVE_DATA | Waveform data (read-only) |
| $80-$9F | DOC_WAVE_PTR | Waveform table pointer |
| $A0-$BF | DOC_CONTROL | Control register |
| $C0-$DF | DOC_BANK_RES | Bank, table size, resolution |
| $E0 | DOC_IRQ_REG | Oscillator interrupt register |
| $E1 | DOC_OSC_ENB | Oscillator enable register |
| $E2 | DOC_AD_CONV | A/D converter |

## FDB (Front Desk Bus) Equates

### FDB ROM Addresses

| Name | Value | Description |
|------|-------|-------------|
| FDB_ROM_GYRO_A | $1000 | Start of ROM in Gyro micro |
| FDB_ROM_B | $1400 | Start of ROM in GS micro |
| FDB_ROM_E | $1FFF | End of ROM |

### FDB ROM Checksums

| Name | Value | Description |
|------|-------|-------------|
| FDB_REV1 | $3DE6 | No longer supported |
| FDB_REV2 | $F772 | GS keyboard micro |
| FDB_REV3 | $2672 | Gyro keyboard micro |

### FDB Tool Table

| Name | Value | Description |
|------|-------|-------------|
| RD_KEY_DATA | $8028 | Read key data tool |
| FDB_TOOL_ADDR | $802C | FDB tool entry |

## Speed Test Limits

| Name | Value | Description |
|------|-------|-------------|
| FAST_LIM | $191A | Fast mode speed limits |
| SLOW_LIM | $0C0D | Slow mode speed limits |

## Shadow Test Patterns

| Name | Value | Description |
|------|-------|-------------|
| SHADPATT1 | $5A5A | Shadow test pattern 1 |
| SHADPATT2 | $A5A5 | Shadow test pattern 2 |
| SHDLENGHT | $0400 | Shadow test length |

## Serial Port Configuration

### Port Parameters (for Port 1 output)

| Offset | Value | Description |
|--------|-------|-------------|
| 0 | $00 | Printer device |
| 1 | $00 | Unlimited line length |
| 2 | $00 | Don't delete first LF |
| 3 | $01 | Add LF after CR |
| 4 | $00 | No echo |
| 5 | $00 | No buffering |
| 6 | $07 | 1200 baud |
| 7 | $06 | 8 data bits, 1 stop bit |
| 8 | $02 | No parity |
| 9 | $01 | DCD handshake |
| 10 | $01 | DSR handshake |
| 11 | $00 | No XON/XOFF |

## Battery RAM Equates

| Name | Value | Description |
|------|-------|-------------|
| NVR_FREE | $0361 | Start of free battery RAM space |
| EXMEMCMD | $38 | Extended memory command |

## System Vectors

| Address | Name | Description |
|---------|------|-------------|
| $E10010 | IRQ_VECTOR | Master interrupt vector |
| (varies) | INTMGRV | Interrupt manager vector |
| (varies) | SYSDMGRV | System death manager vector |

## Processor Mode Macros

| Macro | Description |
|-------|-------------|
| NTV | Native mode (CLC; XCE) |
| NTV16 | Native 16-bit (CLC; XCE; REP #$30) |
| EML | Emulation mode (SEC; XCE) |
| DATA16 | 16-bit data (REP #$30) |
| DATA8 | 8-bit data (SEP #$30) |
| IND16 | 16-bit index (REP #$10) |
| IND8 | 8-bit index (SEP #$10) |
| MEM16 | 16-bit memory (REP #$20) |
| MEM8 | 8-bit memory (SEP #$20) |
| SLOW | Slow mode (STZ CYAREG) |
| FAST | Fast mode (LDA #$80; STA CYAREG) |

## References

- GSFirmware/Diagnostics/DIAG.MACROS.aii
- GSFirmware/Diagnostics/DIAG.aii
- Apple IIGS Hardware Reference