# Firmware.Equates.aii — Master Hardware Register & System Variable Map

| Property | Value |
|----------|-------|
| Component | Firmware.Equates.aii — Master Hardware Register & System Variable Map |
| Location | Bank $FF |
| Address Range | $FF0000 - $FFFFFF |
| Size | 65,536 bytes |


## Purpose

This is the central definition file for the entire Apple IIGS firmware. It defines:
1. Zero-page variables (processor direct page)
2. Memory-mapped I/O hardware registers ($C000-$C0FF)
3. Soft switches and video mode controls
4. Bank $E1 system variables (interrupt vectors, battery RAM, etc.)
5. Tool set call numbers
6. Expansion ROM conventions
7. Memory move hardware commands

Every firmware source file includes this file to access hardware and system state.

## Historical Note

The file header states it was "converted to AsmIIGS by EdAsmCvtIIGS version 1.2d4 on 5/7/91". This means the original source was written in **EdAsm** (the Apple II-native assembler) and mechanically converted to AsmIIGS format during the transition to MPW-based development.

Authors: **Fern Bachman** (1985-1987) and **Joe Bo** (1987-1989).

## Architecture Overview

The Apple IIGS hardware is accessed entirely through memory-mapped I/O. The CPU reads and writes to specific addresses to control all peripherals. There are no separate I/O ports (unlike x86 IN/OUT instructions) — everything is in the unified 24-bit address space.

```
┌─────────────────────────────────────────────────────────────────┐
│                    65816 Memory Map (Bank $00)                    │
├──────────┬──────────────────────────────────────────────────────┤
│ $0000-$00FF │ Direct Page (Zero Page) - CPU registers/temps     │
│ $0100-$01FF │ Stack Page                                        │
│ $0200-$02FF │ Input buffer (GETLN)                              │
│ $0300-$03FF │ System vectors (BRK, NMI, IRQ, warm start)        │
│ $0400-$07FF │ Text Page 1 (+ screen holes for slot firmware)    │
│ $0800-$0BFF │ Text Page 2                                       │
│ $2000-$3FFF │ Hi-Res Graphics Page 1                            │
│ $4000-$5FFF │ Hi-Res Graphics Page 2                            │
│ ...         │ ...                                               │
│ $C000-$C0FF │ I/O Soft Switches and Hardware Registers          │
│ $C100-$C7FF │ Slot ROM Space (256 bytes per slot)               │
│ $C800-$CFFF │ Shared Expansion ROM Space                        │
└──────────┴──────────────────────────────────────────────────────┘
```

## Section 1: Zero Page Variables ($00-$4F)

The 65816's Direct Page (zero page in emulation mode) provides fast 1-byte addressing. These locations are shared between the Monitor, Applesoft BASIC, and lo-res graphics routines:

```
$00-$01: Autostart vector (boot from disk)
$06-$08: Print routine temporaries
$20-$25: Text window parameters (left, width, top, bottom, cursor H, cursor V)
$26-$27: Lo-res graphics base address
$28-$29: Text base address
$2A-$2B: Scroll temporary base
$2C-$2F: Graphics/disassembly temporaries (shared!)
$30:     Lo-res color mask
$31:     Monitor mode byte
$32:     Inverse/normal flag
$33:     Prompt character
$34-$35: Y register saves
$36-$39: Character I/O hooks (CSWL/H = output, KSWL/H = input)
$3A-$3B: Program counter temp
$3C-$45: Monitor address temporaries (A1-A5)
$45-$49: CPU register saves after BRK (A, X, Y, P, SP)
$4E-$4F: Random number counter
```

### Variable Sharing

Note how some zero-page locations serve double duty:
- `$2C` = `H2` (lo-res graphics temp) AND `LMNEM` (mnemonic decode temp)
- `$2D` = `V2` (lo-res graphics temp) AND `RMNEM` (mnemonic decode temp)
- `$2E` = `MASK` (color mask) AND `FORMAT` (opcode decode temp)

This sharing is safe because graphics routines and the disassembler never run simultaneously.

## Section 2: Hardware I/O Registers ($C000-$C0FF)

This is the heart of the Apple IIGS hardware interface. The EQUSECT starting at $C000 defines every hardware register in the I/O page:

### Keyboard and Memory Switching ($C000-$C01F)

