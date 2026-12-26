# Apple IIGS Monitor/Control Panel Equates

| Property | Value |
|----------|-------|
| Component | Apple IIGS Monitor/Control Panel Equates |
| Source Files | `GSFirmware/Monitor/CP.EQUATES.aii`, `autostart.aii`, `MISC.MON.aii` |
| Address Range | $FF7600 - $FFBFFF |
| Size | 18,944 bytes |


Source: `GSFirmware/Monitor/CP.EQUATES.aii`, `autostart.aii`, `MISC.MON.aii`
Verified against System 6.0.1 source code.

## Overview

The Monitor is the Apple IIGS system firmware providing:
- Traditional Apple II monitor commands
- 65816 disassembler and mini-assembler
- Control Panel desk accessory
- Debug routines (move, verify, search, pattern)
- Reset and boot sequence handling
- ADB key micro communication

## Zero Page Usage (CP_ZPAGE)

The Control Panel and Monitor share zero page at `$00-$7F`.

### Control Panel Zero Page ($00-$6F)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | CURSCRN | 1 | Current screen active |
| $01 | CURLINE | 1 | Current line in active screen |
| $02 | NEWLINE | 1 | Line user has moved to |
| $03 | CUROPTION | 1 | Current option active in line |
| $04 | NUMLINES | 1 | Number of lines+1 for active screen |
| $05 | NUMOPTS | 1 | Number of options on current line |
| $06-$08 | (reserved) | 3 | Used by print routine |
| $09 | ZINT | 2 | Used in interrupt routine |
| $0B | ZINTSHIBUF | 16 | Save slot0/3 screen holes on interrupt |
| $1B | SHIFTER | 4 | Used in shifting routines |
| $1F | STATBYTE | 1 | Screen information status byte |
| $50 | TOTALSRAM | 4 | Total RAM in system (bytes) |
| $54 | TOTALFRAM | 4 | Total free RAM in system (bytes) |
| $58 | FREERAM | 4 | Free RAM for RAMDISK (bytes) |
| $5C | CURRENTRAM | 4 | Current Ramdisk size (bytes) |
| $60 | PROGRAMRAM | 4 | RAM used for program (bytes) |
| $64 | ZMONTH | 1 | Month on screen |
| $65 | ZDAY | 1 | Day on screen |
| $66 | ZYEAR | 1 | Year on screen |
| $67 | ZDATE | 1 | Mirrors USERDATE in bank E1 |
| $68 | Z24HOUR | 1 | 24 hour time flag |
| $69 | ZMINUTE | 1 | Minute on screen |
| $6A | ZSECOND | 1 | Second on screen |
| $6B | ZAMPM | 1 | Mirrors USERAMPM in bank E1 |
| $6C | ZHOUR | 1 | 12/24 hour time for screen |
| $6D | ZAMPMASCII | 2 | 'AM' or 'PM' or '  ' ASCII |
| $6F | CASCIITIME | 20 | Time in ASCII 'mm/dd/yy hh:mm:ss am/pm' |

### ASCII Time Buffer Layout (CASCIITIME)

```
Offset  Content
+0/1    DATE1 (month or day or year)
+3/4    DATE2 (month or day)
+6/7    DATE3 (year or day)
+9/10   HOUR
+12/13  MINUTE
+15/16  SECOND
+18/19  TIMEFMT (AM-PM/24 hour format)
```

### Control Panel Table Pointers

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $83 | REALLNTBL | 16 | True offsets/dummy lines |
| $93 | REALOPTTBL | 16 | True option offset numbers |
| $A3 | NUMFIRSTLN | 1 | Message number of first line |
| $A4 | OPTPTR | 2 | Pointer to option message pointers |
| $A6 | NOPTPTR | 2 | Pointer to number of options per line |
| $A8 | DEFAULTPTR | 2 | Pointer to default table |
| $AA | BRAMPTR | 2 | Pointer to current user options |
| $AC | ZKMSTATUS | 1 | IRQ enable status of key micro on entry |
| $AD | ZVGCINT | 1 | IRQ enable status of 1 sec timer on entry |
| $AE | ZIRQ_1SEC | 4 | Previous 1 sec interrupt vector |

## Standard Monitor Zero Page

