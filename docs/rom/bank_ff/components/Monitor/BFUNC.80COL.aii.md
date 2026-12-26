# BFUNC.80COL.aii -- 80-Column Function Wrappers and 40/80 Common Routines

| Property | Value |
|----------|-------|
| Component | BFUNC.80COL.aii -- 80-Column Function Wrappers and 40/80 Common Routines |
| Location | Bank $FF |
| Address Range | $FF7600 - $FFBFFF |
| Size | 18,944 bytes |


## Purpose

`BFUNC.80COL.aii` provides the video I/O function implementations dispatched by
`MON.DISPATCHER.aii`. It contains both 40-column `F_` (firmware) routines that
operate directly on text page 1 memory ($0400-$07FF), and 80-column `B_` (banked)
routines that delegate to the slot 3 extended firmware in the $C800 shared ROM space.

The 40-column routines manipulate text page 1 directly via BASL/BASH zero-page
pointers. The 80-column routines call into the slot 3 firmware's `X_xx` entry points,
which manage dual-bank text memory (main + auxiliary $0400 for 80-column display).

This module also contains video hardware reset logic (`B_RESETX`) that manages
text page 2 shadowing registers and super hi-res shadow inhibit bits.

## Key Routines

| Routine | Type | Function Index | Description |
|---------|------|---------------|-------------|
| `F_HOME` | 40-col | $05 | Clear screen, home cursor to (0, WNDTOP) |
| `F_CLREOP` | 40-col | $0A | Clear from cursor to end of page (iterates rows) |
| `F_SCROLL` | 40-col | $06 | Scroll window up one line, clear bottom row |
| `F_SETWND` | 40-col | $0C | Set default 40-col window (width=40, btm=24) |
| `F_CLREOL` | 40-col | $07 | Clear from CH to end of line |
| `F_CLREOLZ` | 40-col | $08 | Clear line starting at column from BAS2L |
| `F_RDKEY` | 40-col | $0B | Read key with flashing checkerboard cursor |
| `F_BASCALCCC` | 40-col | $02 | Bridge to BASCALCC (base address calculation) |
| `F_VTABCZ` | 40-col | $04 | Bridge to VTABCZ (set vertical tab position) |
| `F_QUIT` | 40-col | $0E | Handle PR#0/IN#0 (set hook to $FD0C) |
| `B_HOME` | 80-col | $05 | Clear via X_FF, sync OURCH to CH |
| `B_CLREOLZ` | 80-col | $08 | Clear to EOL via X_GSEOLZ |
| `B_QUIT` | 80-col | $0E | Deactivate 80-col firmware on PR#0 |
| `B_KEYIN` | 80-col | $03 | Keyboard input (routes to BIN or 40-col cursor) |
| `B_SETWNDX` | 80-col | $0C | Set window, double width if 80-col active |
| `B_RESETX` | shared | $09 | Reset MODE, annunciators, shadow registers |
| `B_RDKEYX` | 80-col | $0B | Read key with inverse cursor (or no cursor in 80-col) |
| `B_ESCFIX` | shared | $01 | Translate escape sequences (arrow keys) |
| `FIXPICK` | shared | $0D | Pick character for 80-col monitor display |
| `READPCY` | utility | -- | Read byte from (PCL)+Y for disassembler/tracer |
| `READPCY1` | utility | -- | Increment Y then read from (PCL)+Y |
| `X_CLREOLZ` | utility | -- | Determine fill char ($A0 or $20) and clear line |

## Data Structures

### Key Zero-Page Locations

| Address | Name | Description |
|---------|------|-------------|
| $24 | CH | Cursor horizontal position (0-39 or 0-79) |
| $25 | CV | Cursor vertical position (0-23) |
| $28/$29 | BASL/BASH | Base address of current screen line |
| $2A/$2B | BAS2L/BAS2H | Secondary base address (scroll source) |
| $21 | WNDWDTH | Window width (40 or 80) |
| $22 | WNDTOP | Window top row |
| $23 | WNDBTM | Window bottom row (exclusive) |
| $32 | INVFLG | Inverse flag ($FF=normal, $3F=inverse) |

### Screen Hole Variables

| Address | Name | Description |
|---------|------|-------------|
| $57B | OURCH | 80-column cursor horizontal position |
| $5FB | OURCV | 80-column cursor vertical position |
| $47B | OLDCH | Previous CH value (change detection) |
| $4FB | MODE | Video mode flags (M_PASCAL, M_1, M_2, M_4, M_6) |

### ESCOUT Translation Table

4-byte table: `'J','K','M','I'` mapping escape input characters to standard
Apple II cursor movement codes (J=left, K=right, M=down, I=up).

## Architecture Notes

### Calling Convention
All routines are reached via RTS dispatch from MON.DISPATCHER. On entry:
- A = original caller's accumulator (recovered from stack position 10,S)
- X = original caller's X register (preserved by dispatcher via TXY/TYX)
On exit: RTS returns to FFEXIT, which saves A and RTLs to original caller.

### 40-Column Direct Memory Access
The 40-column routines manipulate text page 1 ($0400-$07FF) directly using
indirect addressing through BASL/BASH. The Apple II text page has an interleaved
layout where consecutive screen rows are NOT at consecutive memory addresses;
VTABCZ computes the correct base address for a given CV value.

### 80-Column Delegation Pattern
The `B_` routines delegate to `X_xx` entry points in the slot 3 shared ROM
($C800 space). These entry points handle the complexity of 80-column text,
which uses both main and auxiliary memory banks for alternating character columns.
After delegation, the routines synchronize the 40-column zero-page variables
(CH, CV, BASL) with the 80-column state (OURCH, OURCV).

### Text Page 2 Shadowing (B_RESETX)
`B_RESETX` configures the SHADOW register ($C035):
- Bit 5: Text page 2 shadowing (set via SETTEXT2REG)
- Bit 3: Super hi-res shadow inhibit (set to disable SHR shadowing)
The MODE byte ($4FB) is destroyed (set to $FF) to force the dispatcher into
40-column paths until a new mode is established.

### Fill Character Logic (X_CLREOLZ)
The blank character used for clearing depends on character set and inverse state:
- Normal charset (ALTCHARSET off): $A0 (space with high bit = normal attribute)
- Alt charset + normal mode (INVFLG=$FF): $A0
- Alt charset + inverse mode (INVFLG<>$FF): $20 (inverse space)

### READPCY Memory Access
`READPCY`/`READPCY1` read bytes from the disassembler's 24-bit program counter
(PCL/PCH/PCB + Y offset). They use PCYTOA3 to compute the effective address and
READBYTE to perform the actual long-addressed read with bank switching. All
registers and flags are preserved across the call.

## Cross-References

- **MON.DISPATCHER.aii** -- Dispatches calls to these routines via DISPATCHTBL
- **SLOT3.C8.CF.aii** -- Contains X_FF, X_GS, X_VT, X_GSEOLZ, SCROLLUP, BIN,
  CSETUP, VTABC, and other 80-column implementation routines
- **AUTOSTART.aii** -- Contains VTABCZ, BASCALCC, KEYIN, CLR40, COUT, and other
  main monitor routines called or bridged by this module
- **MISC.MON.aii** -- Contains READBYTE, PCYTOA3, and the reverse dispatcher
- **C3XXCODE.aii** -- Contains QUIT, C3IN entry points for 80-col activation/deactivation
- **Firmware.Equates.aii** -- Defines ALTCHARSET, RD80VID, SHADOW, RDCXROM,
  SETAN0/1, CLRAN2/3 soft-switch addresses