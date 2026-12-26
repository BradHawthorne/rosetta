# BRAM.INTR071.aii -- Battery RAM, Clock Chip, and Master Interrupt Handler

| Property | Value |
|----------|-------|
| Component | BRAM.INTR071.aii -- Battery RAM, Clock Chip, and Master Interrupt Handler |
| Location | Bank $FF |
| Address Range | $FF7600 - $FFBFFF |
| Size | 18,944 bytes |


## Purpose

This file contains two major Apple IIGS firmware subsystems:

**Part 1: Battery RAM / Clock Chip Routines** -- Manages the 256 bytes of
battery-backed RAM stored in the clock/calendar chip. These bytes hold all
user preferences (colors, speed, volume, slot configuration, keyboard settings)
configured through the Control Panel. Routines handle initialization, read/write
with checksum validation, and applying preferences to hardware.

**Part 2: Master Interrupt Handler** -- The priority-ordered interrupt dispatcher
that handles all hardware interrupts on the Apple IIGS. Saves full processor
state, identifies the interrupt source through a fixed priority chain, dispatches
to the appropriate handler, and performs full state restoration before RTI.

Authors: Fern Bachman (1985-1987), Rich Williams (1985-1987), Joe Bo (1987-1989)
Copyright Apple Computer, Inc. 1985-1989.

## Key Routines

### Part 1: Battery RAM / Clock Chip

| Routine | Entry | Description |
|---------|-------|-------------|
| INITCLOCK | JSL | Initialize clock chip: disable test mode, enable writes |
| WRITESTD | JSL | Write Apple default parameters to BRAMBUFFER, then to hardware |
| WRITEBR | JSL | Write 256-byte BRAMBUFFER to clock chip with dual checksum |
| READBR | JSL | Read clock chip to BRAMBUFFER with limit checking and validation |
| READTIME | JSL | Read 4-byte clock value with double-read verification |
| WRITETIME | JSL | Write 4-byte clock value with write-back verification |
| CALCCHKSUM | Internal | 16-bit rotating checksum over 251 bytes of BRAM |
| XTNDBRAM | Internal | Extended BRAM addressing (sector/address encoded as sssaaaaa) |
| WRITE1BYTE | Internal | Write one byte to clock chip register (simple access) |
| ACCCLOCK | Internal | Low-level clock chip transfer via CLOCKDATA/CLOCKCTL |
| ACCCLKCLV | Internal | ACCCLOCK with forced write direction (CLV) |
| SETUPBR | Reset entry | Master system setup from BRAM (cold/warm start handler) |
| USERSETUP | JSL | Full user preference application (Control Panel entry) |
| SETUPSLOTS | Internal | Configure SLTROMSEL from per-slot BRAM preferences |
| SETUPSLOTS1 | Internal | Configure slot 3 (80-column) ROM select |
| SETUPBR2 | Internal | Read BRAM and apply speed/color/volume/keyboard prefs |
| SETCOLORS | Internal | Apply text/background/border color preferences |
| MICROABORTED | JSL | Recovery after ADB keyboard micro abort |

### Part 2: Interrupt Handler

| Routine | Entry | Description |
|---------|-------|-------------|
| INTHNDLR | Vector target | Master interrupt entry: save state, identify source, dispatch |
| CPABRTDISP | Vector target | COP/ABORT arbitrator (C=0: COP, C=1: ABORT) |
| UCOPHNDLR | Vector target | Unknown COP handler (converts to break for monitor display) |
| UABORTHNDLR | Vector target | Unknown ABORT handler (same as UCOPHNDLR) |
| IRQDONE | Internal | Full state restore and RTI |
| TONBREAK | Vector stub | 15-byte BRK vector stub (switches to INTHNDLR) |
| TONIRQ | Vector stub | 15-byte IRQ vector stub |
| TONABORT | Vector stub | 15-byte ABORT vector stub |
| TONCOP | Vector stub | 15-byte COP vector stub |
| PRINTMSG | Utility | Indexed message printing (DCI, MouseText, repeat encoding) |
| PRINTMSG2 | Utility | Direct message address printing |