Used by the traditional Apple II monitor routines.

| Address | Name | Description |
|---------|------|-------------|
| $00-$01 | LOC0/LOC1 | General purpose pointer |
| $20 | WNDLFT | Window left edge |
| $21 | WNDWDTH | Window width |
| $22 | WNDTOP | Window top edge |
| $23 | WNDBTM | Window bottom edge |
| $24 | CH | Cursor horizontal position |
| $25 | CV | Cursor vertical position |
| $26-$27 | GBASL/GBASH | Graphics base address |
| $28-$29 | BASL/BASH | Text base address |
| $2A | MASK | Graphics mask |
| $2B-$2C | H2/V2 | Graphics end coordinates |
| $2C | COLOR | Graphics color |
| $32 | INVFLG | Inverse flag ($FF=normal, $3F=inverse) |
| $33 | PROMPT | Prompt character |
| $35 | YSAV1 | Y register save |
| $36 | CSWL | Character output switch low |
| $37 | CSWH | Character output switch high |
| $38 | KSWL | Character input switch low |
| $39 | KSWH | Character input switch high |
| $3A | PCL | Program counter low |
| $3B | PCH | Program counter high |
| $3C | A1L | Address 1 low |
| $3D | A1H | Address 1 high |
| $3E | A2L | Address 2 low |
| $3F | A2H | Address 2 high |
| $40 | A3L | Address 3 low |
| $41 | A3H | Address 3 high |
| $42 | A4L | Address 4 low |
| $43 | A4H | Address 4 high |
| $44 | A5L | Address 5 low (Acc save) |
| $45 | A5H | Address 5 high |
| $45 | XREG | X register save |
| $46 | YREG | Y register save |
| $47 | STATUS | Processor status save |
| $48 | SPNT | Stack pointer save |
| $49 | LENGTH | Instruction length (disassembler) |
| $4A | FORMAT | Address mode format (disassembler) |
| $4B | LMNEM | Left mnemonic byte |
| $4C | RMNEM | Right mnemonic byte |
| $4E | MONMODE | Monitor mode flag |
| $4F | YSAV | Y save for monitor |

## Bank E1 Variables

Stored in the IIGS I/O scratchpad RAM.

### 65816 Disassembler State

| Address | Name | Description |
|---------|------|-------------|
| $E11594 | MPVAL | M flag state (0=16-bit, 1=8-bit) |
| $E11595 | XPVAL | X flag state (0=16-bit, 1=8-bit) |
| $E11597 | DDVAL | Disable REP/SEP tracking |
| $E11598 | LVAL | Language card bank (0/1) |

### Cross-Bank Memory Operations

| Address | Name | Description |
|---------|------|-------------|
| $E1158E | BANKS | Source bank number |
| $E1158F | BANKD | Destination bank number |
| $E11590 | HIGHBANK | High bank for cross-bank ops |
| $E1159A | EXTENDBNK | Extended address byte |
| $E1159C | EXTENDBNKS | Saved extended address |
| $E1159E | DIGITCNT | Digit count for input |
| $E115A0 | ASCFILTER | ASCII filter mask |

### Key Micro Interface

| Address | Name | Description |
|---------|------|-------------|
| $E11514 | KEYUCVER | Key micro version number |
| $E11515 | RDMEMDATA | Data read from key micro |
| $E11516 | STATUSTMP | Status temporary |
| $E11517 | FLAGS | Key micro flags |
| $E11518 | CLRHOLES | Clear screen holes flag |
| $E11519 | RAMDSKPWRUP | RAM disk power up flag |
| $E1151A | CYAVER | CYA chip version |
| $E1151B | GSC | GS configuration byte |

## MouseText Characters

| Name | Value | Description |
|------|-------|-------------|
| CLAPPLE | $40 | Closed apple |
| OPAPPLE | $41 | Open apple |
| CHECK | $44 | Checkmark |
| TITLEBAR | $47 | Title bar |
| LEFTARROW | $48 | Left arrow |
| DOWNARROW | $4A | Down arrow |
| UPARROW | $4B | Up arrow |
| TOPLINE | $4C | Overline |
| RETURN | $4D | Return symbol |
| CENTERLINE | $53 | Center line |
| RIGHTARROW | $55 | Right arrow |
| RIGHTLINE | $5A | Right line |
| DIAMOND | $5B | Diamond |
| DOUBLEBAR | $5C | Double bar |
| LEFTLINE | $5F | Left line |

