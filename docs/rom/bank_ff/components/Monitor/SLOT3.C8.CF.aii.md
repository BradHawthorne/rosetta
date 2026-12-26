# SLOT3.C8.CF.aii -- 80-Column Video Firmware

| Property | Value |
|----------|-------|
| Component | SLOT3.C8.CF.aii -- 80-Column Video Firmware |
| Location | Bank $FF |
| Address Range | $FF7600 - $FFBFFF |
| Size | 18,944 bytes |


## Purpose

This file implements the complete 80-column text display engine for the Apple IIGS,
residing in the $C800-$CFFF expansion ROM address space (activated when Slot 3 is the
active peripheral). It provides character I/O for both BASIC and Pascal programs,
escape sequence processing for cursor movement and screen control, 40/80 column mode
switching with screen content conversion, window-aware scrolling, MouseText character
support, configurable cursor display, and Event Manager integration for GS/OS keyboard
input.

The firmware is activated by `PR#3` (or equivalent `JSR $C300`), which installs I/O
hooks at CSWL/H and KSWL/H pointing to the $C3xx page entry points that route through
this $C800 space.

## Key Routines

| Routine | Address | Description |
|---------|---------|-------------|
| PINIT1_0 | $C800 | Pascal 1.0 initialization entry point (JMP to PINIT1_0 handler) |
| BASICINIT | $C803 | Main init after PR#3: copies ROM, sets hooks, enables 80-col mode |
| C3HOOKS | -- | Sets CSW/KSW hooks to $C305/$C307 for 80-col I/O routing |
| GETKEY | -- | Polls keyboard via XRDKBD, increments RNDL/RNDH for entropy |
| BOUT / BIN | -- | Entry from F8 Monitor ROM: output (C=0) or input (C=1) |
| BPRINT | -- | Core output engine: handles control chars, printable chars, Ctrl-S pause |
| BINPUT | -- | Core input engine: displays cursor, polls keyboard, handles ESC/Ctrl-U |
| ESCAPING | -- | Full escape sequence handler (ESC + function key) |
| CSETUP | -- | Synchronizes cursor state: copies CV to OURCV, resolves CH vs OURCH |
| GETCUR | -- | Determines true horizontal position (resolves CH/OURCH ambiguity) |
| CTLCHAR0 | -- | Execute control char only if M_CTL/M_CTL2 clear |
| CTLCHAR | -- | Execute control char unconditionally (dispatch via CTLADL/CTLADH tables) |
| X_BS | -- | Backspace: cursor left with line-wrap |
| X_CR | -- | Carriage Return: reset horizontal, auto-LF in BASIC mode |
| X_LF | -- | Line Feed: cursor down, scroll if at bottom |
| X_FF | -- | Form Feed: home cursor + clear screen |
| X_FS | -- | Forward Space: cursor right with wrap |
| X_US | -- | Reverse Line Feed: cursor up (no reverse scroll) |
| X_GS | -- | Clear to End of Line |
| X_VT | -- | Clear to End of Screen |
| X_DC1 | -- | Switch to 40-column mode |
| X_DC2 | -- | Switch to 80-column mode |
| X_NAK | -- | Quit 80-col mode (PR#0/IN#0 equivalent) |
| X_SO / X_SI | -- | Normal ($FF) / Inverse ($7F) video mode |
| X_BELLC | -- | Ring bell via Monitor BELL1 (maps in ROM temporarily) |
| X_CHCUR | -- | Set cursor-change flag ($81 in CHGCURFLG) |
| X_EM | -- | Home cursor to window top-left |
| X_CUR_ON/OFF | -- | Pascal cursor enable/disable |
| SCROLLDN/SCROLLUP | -- | Window-aware scroll down/up |
| MOUSEOFF/MOUSEON | -- | Disable/enable MouseText character set |
| PINIT | -- | Pascal 1.1 mode initialization |
| PASCALREAD | -- | Pascal protocol character input (7-bit, X=IORESULT) |
| PWRITE | -- | Pascal protocol character output (handles GOTOXY sequences) |
| GETX / STARTXY | -- | Pascal GOTOXY coordinate sequence handler |
| BASCALCC | -- | Calculate screen base address from line number (BASL/BASH) |
| BIORET | -- | Common exit: updates CH/OLDCH from OURCH, restores X/Y |

## Data Flow

```
PR#3 (JSR $C300)
  |
  v
BASICINIT: COPYROM -> C3HOOKS -> DO40 -> enable 80-col -> clear screen
  |
  v
Character Output Path:
  CSW hook ($C307) -> BOUT -> BPRINT
    -> CSETUP (sync cursor)
    -> Check Ctrl-S pause (on CR)
    -> Check CHGCURFLG (cursor change mode)
    -> If < $20: CTLCHAR0 -> dispatch via CTLADL/CTLADH
    -> If >= $20: STORCH (store on screen) -> advance cursor
    -> BIORET (update CH/OLDCH, restore regs)

Character Input Path:
  KSW hook ($C305) -> BIN -> BINPUT
    -> CSETUP (sync cursor)
    -> SHOWCUR (display cursor glyph)
    -> UPDATE loop (flash cursor, poll XBITKBD)
    -> On key: check M_CTL for escape/Ctrl-U handling
    -> BIORET

Escape Sequences:
  ESCAPING: ESCON -> GETKEY -> ESCOFF -> UPSHFT
    -> Table lookup in ESCTAB (17 entries)
    -> Execute via CTLCHAR with code from ESCCHAR
    -> Bit 7 of ESCCHAR: 1=stay in ESC mode, 0=exit
```

## Architecture Notes

### Memory Layout and Entry Points

The firmware occupies $C800-$CFFF, with specific maintained entry points:
- $C800: Pascal 1.0 init (JMP PINIT1_0)
- $C803: BASICINIT
- $C84D: Pascal 1.0 input hook
- $C9AA: Pascal 1.0 output hook
- $CFFF: Must NOT contain RTS (hardware false-read prevention)

### Screen Hole Variables (Slot 3 Firmware State)

The firmware stores its state in "screen holes" -- bytes within the text screen
memory area that are not visible on the display due to the interleaved memory
layout. These survive screen clears:

- `OLDCH` ($047B): Last CH value set by firmware
- `MODE` ($04FB): Operating mode flags
- `OURCH` ($057B): True 80-col horizontal cursor position
- `OURCV` ($05FB): True 80-col vertical cursor position
- `CHAR` ($067B): Character being printed/read
- `XCOORD` ($06FB): Pascal GOTOXY X-coordinate
- `TEMP1` ($077B): Temporary storage
- `OLDBASH` ($07FB): Pascal base address high byte

### Bank $E1 Variables

Extended state stored in auxiliary memory bank $E1:
- `CURSOR` ($E10139): Cursor type ($00=inverse, $FF=checker, other=char)
- `NXTCUR` ($E1013A): Next cursor character for blink animation
- `CHGCURFLG` ($E1013B): Cursor change pending flag ($81=pending)
- `CURSHIFTER` ($E10145): VBL countdown for cursor flash rate

### Control Character Dispatch

CTLADL/CTLADH tables provide addresses for control codes $05-$1F. High byte
encoding controls execution policy:
- $00: Unimplemented (ignored)
- Negative: Always executed (CR, BEL, LF, BS -- critical for all modes)
- Positive: Only executed when M_CTL and M_CTL2 are clear

### 80-Column Cursor Safety

In 80-column mode, CH and OLDCH are pinned to 0. This prevents the Monitor's
`LDY CH / STA (BASL),Y` from corrupting non-screen memory. The true cursor
position is tracked in OURCH, and the firmware manages all screen addressing.

## Cross-References

- **autostart.aii**: VIDOUT ($FBFD), BASCALC ($FBC1), HOME ($FC58), SCROLL ($FC70),
  COUT ($FDED), RDCHAR use and route through this firmware when 80VID is active
- **Bank $FF dispatcher (MDISPATCH)**: Called via GOTOBANKFF for scrolling,
  cursor management, and screen clearing operations
- **CP.EQUATES**: Defines constants for MODE byte bits (M_PASCAL, M_CTL, etc.)
- **Slot 3 ROM ($C300-$C3FF)**: Contains the entry stubs (BASICIN at $C305,
  BASICOUT at $C307) that switch in this $C800 space
- **Event Manager**: XRDKBD/XBITKBD poll via GetNextEvent when the Event
  Manager is active, providing cooperative keyboard sharing with GS/OS