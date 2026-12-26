# CP.TABLES.aii -- Control Panel Tables, Messages, and Interrupt Handler

| Property | Value |
|----------|-------|
| Component | CP.TABLES.aii -- Control Panel Tables, Messages, and Interrupt Handler |
| Location | Bank $FF |
| Address Range | $FF7600 - $FFBFFF |
| Size | 18,944 bytes |


## Purpose

This file contains the complete data layer for the Apple IIGS Control Panel desk
accessory: message strings, option value tables, default battery RAM values,
screen layout descriptors, and the one-second interrupt handler for the clock
display. It serves as the single source of truth for all user-visible text,
valid option ranges, factory-default settings, and screen navigation structure
used by the Control Panel UI code in CP.MAIN.

The file is organized into several logical sections:
1. CPINTHNDLR: One-second interrupt handler for real-time clock display
2. SELECTLINE: Menu line navigation logic (up/down arrow key handling)
3. Screen index tables: Map screen numbers to per-screen sub-tables
4. Option message tables: Map option indices to displayable strings
5. BRAMLIMITS: Maximum values for battery RAM parameter validation
6. CPDEFTBL: Factory-default values for all Control Panel settings
7. STATTBL/LNNUMTBL: Screen attribute and line label index tables
8. MSGTBL: Master message pointer table (word addresses)
9. DCI-encoded and special-format message strings

## Key Routines

| Routine/Table | Description |
|---------------|-------------|
| CPINTHNDLR | One-second interrupt handler: updates clock box display on screens with STATTBL bit 5 set |
| SAVESHOLES | Saves slot 0/3 screen holes to ZINTSHBUF (preserves firmware state during interrupt updates) |
| RSTRSHOLES | Restores screen holes from ZINTSHBUF after interrupt screen update |
| SELECTLINE | Menu navigation: handles up/down arrows, skips non-selectable lines, special-cases AppleTalk/GSc |
| CHKGSC | Detects Apple IIGSc (compact) model to skip inapplicable slot screen lines |
| OPTPTRTBL | 10-byte index: maps screen number to first option message number for each line |
| NOPTPTRTBL | 10-byte index: maps screen number to option count table for each line |
| CPDFPTRTBL | 10-byte index: maps screen number to default value table for each line |
| BRAMPTRTBL | 10-byte index: maps screen number to current BRAM value offset |
| TRUELNTBL | 10-word bitmask table: marks non-selectable lines per screen (headers, separators) |
| BRAMLIMITS | Sequential table of maximum+1 values for each BRAM parameter (validation) |
| NCLOCKOP | Clock field limits: month=12, day=31, year=100, hour=24, min=60, sec=60 |
| MONTHLEN | Days-per-month table (13 entries, index 12 = 29 for leap February) |
| CPDEFTBL | Master default values table: all factory-reset Control Panel settings |
| STATTBL | Per-screen status byte: display mode, change mode, clock box, cancel/save/open |
| LNNUMTBL | Per-screen starting message number for line labels |
| MSGTBL | Master message pointer array: word addresses indexed by message number |
| Message strings | DCI-encoded, repeat-prefix, MouseText, and null-terminated strings |

## Data Flow

```
CP.MAIN (menu draw/navigation)
  |
  +-- CURSCRN (current screen number, 0-11)
  |     |
  |     +-- OPTPTRTBL[CURSCRN] -> per-screen option message base table
  |     +-- NOPTPTRTBL[CURSCRN] -> per-screen option count table
  |     +-- CPDFPTRTBL[CURSCRN] -> per-screen default values
  |     +-- BRAMPTRTBL[CURSCRN] -> per-screen BRAM offset
  |     +-- STATTBL[CURSCRN] -> screen attributes (clock box, special display)
  |     +-- LNNUMTBL[CURSCRN] -> first line label message number
  |     +-- TRUELNTBL[CURSCRN] -> bitmask of non-selectable lines
  |
  +-- SELECTLINE (arrow key navigation)
  |     +-- REALLNTBL[line] -> skip non-selectable lines
  |     +-- PRTMODEM -> skip line 0 on printer/modem screens
  |     +-- CHKGSC -> skip lines 2-5 on GSc slot screen
  |     +-- @6 -> XRDKBD key input, filter for arrows/CR/ESC
  |
  +-- PRINTMSG(msg#)
  |     +-- MSGTBL[msg# * 2] -> 16-bit address of message string
  |     +-- String printed using DCI/repeat-prefix/MouseText format
  |
  +-- READBR (BRAM validation)
        +-- BRAMLIMITS[param] -> maximum+1 for range check
        +-- If out of range: CPDEFTBL[param] -> use factory default

Interrupt Path:
  One-second IRQ -> CPINTHNDLR
    -> SAVESHOLES (preserve slot 0/3 screen holes)
    -> STATTBL[CURSCRN] bit 5 check
    -> If clock box needed: PRINTCLK0 (update time display)
    -> RSTRSHOLES (restore screen holes)
    -> STZ SCANINT (clear 1-second interrupt flag)
    -> CLC + RTL (interrupt serviced)
```