## Control Characters

| Name | Value | Description |
|------|-------|-------------|
| LEFTAKEY | $88 | Left arrow key |
| DOWNAKEY | $8A | Down arrow key |
| UPAKEY | $8B | Up arrow key |
| RETURNKEY | $8D | Return key |
| CRRETURN | $8D | Carriage return |
| RIGHTAKEY | $95 | Right arrow key |
| ESCKEY | $9B | Escape key |

## Monitor Command Characters

From the CHRTBL table at $F999:

| Char | Code | Command |
|------|------|---------|
| ^C | $BC | BASIC warm start |
| ^Y | $B2 | USR vector |
| ^E | $BE | Examine registers |
| ! | $9A | Enter mini-assembler |
| V | $EF | Memory verify |
| ^K | $C4 | IN# slot |
| P | $E9 | Pattern search |
| ^P | $A9 | PR# slot |
| ^B | $BB | BASIC cold start |
| - | $A6 | Subtract |
| + | $A4 | Add |
| M | $06 | Memory move |
| < | $95 | Move/verify delimiter |
| N | $07 | Normal video |
| I | $02 | Inverse video |
| L | $05 | Disassemble |
| G | $00 | Go (JSR and return) |
| X | $F1 | JSL and return |
| R | $EB | Resume (JMP, no return) |
| : | $93 | Memory fill |
| . | $A7 | Address delimiter |
| CR | $C6 | End of input |
| (space) | $99 | Blank |
| = | $96 | New command delimiter |
| T | $ED | Trace |
| S | $EC | Step |
| " | $9B | Literal ASCII input |
| \ | $F5 | Pattern delimiter |
| Z | $F3 | Zap memory |
| Q | $EA | Quit monitor |
| U | $EE | Utility (tool call) |
| ^R | $AB | Restore registers |
| ^T | $AD | Go to text page 1 |
| * | $A3 | Multiply |
| _ | $F8 | Divide |
| # | $9C | Enable monitor desk acc |
| ^N | $C7 | Set m/x/e = 0 |

## Register Identification Bytes ($FB55-$FB5A)

| Address | Name | Value | Description |
|---------|------|-------|-------------|
| $FB55 | REGIDA | $007F | Feature flags |
| $FB57 | REGIDX | $0000 | Reserved |
| $FB59 | REGIDY | $0003 | Machine ID + ROM version |

### REGIDA Bit Definitions

| Bit | Description |
|-----|-------------|
| 0 | Has internal slots |
| 1 | Has external slots |
| 2 | Has SCC built-in |
| 3 | Has front desk bus (ADB) |
| 4 | Has built-in clock |
| 5 | Has IWM port |
| 6 | Has memory expansion slot |
| 7-15 | Reserved |

### REGIDY Format

| Bits | Description |
|------|-------------|
| 0-7 | ROM version number |
| 8-15 | Machine ID (0=IIGS) |

## Interrupt Vectors

### Native Mode ($FFE4-$FFEF)

| Address | Name | Vector Target |
|---------|------|---------------|
| $FFE4 | NCOP | TONCOP |
| $FFE6 | NBREAK | TONBREAK |
| $FFE8 | NABORT | TONABORT |
| $FFEA | NNMI | NMI |
| $FFEE | NIRQ | TONIRQ |

### Emulation Mode ($FFF4-$FFFE)

| Address | Name | Vector Target |
|---------|------|---------------|
| $FFF4 | ECOP | TOECOP |
| $FFF8 | EABORT | TOEABORT |
| $FFFA | ENMI | NMI |
| $FFFC | ERESET | RESET ($FA62) |
| $FFFE | EBRKIRQ | TOEBRKIRQ |

## Move/Memory Commands

### MEMMOVER Command Word Format

```
Bit 15-14: Reserved
Bit 13-11: Move mode (001=block move)
Bit 10-7:  Reserved
Bit 6-4:   Reserved
Bit 3-2:   Destination increment
           00 = constant
           01 = increment (+1)
           10 = decrement (-1)
           11 = reserved
Bit 1-0:   Source increment
           00 = constant
           01 = increment (+1)
           10 = decrement (-1)
           11 = reserved
```

