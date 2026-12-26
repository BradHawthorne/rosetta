# CP.MAIN.aii - Control Panel Desk Accessory Main Code

| Property | Value |
|----------|-------|
| Component | CP.MAIN.aii - Control Panel Desk Accessory Main Code |
| Location | Bank $FF |
| Address Range | $FF7600 - $FFBFFF |
| Size | 18,944 bytes |


## Purpose

This file implements the Apple IIGS **Control Panel Classic Desk Accessory (CDA)**, the built-in system preferences interface accessible via Ctrl-Apple-Escape or through the Open-Apple-Control-Reset special entry path. The Control Panel allows users to configure persistent system settings stored in battery-backed RAM (BRAM), including display colors, sound volume, clock/date, slot assignments, serial port configuration, RAM disk size, and startup options.

The code runs in firmware ROM bank `$FF` and uses text page 2 (`$0800-$0BFF`) as its overlay display area, with mouse-text characters providing pseudo-graphical UI elements (borders, boxes, bars).

---

## Key Routines

| Routine | Line | Description |
|---------|------|-------------|
| `TEXTPG2DA` | 51 | Text Page 2 CDA entry - toggles text page 2 shadowing on/off |
| `TEXT2COPYFF` | 163 | Toggles text page 2 copy/shadow mode (hardware or heartbeat task) |
| `SPEC_PANEL` | 257 | Special entry (Open-Apple-Ctrl-Reset): displays 4-choice recovery menu |
| `CTRL_PANEL` | 406 | Main Control Panel entry point - saves state, reads BRAM, queries RAM sizes |
| `MAINMENU` | 568 | Main menu display and navigation event loop |
| `SHWMAINMENU` | 610 | Renders all main menu items with current item highlighted |
| `RDYSBMENU` | 663 | Dispatches Return key on main menu: enter submenu or exit via Quit |
| `NOTPASS` | 677 | Exit routine - restores interrupt vectors, BRAM state, CX ROM |
| `RDYSBMENU0` | 700 | Common exit point (also used by Text Page 2 DA) |
| `RDYSBMENU1` | 716 | Sets up and displays selected submenu screen |
| `RSTSBMENU` | 874 | Submenu event loop: redraws, waits for keys, dispatches actions |
| `NOTESC` | 897 | Handles non-Escape keys in submenu (Return saves, arrows change) |
| `NOTCRETURN` | 1077 | Left/Right arrow handler - increments/decrements option values |
| `TSTKEYNOW` | 1102 | Tests arrow direction and updates option with wrap-around |
| `DECOPTION` | 1148 | Decrements option value with GSc (IIc+) skip logic |
| `SPECCHANGE` | 1183 | Dispatches to screen-specific change handlers (Display/Sound/Clock/RAM) |
| `FIXVTAB` | 1503 | Cursor positioning - computes screen address from (X=col, Y=row) |
| `PRINTMSGXY` | 1540 | Positions cursor at (X,Y) and prints message by number |
| `PRTTITLE` | 1553 | Prints "Control Panel" title at standard position |
| `PRTOPT` | 1570 | Prints current option value string for a menu line |
| `PRINTEDGES` | 1590 | Draws left/right vertical border lines using mouse-text |
| `PRINTBORDER` | 1619 | Complete border with footnotes, arrow indicators, and clock box |
| `PRINTCLK` | 1712 | Prints real-time clock display box (time and date) |
| `PRINTCLK0` | 1731 | Clock update entry point (called from 1-second IRQ handler) |
| `FILLINVSPACE` | 1844 | Fills remainder of current line with inverse spaces |
| `FILLREST` | 1854 | Fills remainder of current line with specified character |
| `PRINTRAM` | 1916 | Displays RAM values (KB) for the RAM Disk submenu |
| `MKDECASC` | 2053 | Converts 16-bit hex to decimal ASCII and prints (with justification) |
| `WARNPROMPT` | 2151 | Detects AppleTalk conflicts and displays warning messages |
| `ALLBORDER` | 2275 | Draws full border (top, sides, bottom) around CP screen |
| `UNDERTITLE` | 2293 | Fills title bar with inverse and draws underline |
| `PRINTSBMENU` | ~2350 | Renders submenu lines with options and default indicators |
| `SELECTLINE` | ~2400 | Keyboard navigation loop (up/down arrows, returns key pressed) |

---

## Data Flow

