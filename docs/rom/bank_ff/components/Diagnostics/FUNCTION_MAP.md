# Apple IIGS Diagnostics Function Map

| Property | Value |
|----------|-------|
| Component | Apple IIGS Diagnostics Function Map |
| Source Files | `GSFirmware/Diagnostics/` |
| Address Range | $FF6400 - $FF75FF |
| Size | 4,608 bytes |


Source: `GSFirmware/Diagnostics/`
ROM Base Address: $FF6400

## Entry Points

| Label | Address | Description |
|-------|---------|-------------|
| DIAGNOSTICS | $FF6400 | Main entry point |
| TST_TAB | $FF6403 | Test pointer table |
| EXT_SEQ | +$0150 | External sequencer entry |

## Test Pointer Table (TST_TAB)

| Index | Offset | Target | Description |
|-------|--------|--------|-------------|
| 1 | +$03 | ROM_CHECKSUM | 128K ROM checksum |
| 2 | +$05 | MOVIRAM | Moving inversions RAM |
| 3 | +$07 | SOFT_SW | Softswitch/STATEREG |
| 4 | +$09 | RAM_ADDR | RAM addressing |
| 5 | +$0B | FPI_SPEED | FPI fast/slow speed |
| 6 | +$0D | SER_TST | Serial Z8530 |
| 7 | +$0F | CLOCK | Real time clock |
| 8 | +$11 | BAT_RAM | Battery RAM |
| 9 | +$13 | FDB | Front Desk Bus |
| 10 | +$15 | SHADOW_TST | Shadow register |
| 11 | +$17 | CUSTOM_IRQ | Interrupts |
| 12 | +$19 | DOC_EXEC | Sound/DOC |

## Sequencer Functions (DIAG.ROM.SEQ.aii)

### Main Sequencer

| Label | Relative | Description |
|-------|----------|-------------|
| ST_SEQ_B | +$0020 | Sequencer entry, init banks |
| WARMSTART | +$0080 | Warm start entry |
| MAINLINE | +$0090 | Main command loop |

### Mode Detection

| Label | Relative | Description |
|-------|----------|-------------|
| SELF_TST | +$00C0 | Self-test mode entry |
| BI_SELF_TST | +$00E0 | BI self-test entry |
| NXT_BI_CYCLE | +$0100 | Next burn-in cycle |
| BAD_NVR | +$0120 | NVR validation failed |

### Test Execution

| Label | Relative | Description |
|-------|----------|-------------|
| NXT_TST | +$0160 | Execute next test |
| DO_TEST | +$0200 | Test dispatcher |
| TST_RTS | +$0220 | Test return (RTL) |

### Result Handling

| Label | Relative | Description |
|-------|----------|-------------|
| TST_FAIL | +$0230 | Test failure handler |
| FAIL_BI_CONT | +$02A0 | BI failure, continue |
| TEST_PASS | +$02B0 | Test passed handler |
| END_TST_SEQ | +$02D0 | End of test sequence |
| FAIL_SELF | +$0300 | Self-test failure handler |
| FIN_CYCLES | +$0340 | BI cycles complete |

### Pass/Fail Display

| Label | Relative | Description |
|-------|----------|-------------|
| PASS_SELF_STOP88 | +$0380 | Display "System Good" |
| FAIL_SELF_MSG | +$03C0 | "System Bad:" message |
| SELF_PASS_MSG | +$03D0 | "System Good" message |
| VALID_MASK | +$03E0 | "KRG" signature |

### Tone Generation

| Label | Relative | Description |
|-------|----------|-------------|
| TONE86 | +$0400 | Generate tone |
| NXT_KICK | +$0410 | Tone loop |
| END_SELF | +$0430 | Wait for key |

### Utility Functions

| Label | Relative | Description |
|-------|----------|-------------|
| ROM_HOME_86 | +$0450 | Clear screen, 40-col text |
| ROM_COUT88 | +$0480 | Print character |
| ROM_PRBYTE88 | +$04B0 | Print hex byte |
| PRNYBBLE | +$04C0 | Print hex nibble |
| PRINT_STATUS88 | +$04E0 | Print test status |

### NVR Functions

| Label | Relative | Description |
|-------|----------|-------------|
| RD_BI_NVR_88_66 | +$0500 | Read NVR to RAM |
| WR_BI_NVR_66_88 | +$0530 | Write RAM to NVR |
| READ_NVR | +$0560 | Read NVR routine |
| WRITE_NVR | +$05A0 | Write NVR routine |
| XTNDBRAM | +$05D0 | Extended BRAM access |
| ACCCLKCLV | +$0620 | Write to clock chip |
| ACCCLOCK | +$0640 | Clock chip access |