## Data Flow

### Battery RAM Read/Write Cycle

```
  READBR (called on every boot/reset):
    |
    v
  For X = 0 to 255:
    Set V=1 (read), call XTNDBRAM
    Store byte in BRAMBUFFER[X]
    Limit-check each byte against BRAMLIMITS table:
      |-- Language count: must be < 8
      |-- Layout count: must be < 17
      |-- RAM disk sizes: no limit
      |-- Clock params: must be < 9
      |-- Slot 1 special: must be < 4
      |-- General params: compared to table max+1
    |
    v
  CALCCHKSUM: compute checksum over bytes $00-$FA
    |-- ROL A / ADC BRAMBUFFER,X for each byte (position-dependent)
    |-- Primary = final accumulator (returned in X)
    |-- Secondary = primary EOR $AAAA (returned in A)
    |
    v
  Compare computed checksums vs stored ($FC-$FF)
    |-- Match: C=0 (valid), RTL
    |-- Mismatch: call WRITESTD (restore defaults), C=1 (corrupt), RTL
```

### Clock Chip Access Protocol (XTNDBRAM)

```
  Input: Y = address (sssaaaaa), A = data, V = direction
    |
    v
  1. Extract sector: (Y >> 5) = bits 7-5
     Build command: EXMEMCMD | sector | (V ? $80 : $00)
    |
    v
  2. Extract address: (Y & $1F) << 2 = bits 4-0 shifted to 6-2
    |
    v
  3. ACCCLKCLV: Send command byte to CLOCKDATA, initiate transfer
    |
    v
  4. ACCCLKCLV: Send address byte
    |
    v
  5. ACCCLOCK: Send/receive data byte (direction per V flag)
    |
    v
  6. Clear bit 5 of CLOCKCTL to deassert transfer enable
```

### System Setup Flow (SETUPBR)

```
  SETUPBR (called from reset/init paths):
    |
    v
  1. Enable SCC oscillator (register 11, channel A = $D2)
    |
    v
  2. RESETFF: basic firmware reset initialization
    |
    v
  3. JSL READBR: read BRAM to buffer (writes defaults if corrupt)
    |
    v
  4. Configure AppleTalk: check USERSLT1/USERSLT2 for AppleTalk mode
     Set APTALKPORT, APTALKBOOT, APTALKRPMM accordingly
    |
    v
  5. Save IRQ vectors (IRQ_FLUSH, 8 bytes) on stack
    |
    v
  6. RESETFDB x2: Reset Apple Desktop Bus (twice for reliability)
    |
    v
  7. Restore IRQ vectors from stack
    |
    v
  8. Clear screen holes ($0478-$07FF) on first cold start only
    |
    v
  9. TSTPWRUP: Test warm-start signature (SOFTEV+1 EOR $A5 = PWREDUP?)
     |-- Warm: preserve slot config, set C=1
     |-- Cold: set C=0 (full slot reconfiguration)
    |
    v
  10. JSL USERSETUP: apply all user preferences
    |
    v
  11. If warm start: call Tool Locator warmstart ($0501 via DISPATCH1)
```

### Interrupt Handler Flow (INTHNDLR)