| Address | Name | R/W | Function |
|---------|------|-----|----------|
| `$C000` | KBD | R | Keyboard data (bit 7 = key pressed) |
| `$C000` | CLR80COL | W | Disable 80-column store |
| `$C001` | SET80COL | W | Enable 80-column store |
| `$C002` | RDMAINRAM | W | Select main 48K for reading |
| `$C003` | RDCARDRAM | W | Select aux 48K for reading |
| `$C004` | WRMAINRAM | W | Select main 48K for writing |
| `$C005` | WRCARDRAM | W | Select aux 48K for writing |
| `$C006` | SETSLOTCXROM | W | Use physical slot ROMs |
| `$C007` | SETINTCXROM | W | Use internal firmware ROMs |
| `$C008` | SETSTDZP | W | Use main zero page/stack |
| `$C009` | SETALTZP | W | Use alt zero page/stack |
| `$C00A` | SETINTC3ROM | W | Enable internal slot 3 |
| `$C00B` | SETSLOTC3ROM | W | Enable external slot 3 |
| `$C00C` | CLR80VID | W | Disable 80-column display |
| `$C00D` | SET80VID | W | Enable 80-column display |
| `$C00E` | CLRALTCHAR | W | Standard character set |
| `$C00F` | SETALTCHAR | W | Alternate character set |
| `$C010` | KBDSTRB | R/W | Clear keyboard strobe |

### Status Reads ($C011-$C01F)

| Address | Name | Function (bit 7 = status) |
|---------|------|---------------------------|
| `$C011` | RDLCBNK2 | Language Card bank 2 selected? |
| `$C012` | RDLCRAM | LC RAM read enabled? |
| `$C013` | RDRAMRD | Reading aux 48K? |
| `$C014` | RDRAMWRT | Writing aux 48K? |
| `$C015` | RDCXROM | Using internal ROM? |
| `$C016` | RDALTZP | Alt zero page enabled? |
| `$C017` | RDC3ROM | Slot C3 space enabled? |
| `$C018` | RD80COL | 80-column store active? |
| `$C019` | RDVBLBAR | Not in vertical blank? |
| `$C01A` | RDTEXT | Text mode active? |
| `$C01B` | RDMIX | Mixed mode active? |
| `$C01C` | RDPAGE2 | Text page 2 active? |
| `$C01D` | RDHIRES | Hi-res mode active? |
| `$C01E` | ALTCHARSET | Alt char set active? |
| `$C01F` | RD80VID | 80-col hardware active? |

### IIgs-Specific Registers ($C022-$C03F)

These registers are unique to the Apple IIGS (not present on Apple IIe):

| Address | Name | Function |
|---------|------|----------|
| `$C022` | MONOCOLOR | Monochrome/color select |
| `$C023` | TBCOLOR | Text foreground/background colors (4-bit each) |
| `$C024` | VGCINT | VGC interrupt control/status |
| `$C025` | MOUSEDATA | ADB mouse delta data |
| `$C026` | KEYMODREG | Keyboard modifier keys status |
| `$C027` | DATAREG | ADB data register (KeyGLU chip) |
| `$C028` | KMSTATUS | Keyboard/mouse status |
| `$C029` | ROMBANK / NEWVIDEO | ROM bank select / Super hi-res video mode |
| `$C02B` | LANGSEL | Language/PAL-NTSC/char generator select |
| `$C02C` | CHARROM | Character ROM test read |
| `$C02D` | SLTROMSEL | Slot ROM internal/external select |
| `$C02E` | VERTCNT | Video vertical counter |
| `$C02F` | HORIZCNT | Video horizontal counter |
| `$C030` | SPKR | Speaker toggle |
| `$C031` | DISKREG | 3.5" disk drive control |
| `$C032` | SCANINT | Scan line interrupt control |
| `$C033` | CLOCKDATA | Clock chip data register |
| `$C034` | CLOCKCTL | Clock chip control + border color |
| `$C035` | SHADOW | Memory shadowing control |
| `$C036` | CYAREG | Speed control + motor detect |
| `$C037` | DMAREG | DMA bank address |
| `$C038` | SCCBREG | SCC Channel B command |
| `$C039` | SCCAREG | SCC Channel A command |
| `$C03A` | SCCBDATA | SCC Channel B data |
| `$C03B` | SCCADATA | SCC Channel A data |
| `$C03C` | SOUNDCTL | Ensoniq DOC sound control |
| `$C03D` | SOUNDDATA | Ensoniq DOC sound data |
| `$C03E` | SOUNDADRL | Sound address pointer low |
| `$C03F` | SOUNDADRH | Sound address pointer high |

### Mega II Registers ($C041-$C04F)

