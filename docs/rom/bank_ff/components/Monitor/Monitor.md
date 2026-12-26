# Apple IIGS Monitor/Control Panel Documentation

| Property | Value |
|----------|-------|
| Component | Apple IIGS Monitor/Control Panel Documentation |
| Source Files | `GSFirmware/Monitor/` |
| Address Range | $FF7600 - $FFBFFF |
| Size | 18,944 bytes |


Source: `GSFirmware/Monitor/`
ROM Address: $F800-$FFFF (Autostart), $FF7600+ (Dispatcher), $C300-$C4FF (Slot firmware)

## Overview

The Apple IIGS Monitor is a comprehensive firmware component providing:
- **Traditional Apple II Monitor** - Memory examine/modify, go command
- **65816 Debugger** - Extended monitor for 65816 processor
- **Disassembler** - Full 65816 instruction disassembly
- **Mini-Assembler** - Inline assembly entry
- **Control Panel** - System configuration desk accessory
- **Reset Handler** - Power-up and reset sequence
- **Boot Code** - Device scanning and boot sequence
- **ADB Interface** - Key micro communication

## Memory Layout

### Autostart ROM ($F800-$FFFF)

The "autostart" monitor maintains Apple II compatibility while extending to 65816.

| Address Range | Function | Description |
|---------------|----------|-------------|
| $F800-$F88B | Graphics | PLOT, HLINE, VLINE, CLRSCR, GBASCALC |
| $F88C-$F8D0 | Utilities | INSDS1, INSDS2, GET816LEN, COUT |
| $F8D0-$F93A | Reset | RESET handler, boot sequence |
| $F93A-$FA40 | Misc | AN3 status, print routines |
| $FA40-$FA62 | Interrupts | OLDIRQ, BREAK, OLDBRK |
| $FA62-$FAA6 | Reset | Main RESET entry, power-up |
| $FAA6-$FB2F | Boot | Slot scanning, boot code |
| $FB2F-$FB5B | Init | INIT, SETTXT, SETGR, SETWND |
| $FB55-$FB5A | ID | REGIDA, REGIDX, REGIDY |
| $FB5B-$FBC1 | Video | TABV, APPLEII, SETPWRC, VIDWAIT |
| $FBC1-$FC42 | Screen | BASCALC, BELL, UP, VTAB, HOME, SCROLL |
| $FC42-$FC9C | Clear | CLREOP, CLREOL |
| $FCA8-$FCC9 | Delay | WAIT, NXTA4, NXTA1 |
| $FCC9-$FD0C | Tables | HEADR, character tables |
| $FD0C-$FD67 | Input | RDKEY, RDCHAR, ESC handling |
| $FD67-$FD92 | Line Input | GETLN, GETLNZ, CROUT |
| $FD92-$FDDA | Address | PRA1, XAM, XAMPM |
| $FDDA-$FE1F | Output | PRBYTE, PRHEX, COUT, COUT1 |
| $FE1F-$FE2C | ID | IDROUTINE |
| $FE2C-$FE80 | Memory | MOVE, NEWRESET, VFY |
| $FE80-$FEB6 | I/O | SETINV, SETNORM, SETKBD, SETVID |
| $FEB6-$FECD | Go | GO, QUITMON, NEWREGZ |
| $FECD-$FF13 | Commands | WRITE, mini-asm commands |
| $FF13-$FF65 | Input | NNBL, GETNUM, NXTCHR |
| $FF65-$FFCB | Monitor | MON, MONZ, NXTITM, DIG, TOSUB |
| $FFCB-$FFE4 | Misc | PRODOSRTS, GETLENGTH, FIXSPEED |
| $FFE4-$FFFF | Vectors | Native/Emulation interrupt vectors |

### Monitor Dispatcher ($FF7600)

The dispatcher provides extended 65816 functionality via two dispatch tables.

| Address | Entry Point | Description |
|---------|-------------|-------------|
| $FF7600 | SPELRESET | Special cold start initialization |
| $FF76xx | MONPATCH | Main dispatcher entry |
| $FF76xx | DISPATCHTBL | Video/40-col dispatch table |
| $FF76xx | DISPATCHTBL2 | Extended command dispatch table |

### Slot 3 Firmware ($C300-$C3FF)

80-column video firmware for text display.

### Slot 4 Firmware ($C400-$C4FF)

Mouse firmware entry points.

### C8 Space ($C800-$CFFF)

Shared ROM space for slot peripherals.

## Entry Points

### Main Monitor Entry