### Common Move Commands

| Value | Description |
|-------|-------------|
| $0805 | MOVESINCDINC - Source inc, dest inc |
| $080A | MOVESDECDDEC - Source dec, dest dec |

## Control Panel Message Equates

Message numbers are stored as a record starting at offset 0.

### Miscellaneous Messages

| Offset | Name | Description |
|--------|------|-------------|
| 0 | BOOTMSG | 'I/O error!' |
| 1 | DISKMSG | 'Not a bootable disk!' |
| 2 | DEVMSG | 'No device connected!' |
| 3 | CHKDEVMSG | 'Check startup device!' |
| 4 | TIMEMSG | 'Time=' |
| 5 | STEPMSG | 'Step' |
| 6 | TRACEMSG | 'Trace' |
| 7 | CBANKMSG | 'Cbank' |
| 8 | DECMSG | 'Decimal' |
| 9 | HEXMSG | 'Hex' |
| 10 | ARWDASHDOL | '-> $' |
| 11 | TLERRMSG | 'Tool error= ' |
| 12 | SYSDMSG | 'Fatal system error-> ' |

### Main Menu Messages

| Offset | Name | Description |
|--------|------|-------------|
| CPLN1 | Display | |
| CPLN2 | Sound | |
| CPLN3 | System Speed | |
| CPLN4 | Clock | |
| CPLN5 | Options | |
| CPLN6 | Slots | |
| CPLN7 | Port 1 | |
| CPLN8 | Port 2 | |
| CPLN9 | Ramdisk | |
| CPLN10 | Mouse | |
| CPQUIT | Quit | |

## Battery RAM User Settings

Settings stored in Battery RAM and mirrored in Bank E1.

| Address | Name | Description |
|---------|------|-------------|
| $E10068 | USERLANG | Language/keyboard layout |
| $E10069 | USERDISP | Display character set |
| $E1006A | USERCOL | Columns (0=40, 1=80) |
| $E1006B | USERSLTST | Startup slot |
| $E1006C | USERRSPD | Key repeat speed |
| $E1006D | USERRDLY | Delay to repeat |
| $E1006E | USERCAPS | Caps lock mode |
| $E1006F | USERKBUFF | Keyboard buffering |
| $E10070 | USERFSPDE | Fast space/delete |
| $E10071 | USERDUAL | Dual speed keys |
| $E10072 | USERHMR | Mouse tracking |
| $E10073 | USERMDLY | Mouse start delay |
| $E10074 | USERSPRT | Mouse acceleration |
| $E10075 | USERMAXSP | Mouse max speed |
| $E10076 | USERD1EJ | Disk 1 eject option |
| $E10077 | USERD2EJ | Disk 2 eject option |

## Key Micro Communication

### Command Register ($C026)

| Command | Description |
|---------|-------------|
| $05 | Clear modes |
| $06 | Set configuration |
| $07 | Synch command |
| $08 | Write keyuc memory |
| $09 | Read keyuc memory |
| $0A | Read keyboard layouts |
| $0D | Read keyuc version |
| $12 | Set keyboard mouse params |
| $13 | Set disk eject options |
| $73 | Disable mouse SRQ |
| $B3 | Listen R3 address 3 (mouse) |

### Key Micro Status ($C027)

| Bit | Name | Description |
|-----|------|-------------|
| 0 | CMDFULL | Command register full |
| 5 | DATAFULL | Data register full |

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $0911 | ERRCODE | ADB/Key micro sync error |
| $1007 | PARMRANGEERR | Parameter range error |

## ROM ID Bytes

| Address | Value | Description |
|---------|-------|-------------|
| $FBB3 | VERSION=$06 | Apple IIGS identifier |
| $FBBF | ZIDBYTE2=$00 | ROM revision ID |
| $FBC0 | ZIDBYTE=$E0 | //e ROM ID byte |
| $FAFF | $00 | Must be $00 for compatibility |

## Power-Up Constants

| Name | Value | Description |
|------|-------|-------------|
| MICROPOWER | $A5 | Key micro power-up signature |
| PWREDUP | $A5^SOFTEV+1 | Power-up complement check |