### Misc Functions

| Label | Relative | Description |
|-------|----------|-------------|
| BANK_0 | +$0680 | Set data bank to 0 |
| TST_DEATH_MGR | +$06A0 | Custom death manager |

### Serial Port Output

| Label | Relative | Description |
|-------|----------|-------------|
| INIT_PORT1 | +$0700 | Initialize port 1 |
| COUT_PORT1 | +$0780 | Output to port 1 |
| PORT_PARMS | +$07A0 | Port parameters table |
| BANK_ZERO_BEG | +$07C0 | Bank 0 relay code |
| ZERO_INIT | +$07C0 | Init relay |
| ZERO_WRITE | +$07D0 | Write relay |

## Test Functions (DIAG.TESTS.aii)

### Moving Inversions RAM Test

| Label | Relative | Description |
|-------|----------|-------------|
| MOVIRAM | +$0800 | RAM test entry |
| BT1 | +$0810 | Bank test loop |
| BTEND | +$0850 | Bank test end |
| MOVIRAMTEST | +$0880 | Test one bank |
| MOVIRAMTESTEXP | +$08E0 | Test expansion bank |
| DOMOVITEST | +$0900 | Moving inversions core |
| OUTER16 | +$0920 | Outer pattern loop |
| STEPP16 | +$0930 | Step loop |
| STUFF16 | +$0940 | Write pattern |
| ALT16 | +$0960 | Alternate pattern |
| TEST16 | +$0980 | Verify pattern |
| INV16 | +$0990 | Inversion loop |
| ERROR16 | +$09C0 | Error handler |
| DOZPAGEIND | +$09E0 | Zero page indirect test |

### Serial Test

| Label | Relative | Description |
|-------|----------|-------------|
| SER_TST | +$0A00 | Serial test entry |
| SCCREGRW | +$0A20 | Register R/W test |
| FAILRW | +$0A60 | R/W failure |
| TSTRW | +$0A70 | Test R/W subroutine |
| RWCHA | +$0A80 | Test channel A |
| REGRW | +$0A90 | Register R/W core |
| BADDATA | +$0AC0 | Bad data error |
| BAUDIRQ | +$0B00 | Baud rate IRQ test |
| INTLOOP | +$0B80 | Internal loopback test |
| INTLOOPERR | +$0BC0 | Loopback error |
| TSTCH | +$0BD0 | Test channel |
| SCCREGSET | +$0C40 | Setup SCC registers |
| RESETSCC | +$0C70 | Reset SCC chip |
| TBL2 | +$0C90 | SCC setup table |

### Softswitch Test

| Label | Relative | Description |
|-------|----------|-------------|
| SOFT_SW | +$0D00 | Softswitch test entry |
| NEXT_SW | +$0D20 | Test next switch |
| CLR_SW | +$0D60 | Clear switch |
| STATE_INV | +$0D80 | Inverted STATEREG bits |
| INC_SW | +$0DA0 | Increment counter |
| NORMSTATE | +$0DC0 | Restore normal state |
| MEGA_SOFT_ER | +$0DE0 | Softswitch error |
| SOFT_TAB | +$0E00 | Softswitch table |

### FPI Speed Test

| Label | Relative | Description |
|-------|----------|-------------|
| FPI_SPEED | +$0E80 | Speed test entry |
| LBL00 | +$0E80 | Fast mode test |
| NOW_SLOW | +$0EB0 | Slow mode test |
| BAD_SPEED | +$0ED0 | Speed error |
| FIND_SPEED | +$0F00 | Measure speed |
| LBL01 | +$0F10 | Wait for VERTCNT change |
| LBL02 | +$0F20 | Count loop |

### Interrupt Test

| Label | Relative | Description |
|-------|----------|-------------|
| CUSTOM_IRQ | +$0F40 | Interrupt test entry |
| MEGATSTIRQ | +$0F60 | Mega II IRQ test |
| VBLIRQTST | +$0FC0 | VBL IRQ test |
| QTRIRQ | +$0FE0 | 1/4 sec IRQ test |
| TSTQTRIRQ | +$1020 | Verify 1/4 sec IRQ |
| MEGAERR | +$1040 | Mega II IRQ error |
| MEGRSTRE | +$1050 | Restore IRQ vector |
| MEGAINTHND | +$1080 | Mega II IRQ handler |
| VGCTSTIRQ | +$10A0 | VGC IRQ test |
| TSTSECIRQ | +$1100 | Test 1 sec IRQ |
| VGCRSTRE | +$1130 | VGC restore |
| SCANTST | +$1170 | Scan line IRQ test |
| VGCINTHND | +$11E0 | VGC IRQ handler |