```
  Hardware IRQ/BRK/COP/ABORT
    |
    v
  Vector stub (TONIRQ/TONBREAK/etc.): 15 bytes in vector space
    Sets flags (V for native break, C for COP/ABORT)
    JMP INTHNDLR or CPABRTDISP
    |
    v
  INTHNDLR:
    |
    v
  1. Save full state:
     A, X, Y, DB, D, S, SHADOW ($C035), CYAREG ($C036), STATEREG ($C068)
     All stored to bank $E1 variables (IRQ_A, IRQ_X, etc.)
    |
    v
  2. Switch to native mode, 8-bit m/x, fast speed, bank $E1
    |
    v
  3. Check for BRK/COP (V flag set by vector stub):
     |-- If break: save PC/P, display register state, enter monitor
    |
    v
  4. Priority interrupt dispatch (check each source in order):
     +-- SCC (Z8530 serial): check SCCAREG read register 3
     |     AppleTalk / Serial port interrupts (highest priority)
     |
     +-- VGC Scan Line: check VGCINT bit for scan-line match
     |     Used for display-synchronized operations
     |
     +-- Ensoniq Sound: check SOUNDCTL busy bit + DOC interrupt
     |     Wavetable synthesis interrupt
     |
     +-- VBL (Vertical Blank): check VGCINT VBL bit
     |     60Hz display refresh interrupt
     |
     +-- Mouse: check IRQ_KMSTATUS for mouse movement/button
     |     Apple Desktop Bus mouse data ready
     |
     +-- Quarter-Second: check INTFLAG quarter-second timer bit
     |     250ms periodic timer
     |
     +-- ADB (Apple Desktop Bus): check DATAREG for:
     |     Response data / SRQ / Desk Accessory / Flush / Micro
     |     Keyboard and input device communication
     |
     +-- Keyboard: check IRQ_KMSTATUS for key available
     |     Key-down event from ADB keyboard
     |
     +-- 1-Second: check VGCINT 1-second timer bit
     |     Real-time clock tick
     |
     +-- External VGC: check remaining VGC interrupt sources
           External video interrupt (lowest priority)
    |
    v
  5. IRQ_SECFLAG check: if secondary interrupt pending, re-scan
    |
    v
  IRQDONE:
    |
    v
  6. Restore full state:
     STATEREG, SHADOW, CYAREG, D, DB, Y, X, A
     Restore from bank $E1 variables
    |
    v
  7. RTI (Return from Interrupt)
```

## Architecture Notes

### Battery RAM Organization

The clock chip provides 256 bytes organized as 8 sectors of 32 bytes each.
The address byte uses `sssaaaaa` encoding:
- Bits 7-5: Sector number (0-7)
- Bits 4-0: Byte address within sector (0-31)

The chip uses a serial protocol via two I/O registers:
- CLOCKDATA ($C033): Data/address/command latch
- CLOCKCTL ($C034): Transfer control (bits 7-5) + border color (bits 3-0)

### Dual Checksum Validation

BRAM integrity is protected by two 16-bit checksums stored at offsets $FC-$FF:
- **BRAMCHKSUM1** ($FC-$FD): Position-dependent rotating checksum
  - Algorithm: ROL A / ADC BRAMBUFFER,X for X = $FA down to $00
  - The ROL creates position sensitivity (same bytes in different order = different sum)
- **BRAMCHKSUM2** ($FE-$FF): BRAMCHKSUM1 EOR $AAAA
  - Complementary check: if one is corrupted, the XOR relationship breaks

If either checksum fails, WRITESTD replaces all data with factory defaults.

### Clock Chip Time Access

Time/date is stored in 4 bytes at clock registers $01, $05, $09, $0D (spaced by 4).
READTIME uses double-read verification: reads all 4 bytes, then reads again and
compares. If any byte differs (clock rolled over between reads), it retries from
scratch. A timeout counter prevents infinite loops if the chip is unresponsive.

### Interrupt Priority Order

The interrupt handler checks sources in fixed priority order (highest first):
1. **SCC** (Serial Communications Controller) -- AppleTalk / modem
2. **VGC Scan Line** -- display-synchronized timing
3. **Ensoniq Sound** -- DOC wavetable audio
4. **VBL** (Vertical Blank) -- 60Hz display refresh
5. **Mouse** -- ADB mouse movement/button
6. **Quarter-Second** -- 250ms periodic timer
7. **ADB** (Apple Desktop Bus) -- keyboard/device responses, SRQ, flush
8. **Keyboard** -- key-down events
9. **1-Second** -- real-time clock tick
10. **External VGC** -- external video sources

### Interrupt State Save/Restore

The handler saves the complete processor and hardware state:
- Processor: A, X, Y, DB (Data Bank), D (Direct Page), S (Stack), P (Status)
- Hardware: SHADOW ($C035), CYAREG ($C036, speed), STATEREG ($C068)
- Derived: MSLOT (current slot context)

All saved to fixed locations in bank $E1. The handler switches to fast speed
during processing and restores the original speed on exit.

