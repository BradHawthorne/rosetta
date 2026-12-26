# CP.EQUATES.aii

| Property | Value |
|----------|-------|
| Component | CP.EQUATES.aii |
| Location | Bank $FF |
| Address Range | $FF7600 - $FFBFFF |
| Size | 18,944 bytes |


## Purpose

This file defines all constants, equates, zero-page variable layouts, message number indices, and option table structures used by the Control Panel desk accessory. It contains no executable code -- it is a pure definitions file consumed by CP.MAIN (the Control Panel logic) and CP.TABLES (the message string data).

The Control Panel is a built-in Classic Desk Accessory (CDA) on the Apple IIGS, accessed via Ctrl+Open_Apple+Escape. It provides a text-mode menu interface for configuring system preferences stored in battery-backed RAM.

Author: Fern Bachman (1985-1987), Joe Bo (1985-1989)

## Key Constants/Equates

### Screen Layout Constants

| Name | Value | Description |
|------|-------|-------------|
| CPHPOSITION | $01 | Left margin column for menu title |
| CPVPOSITION | $01 | Top row for menu title text |
| MPOSITION | $05 | Row where main menu items begin |
| SPOSITION | $05 | Row where submenu items begin |
| CLKPOSITION | $05 | Row for real-time clock display box |
| LNPOSITION | $04 | Left margin for submenu option text |
| SPECOPV | $08 | Row for Ctrl-Closed_Apple-Reset choices |
| SPECOPH | $00 | Column for special entry menu |
| WPOSITION | $10 | Row 16: AppleTalk conflict warning |
| FNPOSITION | $16 | Row 22: bottom footnote/prompt line |
| PRPOSITION | $17 | Row 23: slider/value box display |
| DEFPOSITION | $02 | Column offset for default checkmark indicator |

### Control Characters

| Name | Value | Description |
|------|-------|-------------|
| MOUSEIND | $00 | Flag: option text starts with MouseText glyph |
| TERMINATOR | $00 | Null byte ends printed strings |
| MTXTON | $1B | ESC: activates MouseText character set |
| MTXTOFF | $18 | Disables MouseText printing mode |

### Key Codes (Apple II keyboard, high bit set)

| Name | Value | ASCII | Description |
|------|-------|-------|-------------|
| LEFTAKEY | $88 | $08 | Left arrow key |
| DOWNAKEY | $8A | $0A | Down arrow key |
| UPAKEY | $8B | $0B | Up arrow key |
| RETURNKEY | $8D | $0D | Return/Enter key (selects/confirms) |
| CRRETURN | $8D | $0D | Carriage return for printing |
| CRRETURNL | $0D | $0D | Low-ASCII CR (without high bit) |
| RIGHTAKEY | $95 | $15 | Right arrow key |
| ESCKEY | $9B | $1B | Escape key (cancels/exits) |

### MouseText Characters ($40-$5F in MouseText mode)

| Name | Value | Glyph | Description |
|------|-------|-------|-------------|
| CLAPPLE | $40 | Solid apple | Closed Apple (Option) key indicator |
| OPAPPLE | $41 | Outline apple | Open Apple (Command) key indicator |
| CHECK | $44 | Checkmark | Selected/default item indicator |
| TITLEBAR | $47 | Horiz. bar | Window title area bar |
| LEFTARROW | $48 | Left arrow | Navigation prompt |
| DOWNARROW | $4A | Down arrow | Navigation prompt |
| UPARROW | $4B | Up arrow | Navigation prompt |
| TOPLINE | $4C | Overline | Top-edge box drawing |
| RETURN | $4D | Return symbol | Enter key glyph |
| CENTERLINE | $53 | Center line | Middle horizontal box drawing |
| RIGHTARROW | $55 | Right arrow | Navigation prompt |
| RIGHTLINE | $5A | Right vert. | Right-edge box border |
| DIAMOND | $5B | Diamond | Special indicator |
| DOUBLEBAR | $5C | Double vert. | Double vertical bar |
| LEFTLINE | $5F | Left vert. | Left-edge box border |