## Architecture Notes

### Screen Numbering

```
  Main Menu (Screen 11)
  ┌─────────────────────────────────┐
  │        Control Panel            │
  ├─────────────────────────────────┤
  │  ► Display          (→ Scr 0)   │
  │    Sound            (→ Scr 1)   │
  │    System Speed     (→ Scr 2)   │
  │    Clock            (→ Scr 3)   │
  │    Language         (→ Scr 4)   │
  │    Slots            (→ Scr 5)   │
  │    Printer Port     (→ Scr 6)   │
  │    Modem Port       (→ Scr 7)   │
  │    RAM Disk         (→ Scr 8)   │
  │    Mouse            (→ Scr 9)   │
  ├─────────────────────────────────┤
  │           [Open]                │
  └─────────────────────────────────┘

  Subscreen Layout (example: Display, Screen 0)
  ┌─────────────────────────────────┐
  │         Display                 │
  ├─────────────────────────────────┤
  │  Display Type:      [Color   ]  │
  │  Columns:           [40      ]  │
  │  Text Color:        [White   ]  │
  │  Background:        [Med Blue]  │
  │  Border Color:      [Med Blue]  │
  ├─────────────────────────────────┤
  │   [Cancel]  [Save]     12:34:56 │  ← Clock box (STATTBL bit 5)
  └─────────────────────────────────┘
```

The Control Panel has 10 submenu screens plus a main menu:

| Index | Screen | Lines |
|-------|--------|-------|
| 0 | Display | type, columns, text/bg/border colors, standards, hertz |
| 1 | Sound | volume (slider), pitch (slider) |
| 2 | System Speed | normal/fast |
| 3 | Clock | month, day, year, format, hour, minute, second, time format |
| 4 | Language | language, keyboard, buffering, repeat, delay, flash, advanced features |
| 5 | Slots | slots 1-7 assignment, startup slot |
| 6 | Port 1 | device, line-len, LF handling, echo, buffer, baud, data/stop, parity, handshake |
| 7 | Port 2 | (same layout as Port 1) |
| 8 | RAM Disk | size selection, RAM status display |
| 9 | Mouse | tracking, double-click, start delay, acceleration, max speed |
| 11 | Main Menu | list of all submenu names |

### String Encoding Formats

