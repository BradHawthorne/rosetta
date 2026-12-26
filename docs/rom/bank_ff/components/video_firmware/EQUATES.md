# Slot 3 Video Firmware Equates

| Property | Value |
|----------|-------|
| Component | Slot 3 Video Firmware Equates |
| Location | Bank $FF |
| Address Range | $FFC800 - $FFCFFF |
| Size | 2,048 bytes |


**Sources:** `GSFirmware/Monitor/C3XXCODE.aii`, `GSFirmware/Monitor/SLOT3.C8.CF.aii`
**ROM Location:** Bank $FF ($FFC300-$FFC3FF, $FFC800-$FFCFFF)

---

## Slot ROM Entry Points ($C3xx)

These entry points are in the always-visible slot ROM space and do NOT require claiming $C800.

| Equate | Address | Description |
|--------|---------|-------------|
| C300 | $C300 | Main entry (SEP #$40, BVS to init) |
| BASICIN | $C305 | BASIC input entry (after PR#3) |
| BASICOUT | $C307 | BASIC output entry (after PR#3) |

### Pascal 1.1 Protocol Header ($C309-$C30E)

| Equate | Address | Value | Description |
|--------|---------|-------|-------------|
| P11_GENERIC | $C309 | $01 | Generic device signature byte |
| P11_DEVICE | $C30A | $88 | Device signature (80-column video) |
| P11_INIT | $C30B | offset | Offset to PINIT routine |
| P11_READ | $C30C | offset | Offset to PREAD routine |
| P11_WRITE | $C30D | offset | Offset to PWRITE routine |
| P11_STATUS | $C30E | offset | Offset to PSTATUS routine |

### 128K Memory Support Entry Points

| Equate | Address | Description |
|--------|---------|-------------|
| MOVEC | $C311 | Memory move across banks (JMP) |
| XFER | $C314 | Transfer control cross-bank |

---

## Expansion ROM Entry Points ($C8xx)

These require that Slot 3 has claimed the $C800 space.

| Equate | Address | Description |
|--------|---------|-------------|
| PINIT1_0 | $C800 | Pascal 1.0 video initialization |
| BASICINIT | $C803 | BASIC video initialization |
| PREAD | $C84D | Pascal 1.0 input hook (JMP) |
| PWRITE | $C9AA | Pascal 1.0 output hook (JMP) |
| SCROLLIT | $CA00 | Screen scroll routine |
| SCRN48 | $CB00 | Convert 40 to 80 columns |
| SCRN84 | $CB80 | Convert 80 to 40 columns |
| UPDATE | $CC00 | Cursor blink update |
| XRDKBD | $CD00 | Read keyboard (Event Manager aware) |
| XBITKBD | $CD40 | Test keyboard (Event Manager aware) |
| COPYROM | $CE00 | Copy F8 ROM to language card |

---

## Mode Byte Flags ($57B)

The MODE byte controls all video firmware behavior.

| Equate | Value | Bit | Description |
|--------|-------|-----|-------------|
| M_PASCAL | $80 | 7 | Pascal mode active (no auto-LF on CR) |
| M_PAS1_0 | $40 | 6 | Pascal 1.0 compatibility mode |
| M_MOUSE | $20 | 5 | MouseText disabled when SET |
| M_CTL2 | $10 | 4 | Control characters disabled |
| M_GOXY | $08 | 3 | GOTOXY sequence in progress |
| M_CURSOR | $04 | 2 | Cursor display disabled (Pascal) |
| M_VMODE | $02 | 1 | Inverse video mode |
| M_CTL | $01 | 0 | Escape/control processing enabled |

### Mode Byte Combinations

| Value | Mode | Description |
|-------|------|-------------|
| $00 | BASIC | Normal BASIC 40/80 column mode |
| $A0 | Pascal | M_PASCAL + M_MOUSE (standard Pascal) |
| $E0 | Pascal 1.0 | M_PASCAL + M_PAS1_0 + M_MOUSE |
| $FF | Invalid | Firmware destroyed (after QUIT) |

---

## Control Characters

### Always Executed (regardless of mode flags)

| Equate | Value | Handler | Description |
|--------|-------|---------|-------------|
| BEL | $07 | X_BELLC | Ring bell |
| BS | $08 | X_BS | Backspace |
| LF | $0A | X_LF | Line feed (scroll if at bottom) |
| CR | $0D | X_CR | Carriage return (+LF in BASIC) |

### Mode-Dependent Execution

| Equate | Value | Handler | Description |
|--------|-------|---------|-------------|
| ENQ | $05 | X_CUR_ON | Cursor on (Pascal only) |
| ACK | $06 | X_CUR_OFF | Cursor off (Pascal only) |
| VT | $0B | X_VT | Clear to end of screen |
| FF | $0C | X_FF | Home and clear |
| SO | $0E | X_SO | Normal video |
| SI | $0F | X_SI | Inverse video |
| DC1 | $11 | X_DC1 | Enter 40-column mode |
| DC2 | $12 | X_DC2 | Enter 80-column mode |
| NAK | $15 | X_NAK | Quit (PR#0/IN#0) |
| SYN | $16 | SCROLLDN | Scroll down |
| ETB | $17 | SCROLLUP | Scroll up |
| CAN | $18 | MOUSEOFF | Mouse text off |
| EM | $19 | X_EM | Home cursor (no clear) |
| SUB | $1A | X_SUB | Clear current line |
| ESC | $1B | MOUSEON | Mouse text on |
| FS | $1C | X_FS | Cursor right |
| GS | $1D | X_GS | Clear to end of line |
| RS | $1E | X_CHCUR | Change cursor character |
| US | $1F | X_US | Cursor up (reverse line feed) |

---

## Screen Hole Addresses

Screen holes are unused bytes in the text page memory map, repurposed as firmware variables.

### Slot 0 Screen Holes ($478-$47F)

| Equate | Address | Description |
|--------|---------|-------------|
| CURSOR | $478 | Cursor style byte ($00=inverse, $FF=checker) |
| CURSHIFTER | $479 | Cursor blink rate countdown |
| NXTCUR | $47A | Next/alternating cursor character |
| CHGCURFLG | $47B | Change cursor flag ($81=pending) |
| SYSTEMSPD | $4FB | System speed mask for CYAREG restore |

### Slot 3 Screen Holes ($578-$57F, $5FB)

| Equate | Address | Description |
|--------|---------|-------------|
| OLDBASL | $578 | Previous BASL (Pascal save) |
| OLDBASH | $579 | Previous BASH (Pascal save) |
| MODE | $57B | Mode flags (see Mode Byte section) |
| XCOORD | $5FB | GOTOXY X coordinate |

### Slot 6 Screen Holes ($678, $6FB)

| Equate | Address | Description |
|--------|---------|-------------|
| OURCV | $678 | Firmware's cursor vertical position |
| OURCH | $6FB | Firmware's cursor horizontal position |

---

## Cursor Styles

| Equate | Value | Description |
|--------|-------|-------------|
| CUR_INVERSE | $00 | Inverse cursor (XOR $80) |
| CUR_CHECKER | $FF | Checkerboard cursor |

Any other value is displayed directly (ANDed with INVFLG mask).

---

## Window Bounds (Zero Page)

Standard Apple II text windowing variables.

| Equate | Address | Description |
|--------|---------|-------------|
| WNDLFT | $20 | Window left edge column |
| WNDWDTH | $21 | Window width (40 or 80) |
| WNDTOP | $22 | Window top row |
| WNDBTM | $23 | Window bottom row |
| CH | $24 | Cursor horizontal position |
| CV | $25 | Cursor vertical position |
| BASL | $28 | Screen base address low |
| BASH | $29 | Screen base address high |
| BARONE | $28 | Alternate name (printer mode flag) |
| INVFLG | $32 | Inverse/flash mode ($FF=normal, $7F=inverse) |

---

## Text Page Addresses

| Equate | Address | Description |
|--------|---------|-------------|
| TXTPAGE1 | $0400 | Primary text page base |
| TXTPAGE2 | $0800 | Secondary text page base |
| AUXMEM | $E00000 | Auxiliary memory base (bank $E0) |

---

## Soft Switches

### Video Mode Switches

| Equate | Address | Description |
|--------|---------|-------------|
| TXTCLR | $C050 | Enable graphics mode |
| TXTSET | $C051 | Enable text mode |
| MIXCLR | $C052 | Disable mixed mode |
| MIXSET | $C053 | Enable mixed mode (4 lines text) |
| PAGE1 | $C054 | Select page 1 |
| PAGE2 | $C055 | Select page 2 |
| LORES | $C056 | Enable lo-res graphics |
| HIRES | $C057 | Enable hi-res graphics |

### 80-Column Mode Switches

| Equate | Address | Description |
|--------|---------|-------------|
| CLR80COL | $C00C | Disable 80-column mode (40-col) |
| SET80COL | $C00D | Enable 80-column mode |
| CLR80VID | $C00E | 40-column display |
| SET80VID | $C00F | 80-column display |

### Read Switches (status)

| Equate | Address | Description |
|--------|---------|-------------|
| RD80VID | $C01F | Read: bit 7 = 80-column active |
| RDALTCHAR | $C01E | Read: bit 7 = alternate charset active |
| ALTCHARSET | $C01E | Alias for RDALTCHAR |
| RDLCRAM | $C012 | Read: bit 7 = LC RAM read enabled |
| RDLCBNK2 | $C011 | Read: bit 7 = LC bank 2 active |

### Character Set Switches

| Equate | Address | Description |
|--------|---------|-------------|
| CLRALTCHAR | $C00E | Normal character set |
| SETALTCHAR | $C00F | Alternate character set (MouseText) |

---

## State Register (IIGS-Specific)

| Equate | Address | Description |
|--------|---------|-------------|
| STATEREG | $C068 | Memory state register |
| CYAREG | $C036 | Speed/configuration register |

### STATEREG Bits

| Bit | Value | Description |
|-----|-------|-------------|
| 7 | $80 | ALTZP - Alternate zero page |
| 6 | $40 | PAGE2 - Page 2 access |
| 5 | $20 | RAMRD - Read from aux RAM |
| 4 | $10 | RAMWRT - Write to aux RAM |

### CYAREG Bits

| Bit | Value | Description |
|-----|-------|-------------|
| 7 | $80 | Fast mode (2.8MHz) |
| 6-0 | — | Other configuration bits |

---

## Speed Control

| Equate | Value | Description |
|--------|-------|-------------|
| SPEED_FAST | $80 | Fast mode bit (2.8MHz) |
| SPEED_SLOW | $00 | Normal speed (1MHz) |

The firmware temporarily sets fast mode during scrolling and cursor updates for flicker-free display.

---

## Event Manager Integration

| Equate | Address | Description |
|--------|---------|-------------|
| EVMKEYBUFF | $E11428 | Event Manager keyboard buffer |
| EVMKEY | $E11428 | Key character from Event Manager |
| WHATEVENT | $E1142A | Event type from GetNextEvent |
| EMACTIVE | $E11400 | Event Manager active flag |

### Event Manager Tool Calls

| Equate | Value | Description |
|--------|-------|-------------|
| EMTN | $06 | Event Manager tool number |
| ACTFN | $06 | EMStatus function number |
| GNEFN | $0A | GetNextEvent function number |
| EAFN | $0B | EventAvail function number |

### Event Mask Bits

| Equate | Value | Description |
|--------|-------|-------------|
| mDownMask | $0002 | Mouse down event |
| keyDownMask | $0008 | Key down event |
| autoKeyMask | $0020 | Auto-repeat key event |
| deskAccMask | $0400 | Desk accessory event |

Combined mask used by XRDKBD: $0428 (keyDown + autoKey + deskAcc)

---

## Monitor ROM Entry Points

| Equate | Address | Description |
|--------|---------|-------------|
| KEYIN | $FD0C | Monitor keyboard input |
| COUT1 | $FDF0 | Monitor character output |
| BELL1 | $FBE4 | Monitor bell routine |
| BASCALC | $FBC1 | Monitor base address calculation |

---

## Keyboard Hardware

| Equate | Address | Description |
|--------|---------|-------------|
| KBD | $C000 | Keyboard data (read) |
| KBDSTRB | $C010 | Keyboard strobe (clear) |

---

## I/O Hooks

| Equate | Address | Description |
|--------|---------|-------------|
| CSWL | $36 | Character output hook low |
| CSWH | $37 | Character output hook high |
| KSWL | $38 | Keyboard input hook low |
| KSWH | $39 | Keyboard input hook high |

---

## Peripheral ROM Claiming

| Equate | Address | Description |
|--------|---------|-------------|
| CLRROM | $CFFF | Read to release $C800 claim |
| MSLOT | $07F8 | Active slot marker ($Cn) |

---

## 128K Memory Support

### MOVEC Input Parameters (Zero Page)

| Equate | Address | Description |
|--------|---------|-------------|
| A1L | $3C | Source start address low |
| A1H | $3D | Source start address high |
| A2L | $3E | Source end address low |
| A2H | $3F | Source end address high |
| A4L | $42 | Destination start low |
| A4H | $43 | Destination start high |

### XFER Parameters

| Equate | Address | Description |
|--------|---------|-------------|
| XFERL | $3ED | Transfer address low |
| XFERH | $3EE | Transfer address high |

---

## Language Card

| Equate | Address | Description |
|--------|---------|-------------|
| SETSTDZP | $C008 | Standard zero page |
| SETALTZP | $C009 | Alternate zero page |
| F8VERSION | $FFFE | ROM version signature location |
| GOODF8 | $06 | Expected F8 ROM signature |

---

## Error Returns

| Equate | Value | Description |
|--------|-------|-------------|
| PNOERR | $00 | Pascal: No error (X register) |
| PSTERR | $03 | Pascal: Bad status request code |

---

## Escape Sequence Tables

### ESCCHAR - Control codes to execute

| Index | Value | Function |
|-------|-------|----------|
| 0 | $0C | @ = Form feed (home/clear) |
| 1 | $1C | A = Cursor right |
| 2 | $08 | B = Backspace |
| 3 | $0A | C = Line feed |
| 4 | $1F | D = Cursor up |
| 5 | $1D | E = Clear to EOL |
| 6 | $0B | F = Clear to EOS |
| 7 | $9F | I = Cursor up (stay escape) |
| 8 | $88 | J = Backspace (stay escape) |
| 9 | $9C | K = Cursor right (stay escape) |
| 10 | $8A | M = Line feed (stay escape) |
| 11 | $11 | 4 = 40-column mode |
| 12 | $12 | 8 = 80-column mode |

Note: Bit 7 set ($80+) means "stay in escape mode after execution"

### ESCTAB - Keys recognized in escape mode

`@`, `A`, `B`, `C`, `D`, `E`, `F`, `I`, `J`, `K`, `M`, `4`, `8`, plus arrow keys ($08, $0A, $0B, $15)

---

## Bank Addresses for Native Mode

| Equate | Value | Description |
|--------|-------|-------------|
| MAINBANK | $000000 | Main memory bank (00) |
| AUXBANK | $010000 | Auxiliary memory bank (01) |
| DISPATCH1 | $E10000 | Tool Locator dispatch entry |

---

## Miscellaneous

| Equate | Address | Description |
|--------|---------|-------------|
| CHAR | $06 | Temporary character storage |
| TEMP1 | $FA | Temporary storage |
| BAS2L | $08 | Secondary base address low |
| BAS2H | $09 | Secondary base address high |
| RNDL | $4E | Random number seed low |
| RNDH | $4F | Random number seed high |
| YSAV1 | $35 | Y register save (Monitor) |