### Display Characters

| Name | Value | Description |
|------|-------|-------------|
| DINDICATOR | CHECK ($44) | Default value indicator (checkmark in MouseText) |
| INVSPACE | $20 | Inverse-video space (high bit clear) |
| SPACE | $A0 | Normal space (high bit set) |
| CLOSEPAREN | $A9 | Normal ')' character |
| LESSTHAN | $BC | Normal '<' for navigation |
| GREATERTHAN | $BE | Normal '>' for navigation |
| BOTTOMLINE | $DF | Underscore for box bottom edges |

## Data Structures

### Zero-Page Variables (CP_ZPAGE section)

#### Menu Navigation State ($00-$05)

| Variable | Size | Description |
|----------|------|-------------|
| CURSCRN | 1 byte | Current screen (0=main menu, 1+=submenu, bit 7=password) |
| CURLINE | 1 byte | Current line index in active screen |
| NEWLINE | 1 byte | Line user has moved to (before commit) |
| CUROPTION | 1 byte | Current option active on current line |
| NUMLINES | 1 byte | Number of lines+1 for active screen |
| NUMOPTS | 1 byte | Number of options on current line |

#### Interrupt Handler Variables ($09-$1C)

| Variable | Size | Description |
|----------|------|-------------|
| ZINT | 2 bytes | Pointer for interrupt routine screen hole access |
| ZINTSHBUF | 16 bytes | Save buffer for slot 0/3 screen holes during interrupt |

#### Other Workspace

| Variable | Offset | Size | Description |
|----------|--------|------|-------------|
| SHIFTER | $1D | 4 bytes | 32-bit workspace for multi-byte shift routines |
| STATBYTE | $21 | 1 byte | Screen info (bit 5=clock box display required) |

#### RAM Size Variables ($50-$63)

| Variable | Size | Description |
|----------|------|-------------|
| TOTALSRAM | 4 bytes | Total RAM in system (from TotalMem tool) |
| TOTALFRAM | 4 bytes | Total free RAM (from FreeMem tool) |
| FREERAM | 4 bytes | Free RAM for RAM disk (TOTALSRAM - 256K) |
| CURRENTRAM | 4 bytes | Current RAM disk size (from GetRamDiskSize) |
| PROGRAMRAM | 4 bytes | RAM used for programs (TOTALSRAM - TOTALFRAM) |

#### Clock/Time Variables ($64-$6F)

| Variable | Size | Description |
|----------|------|-------------|
| ZMONTH | 1 byte | Month on screen (1-12) |
| ZDAY | 1 byte | Day on screen (1-31) |
| ZYEAR | 1 byte | Year on screen (0-99) |
| ZDATE | 1 byte | Date format: 0=MM/DD/YY, 1=DD/MM/YY, 2=YY/MM/DD |
| Z24HOUR | 1 byte | 24-hour mode flag (non-zero=24hr) |
| ZMINUTE | 1 byte | Minute on screen (0-59) |
| ZSECOND | 1 byte | Second on screen (0-59) |
| ZAMPM | 1 byte | AM/PM indicator for 12-hour mode |
| ZHOUR | 1 byte | Converted hour for display |
| ZAMPMASCII | 2 bytes | ASCII 'AM', 'PM', or '  ' |

#### ASCII Time Buffer (CASCIITIME, 20 bytes)

Format: `mm/dd/yy hh:mm:ss am`

| Field | Offset | Size | Description |
|-------|--------|------|-------------|
| DATE1 | +0 | 2 | First date field (format-dependent) |
| DATE2 | +3 | 2 | Second date field |
| DATE3 | +6 | 2 | Third date field |
| HOUR | +9 | 2 | Hour digits |
| MINUTE | +12 | 2 | Minute digits |
| SECOND | +15 | 2 | Second digits |
| TIMEFMT | +18 | 2 | AM/PM or spaces |

#### Submenu Screen Descriptors