| Address | Name | Description |
|---------|------|-------------|
| $FF65 | MON | Monitor entry, sets hex mode |
| $FF69 | MONZ | Entry with register setup |
| $FF6C | MONZ2 | Entry with last mode preserved |
| $FF70 | MONZ4 | Clear mode, read input line |

### Dispatch Tables

#### DISPATCHTBL (Video/40-column, codes 0-14)

| Code | Address | Function |
|------|---------|----------|
| 0 | BOUT | 80-column output |
| 1 | B_ESCFIX | ESC fix |
| 2 | F_BASCALCCC | Base calculate |
| 3 | B_KEYIN | Key input |
| 4 | F_VTABCZ | Vertical tab |
| 5 | F_HOME | 40-col HOME |
| 6 | F_SCROLL | 40-col scroll |
| 7 | F_CLREOL | 40-col clear line |
| 8 | F_CLREOLZ | 40-col clear with Y |
| 9 | B_RESETX | 40/80-col reset |
| A | F_CLREOP | 40-col clear end of page |
| B | F_RDKEY | Read key with cursor |
| C | F_SETWND | Set 40-col window |
| D | FIXPICK | Fix pick for 80 cols |
| E | F_QUIT | Quit before IN#0, PR#0 |

#### DISPATCHTBL2 (Extended commands, codes $80-$AA)

| Code | Address | Function |
|------|---------|----------|
| $80 | XMEMORY | Examine memory display |
| $81 | XSEARCH | Pattern search |
| $82 | XMOVE1 | Move data |
| $83 | XVFY | Verify data |
| $84 | MINIFF | Activate mini-assembler |
| $85 | XSTOR | Store byte |
| $86 | TRACEFF | Trace |
| $87 | STEPFF | Step |
| $88 | RESUMEFF | Resume command |
| $89 | EQUALSFF | '=' delimiter |
| $8A | LISTFF | Disassemble 20 instructions |
| $8B | SETPTRN | Set pattern for search |
| $8C | ZMEMORY | Zap memory |
| $8D | LITERALASC | Literal ASCII input |
| $8E | GO816FF | JSR subroutine, return to monitor |
| $8F | X816FF | JSL subroutine, return to monitor |
| $90 | UTILITYFF | Utility call to Tool Locator |
| $91 | MAKEMXE0 | Switch m/x/e to 0 |
| $92 | ENMONDSKACC | Enable monitor desk accessory |
| $93 | DECDISASM | Disasm break/registers |
| $94 | XGETNUM | New GETNUM routine |
| $95 | PREADFF | New PREAD routine |
| $96 | REGSETFF | Setup regs for monitor entry |
| $97 | XINSDS1 | Instruction display |
| $98 | NODISK2 | No disk to boot from |
| $99 | DISASEM | Disassemble 1 instruction |
| $9A | INSDS3 | Get 65816 instruction length |
| $9B | DECCHFF | Decrement all CH's |
| $9C | WDTCHFF | Width-1 for all CH's |
| $9D | RAMVCTRS | Additional coldstart |
| $9E | NEWBELL1 | New BELL1 for 40/80 cols |
| $9F | GET6502LEN | Get 6502 instruction length |
| $A0 | NEWBELL2 | Use speaker for BELL1 |
| $A1 | MATH | 32-bit math |
| $A2 | ENTER80 | Enter 80 cols with ctrl-x |
| $A3 | SETUPBR | Setup BATTERYRAM params |
| $A4 | SPLASH | Display splash screen |
| $A5 | REGDSP2 | Display registers |
| $A6 | TEXT2COPYFF | Text page 2 copy |
| $A7 | SETTEXT2REG | Set text page 2 shadow bit |
| $A8 | APPLEIIGSMSG | Display Apple IIgs title |
| $A9 | SETPAG1 | Toggle txtpag1 |
| $AA | TEXTPAGE1 | Text page 1 |

## Monitor Commands

### Standard Commands

| Command | Syntax | Description |
|---------|--------|-------------|
| (space) | addr | Set A1, A3 to address |
| . | addr.addr | Set address range A1-A2 |
| : | addr:dd dd... | Store bytes at address |
| G | addrG | Go (JSR) to address |
| X | addrX | JSL to address |
| R | addrR | Resume (JMP) to address |
| L | addrL | Disassemble from address |
| M | addr1<addr2.addr3M | Move memory |
| V | addr1<addr2.addr3V | Verify memory |
| P | addr1.addr2P | Pattern search |
| \ | \xx yy\ | Set search pattern |
| Z | addr<data.addrZ | Zap (fill) memory |