- **DCI** (Dextral Character Inverted): Normal ASCII bytes with the last character
  having bit 7 set ($80 OR'd). Print routine outputs until high-bit byte, then stops.
- **Repeat-prefix**: Count byte followed by character to repeat. E.g., `DC.B 14,SPACE`
  prints 14 spaces (used for centering).
- **MouseText**: Begins with MOUSEIND ($00) to enable mouse text mode. Special codes
  RIGHTLINE ($5A), LEFTLINE ($5F), CENTERLINE ($53), TOPLINE, BOTTOMLINE draw box
  borders. Terminated by next MOUSEIND or TERMINATOR ($00).
- **Null-terminated**: Ends with TERMINATOR ($00). Used for multi-line messages
  containing embedded CR ($0D) characters.

### STATTBL Status Byte Encoding

```
  STATTBL[screen] byte layout:
  ┌───┬───┬───┬───┬───┬───┬───┬───┐
  │ 7 │ 6 │ 5 │ 4 │ 3 │ 2 │ 1 │ 0 │
  └─┬─┴─┬─┴─┬─┴─┬─┴───┴───┴───┴───┘
    │   │   │   │         │
    │   │   │   │         └─────── Line count + 1
    │   │   │   │                   (navigable menu lines)
    │   │   │   │
    │   │   │   └───────────────── Cancel/Save boxes
    │   │   │                       1 = Show Cancel/Save
    │   │   │                       0 = Show Open only (main menu)
    │   │   │
    │   │   └───────────────────── Clock box
    │   │                           1 = Show clock, interrupt updates
    │   │                           0 = No clock display
    │   │
    │   └───────────────────────── Special change handler
    │                               1 = Custom option change logic
    │                               0 = Standard option cycling
    │
    └───────────────────────────── Special display function
                                    1 = Custom draw routine
                                    0 = Standard menu rendering

  Example: Display screen (index 0)
  ┌───┬───┬───┬───┬───┬───┬───┬───┐
  │ 1 │ 1 │ 1 │ 1 │ 0 │ 1 │ 0 │ 1 │  = $F5
  └───┴───┴───┴───┴───┴───┴───┴───┘
    │   │   │   │         │
    │   │   │   │         └─ 5 lines navigable
    │   │   │   └─────────── Cancel/Save shown
    │   │   └─────────────── Clock box shown
    │   └─────────────────── Custom change handler (color picker)
    └─────────────────────── Custom display (color swatches)
```

Each screen's status byte encodes multiple attributes in a single byte:
- Bit 7: Special display functions (custom draw routine)
- Bit 6: Special change functions (custom option change handler)
- Bit 5: Show clock box (interrupt handler updates it)
- Bit 4: Show Cancel/Save boxes (0 = Open only, for main menu)
- Bits 3-0: Number of navigable lines + 1

### Battery RAM Defaults (CPDEFTBL)

Factory-reset values organized by screen, totaling CPDTBLLN bytes. Notable defaults:
- Port 1: Printer, 9600 baud, 8/1 data/stop, no parity, DCD+DSR handshake
- Port 2: Modem, 1200 baud, 8/1, no parity, DCD+DSR handshake
- Display: Color, 40 columns, white text on medium blue background
- System Speed: Fast (2.8 MHz)
- Slots: All built-in except Slot 7 = Your Card, Startup = Scan

### Page Alignment Requirement

All option tables from PORTOP through MOUSEDFT must reside on the same 256-byte
page. The code uses single-byte offsets (via OPTPTRTBL/NOPTPTRTBL/CPDFPTRTBL) to
index into these tables, so crossing a page boundary would produce incorrect
addresses. An assembly-time check (`IF SAMEPAGE1-SAMEPAGE2`) enforces this.

### BRAMLIMITS Ordering Constraint

The tables from BRAMLIMITS through NMOUSEOP can NEVER be reordered. The READBR
validation routine walks them sequentially, using the implicit byte positions to
determine which parameter is being validated. Moving any table would cause
misalignment between the validation limits and the BRAM parameters they protect.

### Multi-Language Framework

The file supports localization through the CPTABLES1/CPTABLES2 segment structure.
Language/keyboard layout names are enumerated (32 entries covering U.S.A., U.K.,
French, Danish, Spanish, Italian, German, Swedish, Dvorak, French Canadian,
Flemish, Hebrew, Japanese, Arabic, Greek, Turkish, Finnish, Portuguese, Tamil,
Hindu, and reserved T1-T6/L1-L6 placeholders). The keyboard microcontroller
provides language/layout ID bytes that index into mapping tables.

## Cross-References

- **CP.MAIN**: Primary consumer -- uses all index tables, calls SELECTLINE,
  references MSGTBL entries by equated message numbers
- **CP.EQUATES**: Defines all symbolic constants (screen lengths, message numbers,
  key codes, BRAM offsets, flag bits) used throughout this file
- **autostart.aii**: Boot sequence reads USERSLTST (startup slot) from BRAM;
  NODISK displays CHKDEVMSGA from this file's message strings; NEWRESET2 calls
  SHOWCP which enters the Control Panel
- **SLOT3.C8.CF.aii**: XRDKBD keyboard input used by SELECTLINE's @6 key handler
- **Battery RAM hardware**: CPDEFTBL values written by WRITEBR during factory
  reset; READBR validates against BRAMLIMITS on every boot
- **Bank $FF ROM**: CPINTHNDLR returns via RTL to the system interrupt dispatcher;
  PRINTCLK0 and NEWBELL1 are bank $FF routines called from this code
- **GSFirmware/Monitor/CP.MAIN.aii**: Menu rendering and option change logic that
  interprets the tables defined here