### Vector Stubs

Each interrupt vector points to a 15-byte stub in the vector table area.
These stubs set discriminator flags and jump to the main handler:
- TONBREAK: Sets V=1 (native break indicator), jumps to INTHNDLR
- TONIRQ: Direct jump to INTHNDLR
- TONCOP: Sets C=0 (COP), jumps to CPABRTDISP
- TONABORT: Sets C=1 (ABORT), jumps to CPABRTDISP

### PRINTMSG Message Encoding

The PRINTMSG routine supports several encoding features:
- **DCI strings**: High bit set on last character (Dextral Character Inverted)
- **MouseText**: Special escape sequence for MouseText character display
- **Repeat-count encoding**: A count byte followed by a character for repeated output

### Hardware Registers Referenced

| Address | Name | Description |
|---------|------|-------------|
| $C033 | CLOCKDATA | Clock chip serial data register |
| $C034 | CLOCKCTL | Clock control (bits 7-5) + border color (bits 3-0) |
| $C038 | SCCAREG | SCC channel A command (Z8530) |
| $C024 | VGCINT | VGC interrupt status (scan/VBL/1sec/ext) |
| $C03C | SOUNDCTL | Ensoniq DOC control register |
| $C046 | INTFLAG | Mega II interrupt flags (VBL/quarter-sec) |
| $C041 | INTEN | Mega II interrupt enable mask |
| $C028 | KMSTATUS | Keyboard/mouse status |
| $C027 | DATAREG | ADB data register |
| $C036 | CYAREG | Speed control (bit 7: 0=slow, 1=fast) |
| $C035 | SHADOW | Memory shadowing control |
| $C068 | STATEREG | Master state register |
| $C02D | SLTROMSEL | Slot ROM select (int/ext per slot) |
| $C022 | TBCOLOR | Text foreground/background color |
| $C029 | NEWVIDEO | Video mode control (SHR, mono, etc.) |
| $C02B | LANGSEL | Language/hertz/charset select |

### Bank $E1 Key Variables

| Name | Description |
|------|-------------|
| BRAMBUFFER | 256-byte image of battery RAM contents |
| BRAMCHKSUM1/2 | Stored checksum pair for validation |
| CLKRDATA | 4-byte buffer for clock read results |
| CLKWDATA | 4-byte buffer for clock write data |
| IRQ_A/X/Y/D/S/P/DB/K/PC | Saved processor state during interrupts |
| IRQ_SHADOW/STATE/MSLOT | Saved hardware state during interrupts |
| SYSTEMSPD | Speed preference ($00=slow, $80=fast) |
| IRQ_VOLUME | Volume to restore after interrupt processing |
| SYSVOLLOC | System volume in high nibble for Ensoniq |
| APTALKPORT/BOOT/RPMM | AppleTalk port/boot/printing configuration |
| USERSLT1-7 | Per-slot ROM preferences |
| USERSPEED/TEXT/BACK/BORDER | User hardware preferences from BRAM |
| SLOTSFLG | Saved SLTROMSEL value for warm reset |
| IRQ_ACTIVE | Non-zero while interrupt processing active |
| IRQ_SECFLAG | Secondary interrupt flag (multiple pending) |

## Cross-References

- **DEBUG.aii**: READBYTE/STORBYTE for cross-bank memory access; shares bank $E1 variables
- **DISASM.MINIASM.aii**: Uses PRINTMSG for message output; shares BANKS/LVAL variables
- **CP.TABLES**: CPDEFTBL (Control Panel defaults table) and BRAMLIMITS (parameter limit table)
- **Monitor main (MONZ)**: NEWCMDSTBL command dispatch table defined at end of this file
- **RESETFF**: Basic reset initialization called from SETUPBR
- **RESETFDB**: ADB (Front Desk Bus) reset routine
- **PANELFDB**: Front Desk Bus keyboard/mouse preference setup
- **D2D**: Disk II detection and system speed application
- **DISPATCH1**: Tool Locator dispatcher entry point (for warm-start notification)
- **DBTOE1**: Utility to set Data Bank Register to $E1