### Extended Commands

| Command | Syntax | Description |
|---------|--------|-------------|
| ! | addr! | Enter mini-assembler at address |
| " | "text" | Enter ASCII text |
| = | =value | Display hex/decimal conversion |
| T | T | Trace one instruction |
| S | S | Step one instruction |
| Q | Q | Quit to OS warm start |
| U | U toolnum function | Utility tool call |
| # | # | Enable monitor desk accessory |
| ^E | ^E | Display registers |
| ^R | ^R | Restore registers |
| ^N | ^N | Set m/x/e flags to 0 |
| ^T | ^T | Go to text page 1 |
| ^B | ^B | BASIC cold start |
| ^C | ^C | BASIC warm start |
| ^Y | ^Y | Execute USR vector |
| ^K | ^K slot | IN# slot |
| ^P | ^P slot | PR# slot |
| N | N | Normal video mode |
| I | I | Inverse video mode |
| + | addr1+addr2 | Add addresses |
| - | addr1-addr2 | Subtract addresses |
| * | addr1*addr2 | Multiply |
| _ | addr1_addr2 | Divide |

### Cross-Bank Memory Operations

Format: `bb1/addr1.bb2/addr2` where bb1/bb2 are bank numbers.

```
Example: Move from bank $01 to bank $02
00<01/1000.01/2000M02/3000
```

## 65816 Disassembler

### Architecture

The disassembler tracks processor state for correct instruction decoding:

| Variable | Location | Description |
|----------|----------|-------------|
| MPVAL | $E11594 | M flag (0=16-bit A, 1=8-bit A) |
| XPVAL | $E11595 | X flag (0=16-bit X/Y, 1=8-bit X/Y) |
| DDVAL | $E11597 | Disable REP/SEP auto-tracking |
| LVAL | $E11598 | Language card bank selection |

### REP/SEP Tracking

The disassembler automatically tracks REP/SEP instructions:
- `REP #$20` sets MPVAL=0 (16-bit accumulator)
- `SEP #$20` sets MPVAL=1 (8-bit accumulator)
- `REP #$10` sets XPVAL=0 (16-bit index)
- `SEP #$10` sets XPVAL=1 (8-bit index)

### ProDOS MLI Detection

The disassembler recognizes ProDOS MLI calls:

**ProDOS 8:**
```asm
JSR $BF00        ; ProDOS 8 MLI
DFB cmd          ; Command code
DW  parm_list    ; Parameter list
```

**ProDOS 16:**
```asm
JSL $E100A8      ; ProDOS 16 MLI
DW  cmd          ; Command word
DDW parm_list    ; Long parameter list
```

### Format Tables

| Table | Purpose |
|-------|---------|
| FMT1 | Format index lookup (even/odd opcode split) |
| FMT2 | Address mode format bits |
| FMT3 | Instruction length table |
| MNEML/MNEMR | Packed mnemonic characters |
| CHAR1/CHAR2/CHAR3 | Format character tables |

## Mini-Assembler

### Entry

Enter with `addr!` or just `!` to continue at current PC.

### Syntax

```
addr: MNEMONIC operand
```

### Addressing Modes

| Mode | Syntax | Example |
|------|--------|---------|
| Immediate | #$nn | LDA #$FF |
| Direct | $nn | LDA $00 |
| Absolute | $nnnn | LDA $1234 |
| Long | $nnnnnn | LDA $123456 |
| Direct,X | $nn,X | LDA $00,X |
| Absolute,X | $nnnn,X | LDA $1234,X |
| Long,X | $nnnnnn,X | LDA $123456,X |
| Direct,Y | $nn,Y | LDX $00,Y |
| Absolute,Y | $nnnn,Y | LDA $1234,Y |
| (Direct) | ($nn) | LDA ($00) |
| (Absolute) | ($nnnn) | JMP ($1234) |
| (Direct,X) | ($nn,X) | LDA ($00,X) |
| (Absolute,X) | ($nnnn,X) | JSR ($1234,X) |
| (Direct),Y | ($nn),Y | LDA ($00),Y |
| [Direct] | [$nn] | LDA [$00] |
| [Direct],Y | [$nn],Y | LDA [$00],Y |
| Stack,S | $nn,S | LDA $03,S |
| (Stack,S),Y | ($nn,S),Y | LDA ($03,S),Y |

### ASCII Entry

Enter ASCII directly with quotes:
```
800: "Hello World"
```

### Hex Entry

Enter hex bytes with colon:
```
800: 48 45 4C 4C 4F
```

## Control Panel