```
User invokes Control Panel (Ctrl-Apple-Esc or OA-Ctrl-Reset)
    |
    v
CTRL_PANEL / SPEC_PANEL
    |-- Save CX ROM state, keyboard/VGC interrupt settings
    |-- Install 1-second IRQ handler (CPINTHNDLR) for clock updates
    |-- Read battery RAM into working buffer (READBR)
    |-- Query RAM sizes via Tool Locator (Memory Manager, RAM Disk tools)
    |-- Draw initial screen frame
    v
MAINMENU (event loop)
    |-- SHWMAINMENU: render menu items
    |-- SELECTLINE: wait for user input (up/down/Return/Esc)
    |-- Return -> RDYSBMENU -> submenu setup
    |-- Esc -> move cursor to Quit
    v
RDYSBMENU1 (submenu setup)
    |-- Sync RAM disk and slot values
    |-- Draw submenu title and border
    |-- Read clock values (ReadTimeHex)
    |-- PRINTSBMENU: render submenu lines
    v
RSTSBMENU (submenu event loop)
    |-- PRINTSBMENU + SELECTLINE
    |-- Left/Right -> NOTCRETURN -> update BRAM buffer
    |-- Return -> save changes:
    |       |-- Clock screen: WriteTimeHex
    |       |-- RAM Disk screen: SetRamDiskSize
    |       |-- WARNPROMPT: conflict detection
    |       |-- Slot/port translation for AppleTalk compatibility
    |       |-- TOWRITEBR: persist to battery RAM
    |-- Esc -> TOBRAMSETUP (discard) -> MAINMENU
    v
NOTPASS (exit)
    |-- Restore IRQ vectors and keyboard/VGC state
    |-- TOBRAMSETUP: reset BRAM parameters
    |-- Restore CX ROM state
    |-- RTL back to CDA dispatcher
```

---

## Architecture Notes

### Memory Model
- **Code location:** ROM bank `$FF` (firmware address space `$FFE000+`)
- **Display:** Text page 2 (`$0800-$0BFF`) with 40 or 80-column support
- **BRAM buffer:** Bank `$E1` (system variable shadow area) holds working copies of user settings
- **Zero page:** Extensive use for cursor state (`CV`, `CH`, `OURCH`), menu state (`CURLINE`, `CURSCRN`, `NUMLINES`, `NUMOPTS`), and indirect pointers (`BRAMPTR`, `OPTPTR`)

### Menu Structure
The Control Panel uses a two-level hierarchical menu:
1. **Main menu** items: Display, Sound, Speed, Slots, Printer Port, Modem Port, Clock, RAM Disk, Startup, Quit
2. **Submenus** present editable options with left/right arrow cycling

Each submenu is described by metadata tables:
- `BRAMPTR` - pointer to the BRAM buffer location for each option
- `OPTPTR` - pointer to the base message number for each option's value strings
- `NUMLINES` - count of lines in the submenu
- `STATBYTE` - behavior flags (bit 6 = special change, bits 4-5 = prompt type/clock display)

### Interrupt-Driven Clock
The Control Panel installs a 1-second interrupt handler (`CPINTHNDLR`) into the `IRQ_1SEC` vector. This calls `PRINTCLK0` to refresh the clock display box in real-time while the user interacts with the panel.

### AppleTalk Compatibility
Complex slot-to-port translation logic handles the mismatch between user-facing slot numbering (0=Printer, 1=YourCard, 2=AppleTalk, 3=Modem) and the BRAM storage format used by System Disk versions 3.2-4.0. `WARNPROMPT` detects invalid configurations (both ports set to AppleTalk, or Slot 7 network boot without any AppleTalk port).

### Hardware Variants
Conditional assembly (`IF IS512`) handles differences between:
- **Mega II** (original IIGS): Software VBL heartbeat task copies text page 2
- **Gyro** (ROM 03): Hardware SHADOW register bit 5 controls text page 2 shadowing directly

### Mouse-Text UI
Border drawing uses Apple II mouse-text character codes (`TOPLINE`, `BOTTOMLINE`, `LEFTLINE`, `RIGHTLINE`) mapped from ASCII `$40-$5F` to graphical box-drawing characters when mouse-text mode is active.

---

## Cross-References

| External Symbol | Location | Purpose |
|-----------------|----------|---------|
| `DISPATCH1` | Tool Locator (`$E10000`) | Routes tool calls (Memory Manager, Misc Tools, RAM Disk) |
| `READBR` / `WRITEBR` | BRAM firmware | Read/write battery-backed RAM chip |
| `TOBRAMSETUP` | BRAM firmware | Initializes option structures from BRAM buffer |
| `TOWRITEBR` | BRAM firmware | Writes working buffer to battery RAM |
| `USERSETUP` | Monitor firmware | Applies user settings after CP exit |
| `CPINTHNDLR` | CP interrupt code | 1-second interrupt handler for clock updates |
| `PRINTMSG` | Message table ROM | Prints indexed message string from `MSGTBL` |
| `TURNONMTXT` / `TURNOFFMTXT` | Display firmware | Enables/disables mouse-text character mapping |
| `COUTFF` | MISC.MON reverse dispatcher | Character output from bank `$FF` context |
| `NEWBELL1` | CP misc routines | Enhanced bell using Ensoniq DOC sound chip |
| `SETUPSLOTS` | Slot arbiter | Applies slot ROM selection from preferences |
| `SETCOLORS` | Display firmware | Programs TBCOLOR/MONOCOLOR from user preferences |
| `HOMEFF` | MISC.MON reverse dispatcher | Clears screen from bank `$FF` |
| `FIXVTAB` | This file (line 1503) | Cursor positioning with 40/80-column awareness |