### ROM Checksum Test

| Label | Relative | Description |
|-------|----------|-------------|
| ROM_CHECKSUM | +$1200 | Checksum test entry |
| GOOD_ROM | +$1280 | Checksum passed |
| BAD_ROM | +$1290 | Checksum failed |
| BAD_RAM | +$12B0 | RAM error |
| CAL_CHECKSUM | +$12D0 | Calculate checksum |
| CAL_CHECKSUM2 | +$12E0 | Continue checksum |
| CHK_END | +$1300 | Checksum complete |

### Clock Test

| Label | Relative | Description |
|-------|----------|-------------|
| CLOCK | +$1320 | Clock test entry |
| NXT_CLK_BIT | +$1360 | Test next bit |
| CLK_CONT | +$1380 | Continue test |
| CLK_ERR | +$13C0 | Clock error |
| WR_RD_CMP_TIME | +$13E0 | Write/read/compare |

### Shadow Test

| Label | Relative | Description |
|-------|----------|-------------|
| SHADOW_TST | +$1400 | Shadow test entry |
| GYROS | +$1450 | Gyro-specific tests |
| SHD_RET | +$14A0 | Shadow return |
| PAGE1_ERR | +$14B0 | Page 1 error |
| PAGE2_ERR | +$14C0 | Page 2 error |
| CYAREG_ERR | +$14D0 | CYAREG error |
| S_FDB_ERR | +$14E0 | FDB error |
| SHDTEXT | +$1500 | Test text page |
| SHDWRITE | +$1540 | Write shadow pattern |
| SHDVERFY | +$1580 | Verify shadow pattern |

### Battery RAM Test

| Label | Relative | Description |
|-------|----------|-------------|
| BAT_RAM | +$1600 | Battery RAM test entry |
| NXT_BAT_ADR | +$1640 | Address test loop |
| NXT_BAT_PAT | +$1680 | Pattern test loop |
| FILL_BRAM_WORK | +$16C0 | Fill work buffer |
| BAT_RAM_ER1 | +$1700 | Pattern error |
| BAT_RAM_ER2 | +$1710 | Address error |
| GOOD_BAT_RAM | +$1740 | Test passed |
| WR_RD_CMP | +$1760 | Write/read/compare |
| CMP_BRAM_WORK | +$17A0 | Compare buffers |
| BAT_PAT | +$17E0 | Test patterns |

### FDB Test

| Label | Relative | Description |
|-------|----------|-------------|
| FDB | +$1800 | FDB test entry |
| GYRO | +$1840 | Gyro micro detection |
| NXT_FDB_BYTE | +$1880 | Read next byte |
| FDB_CHECK_TST | +$18C0 | Verify checksum |
| GYRO2 | +$18E0 | Gyro checksum |
| FDB_GOOD_CHK | +$1910 | Checksum passed |
| FDB_TOOL_ER | +$1930 | Tool error |
| FDB_BAD | +$1950 | Checksum failed |
| R_FDB | +$1980 | Read FDB byte |
| FDB_TOOL_RTN | +$19E0 | Tool return |
| GETVERSION | +$1A00 | Get micro version |
| FDB_TOOL_RTN2 | +$1A60 | Version tool return |
| FDB_CMD | +$1A80 | Send FDB command |
| FDB_ERR | +$1AC0 | FDB error |
| FDB_RDATA | +$1AE0 | Read FDB data |

### RAM Address Test

| Label | Relative | Description |
|-------|----------|-------------|
| RAM_ADDR | +$1B00 | Address test entry |
| DONEWADDR | +$1B00 | New address test |
| WLP1 | +$1B20 | Write loop |
| EXPBANK_A | +$1B60 | Expansion write |
| IIGS | +$1BA0 | IIgs verify |
| CLP1 | +$1BB0 | Compare loop |
| CMPFAIL | +$1C10 | Compare failure |
| EXPBANK_B | +$1C40 | Expansion verify |
| NEWADDRERR | +$1C80 | Address error |
| WRITEIT | +$1CA0 | Write pattern |
| CMPIT | +$1CE0 | Compare pattern |
| CMPERROR | +$1D20 | Compare error |
| BANKTBL | +$1D40 | Bank table |