### Entry Points

| Address | Name | Description |
|---------|------|-------------|
| $E10091 | SPEC_PANEL | Special panel entry from reset |
| $FF7600+ | PANELFDB | Normal panel entry |

### Screens

1. **Main Menu** - Display, Sound, Speed, Clock, Options, Slots, Ports, Ramdisk, Mouse
2. **Display** - Type, Columns, Colors, Standards, Hertz
3. **Sound** - Volume, Pitch
4. **System Speed** - Normal/Fast
5. **Clock** - Date, Time, Format
6. **Options/Language** - Keyboard layout, buffering, repeat, cursor
7. **Slots** - Slot 1-7 configuration, Startup slot
8. **Serial Ports** - Device, Baud, Parity, Handshake
9. **Ramdisk** - Size selection, RAM status
10. **Mouse** - Tracking, Double-click, Keyboard mouse options

### Navigation

| Key | Action |
|-----|--------|
| Up/Down | Move between lines |
| Left/Right | Change option |
| Return | Select/Open submenu |
| ESC | Cancel/Exit |
| Open-Apple Return | Save and exit |

## Reset Handling

### Reset Sequence ($FA62)

1. Enable alt memory access
2. Initialize state register
3. Call NEWRESET for key micro sync
4. Initialize video/keyboard
5. Check Apple key status
6. Test power-up byte
7. Cold start or warm start

### Power-Up Detection

```asm
LDA SOFTEV+1     ; High byte of soft entry
EOR #$A5         ; Complement check
CMP PWREDUP      ; Compare with power-up byte
BNE PWRUP        ; Not equal = cold start
```

### Key Micro Initialization

1. Send SYNCH command ($07)
2. Set mode byte (caps, buffering, dual speed)
3. Send configuration (layout, repeat rate)
4. Set keyboard mouse parameters
5. Set disk eject options
6. Check for diagnostic entry (both Apple keys)

### Boot Sequence

1. Check user startup slot preference
2. If slot specified, jump to slot ROM
3. If scan mode, scan slots $C7-$C4
4. Check for bootable device (ID bytes)
5. Load block 0 to $800
6. Verify boot signature
7. Jump to $801

## Debug Routines

### Memory Move (XMOVE1, MEMMOVER)

Supports cross-bank moves with various modes:
- Increment source/dest
- Decrement source/dest
- Constant source/dest

### Memory Verify (XVFY)

Compares two memory regions, reports differences.

### Pattern Search (XSEARCH)