```
$C041: INTEN       - Mega II interrupt enables
$C044: MMDELTAX    - Mega II mouse delta X
$C045: MMDELTAY    - Mega II mouse delta Y
$C046: DIAGTYPE/INTFLAG - Interrupt flag register
$C047: CLRVBLINT   - Clear VBL interrupt
$C048: CLRXYINT    - Clear mouse interrupt
```

### Video Soft Switches ($C050-$C05F)

```
$C050: TXTCLR      - Enable graphics
$C051: TXTSET      - Enable text
$C052: MIXCLR      - Full-screen mode
$C053: MIXSET      - Mixed mode (4 lines text)
$C054: TXTPAGE1    - Display page 1
$C055: TXTPAGE2    - Display page 2
$C056: LORES       - Lo-res graphics mode
$C057: HIRES       - Hi-res graphics mode
$C058-$C05F: SETAN0-CLRAN3 - Annunciator outputs
```

### Game I/O ($C060-$C06F)

```
$C061: BUTN0       - Open Apple key / Button 0
$C062: BUTN1       - Closed Apple key / Button 1
$C063: BUTN2       - Button 2
$C064-$C067: PADDL0-3 - Paddle/joystick analog inputs
```

### State and Language Card ($C068-$C08F)

```
$C068: STATEREG    - Master state register (all bank/page status)
$C073: TESTREG     - Test mode register
$C074: CLRTM       - Clear test mode
$C075: ENTM        - Enter test mode
$C076: PTRIG       - Paddle trigger
$C080-$C08F: Language Card bank switching (16 combinations)
```

## Section 3: Bank $E1 System Variables ($E10000-$E1xxxx)

Bank $E1 contains the system's "slow RAM" — permanently allocated for interrupt vectors, tool dispatch, and system state. This area survives warm resets.

### Interrupt/System Vectors ($E10000-$E1007F)

```
$E10000: DISPATCH1      - Tool Locator dispatch vector 1
$E10004: DISPATCH2      - Tool Locator dispatch vector 2
$E10008: UDISPATCH1     - User tool locator vector 1
$E1000C: UDISPATCH2     - User tool locator vector 2
$E10010: INTMGRV        - Interrupt manager vector
$E10014: COPMGRV        - COP instruction handler
$E10018: ABORTMGRV      - ABORT handler
$E1001C: SYSDMGRV       - System death manager
```

### Hardware Interrupt Vectors ($E10020-$E1007F)

Each is a 4-byte `JML` (Jump Long) vector:

```
$E10020: IRQ_APTLK      - AppleTalk interrupt
$E10024: IRQ_SERIAL     - Serial port (SCC) interrupt
$E10028: IRQ_SCAN       - Scan line interrupt
$E1002C: IRQ_SOUND      - Ensoniq DOC sound interrupt
$E10030: IRQ_VBL        - Vertical blank interrupt
$E10034: IRQ_MOUSE      - Mouse movement interrupt
$E10038: IRQ_QTR        - 1/4 second timer interrupt
$E1003C: IRQ_KBD        - Keyboard interrupt
$E10040: IRQ_RESPONSE   - ADB response byte interrupt
$E10044: IRQ_SRQ        - ADB SRQ (service request) interrupt
$E10048: IRQ_DSKACC     - Desk accessory interrupt
$E1004C: IRQ_FLUSH      - Flush buffer interrupt
$E10050: IRQ_MICRO      - Key microcontroller interrupt
$E10054: IRQ_1SEC       - 1 second timer interrupt
$E10058: IRQ_EXT        - External VGC interrupt
$E1005C: IRQ_OTHER      - Unidentified interrupt handler
```

### Interrupt Priority Diagram

```
┌─────────────────────────────────────────────────────────────┐
│                   IRQ Line Asserted                          │
└─────────────────────────┬───────────────────────────────────┘
                          ▼
┌─────────────────────────────────────────────────────────────┐
│              Read INTFLAG register ($C046)                    │
│   Bits indicate which interrupt source fired                 │
└─────────────────────────┬───────────────────────────────────┘
                          ▼
         ┌────────────────┼────────────────┐
         ▼                ▼                ▼
   ┌──────────┐    ┌──────────┐    ┌──────────┐
   │   VBL    │    │  Mouse   │    │  1/4 sec │    ... etc
   │ (bit 3)  │    │ (bit 1)  │    │ (bit 4)  │
   └────┬─────┘    └────┬─────┘    └────┬─────┘
        ▼                ▼                ▼
   IRQ_VBL          IRQ_MOUSE        IRQ_QTR
   vector           vector           vector
```