| Variable | Size | Description |
|----------|------|-------------|
| NUMFIRSTLN | 1 byte | Message number of first line of submenu |
| OPTPTR | 2 bytes | Pointer to option message number table |
| NOPTPTR | 2 bytes | Pointer to option count per line table |
| DEFAULTPTR | 2 bytes | Pointer to factory default values |
| BRAMPTR | 2 bytes | Pointer to current battery RAM values |

#### Saved Interrupt State

| Variable | Size | Description |
|----------|------|-------------|
| ZKMSTATUS | 1 byte | Saved key micro IRQ enable status |
| ZVGCINT | 1 byte | Saved 1-second timer IRQ enable status |
| ZIRQ_1SEC | 4 bytes | Saved 1-second interrupt vector (long address) |

### Message Number Index (CP_MsgEquates RECORD)

Sequential message indices starting at 0, used by PRINTMSG to look up string addresses:

| Group | Start Label | Count | Description |
|-------|-------------|-------|-------------|
| Boot/Error | BOOTMSG | 13 | I/O error, not bootable, no device, etc. |
| Special Entry | SPCHOICES | 1 | Ctrl-Closed_Apple-Reset choice menu |
| Title | CPTITLE | 1 | "Control Panel" title |
| Prompts | TOSELUSE | 9 | Navigation hints, box drawing |
| Port Warnings | APS1S2L1 | 3 | AppleTalk/serial port conflict warnings |
| Main Menu | CPLN1-CPQUIT | 12 (MMLEN) | Display, Sound, Speed, Clock, etc. |
| Serial Port | SERIALLN1 | 12 (SERIALLEN) | Device, baud, parity, handshake, etc. |
| Display | DISPLN1 | 9 (DISPLEN) | Type, columns, colors, Hz |
| System Speed | SYSSPDLN1 | 1 (SYSSPDLEN) | Normal/Fast |
| Slots | SLOTSLN1 | 9 (SLOTSLEN) | Slots 1-7, startup slot |
| Options/Language | LANGLN1 | 11-13 (LANGLEN) | Language, keyboard, repeat, cursor |
| Clock | CLOCKLN1 | 9 (CLKLEN) | Month, day, year, hour, format |
| RAM Disk | RAMDSKLN1 | 9 (RAMDSKLEN) | Size, status, reset option |
| Sound | SOUNDLN1 | 3 (SNDLEN) | Volume, pitch |
| Mouse | MOUSELN1 | 7 (MOUSELEN) | Tracking, double-click, kbd mouse |

### Option Value Groups

| Label | Count | Usage |
|-------|-------|-------|
| PORTOP1_0 | 4 | Device: Printer/Modem/AppleTalk/Your Card |
| PORTOP2_0 | 5 | Line length: Unlimited/40/72/80/132 |
| PORTOP3_0 | 2 | Yes/No (shared by 12+ settings) |
| PORTOP7_0 | 15 | Baud: 50-19200 |
| PORTOP8_0 | 8 | Data/Stop bits: 5/1 through 8/2 |
| PORTOP9_0 | 3 | Parity: Odd/Even/None |
| DISPOP1_0 | 2 | Display type: Color/Monochrome |
| DISPOP2_0 | 2 | Columns: 40/80 |
| DISPOPC | 16 | Colors: Black through White (16 palette entries) |
| DISPOP4_0 | 2 | Refresh: 60Hz/50Hz |
| LANGOP2_0 | 32 | Keyboard layouts: 20 national + 6 test + 6 localization |
| LANGOP4_0 | 10 | 10-position slider (repeat speed, mouse max) |
| LANGOP5_0 | 5 | 5-position slider (delay, tracking, acceleration) |
| LANGOP10_0 | 2 | Normal/Fast (system speed, dual speed keys) |
| SOUNDOP2_0 | 15 | 15-position slider (volume, pitch) |
| CLOCKOP1_0 | 3 | Date format: MM/DD/YY, DD/MM/YY, YY/MM/DD |
| CLOCKOP2_0 | 2 | Time format: AM-PM/24 Hour |
| SLOTSOP1_0 | 4 | Slot 1: Printer/Card/AppleTalk/Modem |
| SLOTSOP2_0 | 4 | Slot 2: Modem/Card/AppleTalk/Printer |
| SLOTSOP3_0 - SLOTSOP7_0 | 2 each | Slots 3-7: Built-in/Your Card |
| SLOTSOP8_0 | 11 | Startup: Scan/Slot1-7/RAMdisk/ROMdisk/AppleTalk |