Searches memory for byte pattern:
1. Set pattern with `\xx yy zz\`
2. Search range with `addr1.addr2P`

### Memory Zap (ZMEMORY)

Fills memory range with pattern byte.

## ADB Key Micro Interface

### Commands

| Cmd | Description |
|-----|-------------|
| $07 | SYNCH - Initialize key micro |
| $04 | Set modes |
| $05 | Clear modes |
| $06 | Set configuration |
| $08 | Write key micro memory |
| $09 | Read key micro memory |
| $0D | Read key micro version |
| $12 | Set keyboard mouse params |
| $13 | Set disk eject options |
| $73 | Disable mouse SRQ |

### Communication Protocol

1. Wait for command register empty
2. Write command to $C026
3. Wait for command acknowledged
4. Write/read data via $C024/$C027

### Error Handling

Timeout or sync errors result in fatal system error $0911.

## Interrupt Handling

### Native Mode Vectors

| Vector | Address | Handler |
|--------|---------|---------|
| COP | $FFE4 | TONCOP |
| BRK | $FFE6 | TONBREAK |
| ABORT | $FFE8 | TONABORT |
| NMI | $FFEA | NMI |
| IRQ | $FFEE | TONIRQ |

### Emulation Mode Vectors

| Vector | Address | Handler |
|--------|---------|---------|
| COP | $FFF4 | TOECOP |
| ABORT | $FFF8 | TOEABORT |
| NMI | $FFFA | NMI |
| RESET | $FFFC | RESET ($FA62) |
| BRK/IRQ | $FFFE | TOEBRKIRQ |

### BRK Handler

1. Save registers via SAV1
2. Display registers
3. Enter monitor at MONZ2

## Maintained Entry Points

Critical addresses that must not change for compatibility:

| Address | Name | Description |
|---------|------|-------------|
| $F800 | PLOT | Graphics plot |
| $F819 | HLINE | Horizontal line |
| $F828 | VLINE | Vertical line |
| $F832 | CLRSCR | Clear screen |
| $F847 | GBASCALC | Graphics base calc |
| $F88C | INSDS1_2 | Instruction fetch |
| $F88E | INSDS2 | Get 6502 length |
| $F890 | GET816LEN | Get 65816 length |
| $FA40 | OLDIRQ | IRQ handler |
| $FA4C | BREAK | Break entry |
| $FA59 | OLDBRK | Old break |
| $FA62 | RESET | Reset entry |
| $FAA6 | PWRUP | Power-up |
| $FABA | SLOOP | Slot scan loop |
| $FAD7 | REGDSP | Register display |
| $FB09 | APPLEMSG | "Apple ][" |
| $FB1E | PREAD | Paddle read |
| $FB2F | INIT | Initialize |
| $FB39 | SETTXT | Set text mode |
| $FB40 | SETGR | Set graphics mode |
| $FB4B | SETWND | Set window |
| $FB5B | TABV | Vertical tab |
| $FB60 | APPLEII | Display Apple II msg |
| $FB6F | SETPWRC | Set power-up check |
| $FB78 | VIDWAIT | Video wait |
| $FB88 | KBDWAIT | Keyboard wait |
| $FBB3 | VERSION | ROM version |
| $FBBF | ZIDBYTE2 | ID byte 2 |
| $FBC0 | ZIDBYTE | ID byte |
| $FBC1 | BASCALC | Base calculate |
| $FBDD | BELL1 | Bell |
| $FBF0 | STORADV | Store and advance |
| $FBF4 | ADVANCE | Advance cursor |
| $FBFD | VIDOUT | Video output |
| $FC10 | BS | Backspace |
| $FC1A | UP | Cursor up |
| $FC22 | VTAB | Vertical tab |
| $FC24 | VTABZ | VTAB with addr |
| $FC42 | CLREOP | Clear end of page |
| $FC58 | HOME | Home cursor |
| $FC62 | CR | Carriage return |
| $FC66 | LF | Line feed |
| $FC70 | SCROLL | Scroll |
| $FC9C | CLREOL | Clear end of line |
| $FC9E | CLREOLZ | Clear EOL with Y |
| $FCA8 | WAIT | Delay loop |
| $FCB4 | NXTA4 | Increment A4 |
| $FCBA | NXTA1 | Increment A1 |
| $FCC9 | HEADR | (Tape header - dummy) |
| $FD0C | RDKEY | Read key |
| $FD18 | RDKEY1 | Read key via hooks |
| $FD1B | KEYIN | Key input |
| $FD35 | RDCHAR | Read character |
| $FD67 | GETLNZ | Get line with CR |
| $FD6A | GETLN | Get line |
| $FD6C | GETLN0 | Get line with prompt |
| $FD6F | GETLN1 | Get line core |
| $FD8B | CROUT1 | CR with clear |
| $FD8E | CROUT | Carriage return out |
| $FD92 | PRA1 | Print A1 |
| $FDDA | PRBYTE | Print byte |
| $FDE3 | PRHEX | Print hex digit |
| $FDED | COUT | Character output |
| $FDF0 | COUT1 | Character output 1 |
| $FDF6 | COUTZ | Character output Z |
| $FE1F | IDROUTINE | ID routine |
| $FE2C | MOVE | Move memory |
| $FE5E | VFY | Verify memory |
| $FE80 | SETINV | Set inverse |
| $FE84 | SETNORM | Set normal |
| $FE89 | SETKBD | Set keyboard |
| $FE8B | INPORT | Input port |
| $FE93 | SETVID | Set video |
| $FE95 | OUTPORT | Output port |
| $FEB6 | GO | Go command |
| $FECD | WRITE | (Tape write - dummy) |
| $FEFD | READ | (Tape read - dummy) |
| $FF2D | PRERR | Print error |
| $FF3A | BELL | Bell |
| $FF3F | RESTORE | Restore registers |
| $FF4A | SAVE | Save registers |
| $FF58 | IORTS | RTS instruction |
| $FF59 | OLDRST | Old reset |
| $FF65 | MON | Monitor entry |
| $FF69 | MONZ | Monitor Z |
| $FF8A | DIG | Digit handler |
| $FFA7 | GETNUM | Get number |
| $FFAD | NXTCHR | Next character |
| $FFBE | TOSUB | To subroutine |
| $FFC7 | ZMODE | Zero mode |
| $FFCB | PRODOSRTS | ProDOS RTS |

## References

- GSFirmware/Monitor/*.aii - All source files
- Apple IIGS Firmware Reference
- Apple IIGS Hardware Reference
- Apple IIGS Technical Note #002 - Vectors