### CPU Register Save Area ($E10120-$E1013F)

After a BRK instruction or entering the Monitor, all CPU registers are saved here:

```
AVAL  ($E10120): Accumulator (16-bit)
XVAL  ($E10122): X register (16-bit)
YVAL  ($E10124): Y register (16-bit)
SVAL  ($E10126): Stack pointer (16-bit)
DVAL  ($E10128): Direct page register (16-bit)
PVAL  ($E1012A): Processor status (8-bit)
BVAL  ($E1012B): Data bank register (8-bit)
KVAL  ($E1012C): Program bank register (8-bit)
EVAL  ($E1012E): Emulation mode flag
```

### Battery RAM Image ($E102C0-$E103BF)

A 256-byte copy of the battery-backed CMOS RAM, defining user preferences:

```
Port 1/2 settings: baud rate, data bits, parity, handshaking
Display settings:  color/mono, columns, text/background colors
Sound settings:    volume, bell pitch
Speed settings:    slow/fast CPU
Slot assignments:  what device each slot maps to
Language settings: keyboard layout, repeat speed, cursor flash
Clock settings:    date format, AM/PM vs 24h
RAM disk settings: min/max RAM allocation
Mouse settings:    tracking speed, double-click, acceleration
```

The battery RAM has a dual checksum at the end ($E103BC-$E103BF):
- `BRAMCHKSUM1`: Primary checksum
- `BRAMCHKSUM2`: `BRAMCHKSUM1 XOR $AAAA` (redundancy check)

## Section 4: Expansion ROM Convention ($F80000)

Bank $F8 is reserved for expansion ROM (e.g., ROM-based tool sets):

```
$F80000-$F80007: ASCII string 'ROMTOOLS' (MSB set)
$F80008-$F80009: Version number (16-bit)
$F8000A-$F8001F: Padding
$F80020:         Entry point (called in 16-bit native mode)
```

## Section 5: Memory Mover Hardware

The Apple IIGS has a hardware block-move unit (the "Mega II" DMA engine). Commands are sent via a 16-bit command word:

```
Bit 11:    Block move enable
Bits 3-0:  Source/destination increment/decrement/constant control

Common commands:
  MOVESINCDINC ($0805): Source increments, dest increments (normal copy)
  MOVESINCDDEC ($0809): Source increments, dest decrements (reverse copy)
  MOVESDECDINC ($0806): Source decrements, dest increments
  MOVESCONDINC ($0804): Source constant, dest increments (fill)
```

## Key Architectural Concepts

### Soft Switches
The Apple II/IIgs uses "soft switches" — memory addresses that change hardware state when accessed. Some are read-triggered, others write-triggered, and some are read/write. This was a brilliant hardware minimization technique: no special I/O instructions needed, and the address decoder handles all the logic.

### Bank Switching
The 65816 can only directly address 64KB at a time (one bank). The Language Card area ($D000-$FFFF) can be switched between ROM and two banks of RAM. The `STATEREG` at $C068 provides a single-read summary of all switching states.

### Shadow RAM
The IIgs "shadows" certain memory regions — writes to Bank $00/$01 are simultaneously written to Bank $E0/$E1. This allows the Mega II (Apple IIe-compatible) hardware to access the video memory in Bank $E0 while the 65816 works in Bank $00. The SHADOW register at $C035 controls which regions are shadowed.

### KeyGLU and ADB
The Apple IIGS uses a custom chip called "KeyGLU" (Keyboard General Logic Unit) to interface with the ADB (Apple Desktop Bus). The ADB is a low-speed serial bus connecting keyboard, mouse, and other input devices. The KeyGLU handles the ADB protocol in hardware, presenting data through the DATAREG, KEYMODREG, and KMSTATUS registers.

### Ensoniq DOC Sound
The IIgs contains an Ensoniq 5503 DOC (Digital Oscillator Chip) — a 32-oscillator wavetable synthesizer with 64KB of dedicated sound RAM. The SOUNDCTL, SOUNDDATA, and SOUNDADRx registers provide access to this subsystem.

## Cross-References

This file is included by virtually every firmware source file:
- `Monitor/*.aii` — uses I/O registers, zero page, interrupt vectors
- `Serial/*.aii` — uses SCC registers, serial vectors
- `SmartPort/*.aii` — uses disk registers, slot ROM addresses
- `Diagnostics/*.aii` — tests all hardware registers
- `AD3.5Driver/*.aii` — uses disk and DMA registers
- `ATALK/*.aii` — uses SCC and AppleTalk vectors