### Color Palette (16 entries at DISPOPC)

| Index | Color Name |
|-------|------------|
| 0 | Black |
| 1 | Deep Red |
| 2 | Dark Blue |
| 3 | Purple |
| 4 | Dark Green |
| 5 | Dark Gray |
| 6 | Medium Blue |
| 7 | Light Blue |
| 8 | Brown |
| 9 | Orange |
| 10 | Light Gray |
| 11 | Pink |
| 12 | Light Green |
| 13 | Yellow |
| 14 | Aquamarine |
| 15 | White |

## Architecture Notes

### Menu Navigation Model

The Control Panel uses a two-level hierarchical menu:
- **Main menu**: 12 lines (10 submenus + spacer + Quit), navigated with up/down arrows
- **Submenus**: Each has its own set of lines with left/right-selectable options
- Navigation state is tracked in zero-page variables CURSCRN/CURLINE/NEWLINE/CUROPTION
- REALLNTBL maps displayed lines to actual data indices (skipping headers/spacers)
- REALOPTTBL maps line indices to their first option number in the options table

### Option Table Architecture

Each submenu screen is described by a set of pointers loaded into the descriptor variables:
1. NUMFIRSTLN: which message number starts the screen's lines
2. OPTPTR: table of message numbers for each option choice
3. NOPTPTR: table giving how many options each line has
4. DEFAULTPTR: factory default values for each option
5. BRAMPTR: current user's battery RAM selections

The user cycles through options with left/right arrows. The current selection (0-based index) indexes into the option group to find the display message.

### Slider Bar Representation

Settings with ranges (volume, repeat speed, mouse tracking) use visual slider bars rendered as MouseText strings:
- 5-position sliders: `|*----|`, `|--*--|`, `|----*|` etc. (shared by 6+ settings)
- 10-position sliders: used by repeat speed and mouse max speed
- 15-position sliders: used by sound volume and pitch

All slider positions are individual message strings in the message table.

### Shared Option Groups

Many settings share the same Yes/No option pair (PORTOP3_0). The file uses multiple EQU labels pointing to the same address, with separate N-prefixed count equates computed relative to each setting's label. This ensures the table-driven option lookup works correctly for all settings while storing the "No"/"Yes" strings only once.

### Conditional Assembly

The OPTION4 flag controls whether disk eject option lines (LANGLN11, LANGLN12) are included in the Options submenu. This is for machines with software-controlled 3.5" drive ejection (newer Apple IIGS models with the CYA chip).

### Tool Calls Used

- ReadAsciiTime (RATFN): fills CASCIITIME buffer with formatted date/time string
- ReadTimeHex (RTHFN): returns individual date/time fields on stack
- WriteTimeHex (WTHFN): sets the battery-backed clock chip

## Cross-References

| Symbol | File | Relationship |
|--------|------|--------------|
| CP.MAIN | Control Panel | Primary consumer of all equates in this file |
| CP.TABLES | Control Panel | Contains the actual message string data indexed by these numbers |
| PRINTMSG / PRINTMSGXY | Monitor/CP | Uses message numbers to look up and display strings |
| CPINTHNDLR | Control Panel | 1-second interrupt handler uses ZINT, ZINTSHBUF, STATBYTE |
| KEYMICRO.CP.RESET.aii | This directory | Battery RAM user preferences configured by these same fields |
| SLOT.ARBITER.aii | This directory | SETSPEED implements the Normal/Fast choice; WELCOME used by ENMONDSKACC |
| DISPATCH1 | Tool Locator | Tool dispatch for ReadAsciiTime, ReadTimeHex, WriteTimeHex |