## Sound Diagnostics (DOC.TESTS.aii)

### DOC Test Entry

| Label | Relative | Description |
|-------|----------|-------------|
| DOC_START | +$1600 | DOC diagnostics start |
| DOC_EQU | +$1600 | Equates marker |
| DOC_EXEC | +$1610 | DOC test entry |
| NEXT0-4 | +$1680 | Sub-test dispatch |
| REPORT | +$16E0 | Report results |
| EXIT_DOC_EXEC | +$1720 | Exit DOC tests |

### DOC Sub-tests

| Label | Relative | Description |
|-------|----------|-------------|
| RAM_DATA | +$1780 | RAM data test |
| RAMDATA0 | +$17A0 | Data pattern loop |
| RAMDATA1 | +$17B0 | Bit pattern loop |
| READDATA | +$17F0 | Read DOC data |
| DOC_RAM | +$1800 | RAM address test |
| RAMADDR0 | +$1820 | Address test loop |
| RAMADDR1 | +$1860 | Verify loop |
| RAMDATERR | +$18C0 | RAM data error |
| CLRRAM | +$18E0 | Clear DOC RAM |
| REG_DATA | +$1920 | Register data test |
| REGDATA0-4 | +$1940 | Register test loops |
| REGDATERR | +$19E0 | Register error |
| DATAMASK | +$1A00 | Data mask table |
| CTRL_REG | +$1A20 | Control register test |
| CTRLERR | +$1A80 | Control error |

### DOC Functional Test

| Label | Relative | Description |
|-------|----------|-------------|
| DOC_SOUND_TST | +$1AA0 | Sound test entry |
| DOC_INIT | +$1B40 | Initialize DOC |
| REG_INIT | +$1BC0 | Initialize registers |
| READ_REG | +$1C00 | Read DOC register |
| WRITE_REG | +$1C30 | Write DOC register |
| MAKE_WAVES | +$1C60 | Create sawtooth waveform |
| DOC_IRQ | +$1CC0 | DOC IRQ handler |

## Memory Map Summary

```
$FF6400 ┌─────────────────────────────────────┐
        │ Entry + Test Pointer Table          │
$FF6420 ├─────────────────────────────────────┤
        │ ROM Test Sequencer (DIAG.ROM.SEQ)   │
$FF6800 ├─────────────────────────────────────┤
        │ Test Implementations (DIAG.TESTS)   │
        │ - MOVIRAM                           │
        │ - SER_TST                           │
        │ - SOFT_SW                           │
        │ - FPI_SPEED                         │
        │ - CUSTOM_IRQ                        │
        │ - ROM_CHECKSUM                      │
        │ - CLOCK                             │
        │ - SHADOW_TST                        │
        │ - BAT_RAM                           │
        │ - FDB                               │
        │ - RAM_ADDR                          │
$FF7000 ├─────────────────────────────────────┤
        │ DOC Sound Diagnostics (DOC.TESTS)   │
        │ - DOC_EXEC                          │
        │ - RAM_DATA                          │
        │ - DOC_RAM                           │
        │ - REG_DATA                          │
        │ - CTRL_REG                          │
        │ - DOC_SOUND_TST                     │
$FF7BFE ├─────────────────────────────────────┤
        │ TST_TAB pointer (for factory use)   │
$FF7C00 └─────────────────────────────────────┘
```

## Test Return Convention

All tests must:
1. Accept call via JMP (TST_PTR)
2. Return with RTL
3. Set carry clear (CLC) on success
4. Set carry set (SEC) on failure
5. Store error codes in TST_STATUS+1, +2, +3

## Notes

1. **Relative addresses** are offsets from $FF6400. Exact addresses may vary between ROM versions.

2. Tests run in **native 8-bit mode** (DATA8) unless otherwise noted.

3. The sequencer maintains **16-bit test mask** where each bit enables one test.

4. **Border color** changes with each test for visual progress indication.

5. **DOC tests** are at the end of the diagnostics area and include their own IRQ handler.

## References

- GSFirmware/Diagnostics/DIAG.aii
- GSFirmware/Diagnostics/DIAG.ROM.SEQ.aii
- GSFirmware/Diagnostics/DIAG.TESTS.aii
- GSFirmware/Diagnostics/DOC.TESTS.aii