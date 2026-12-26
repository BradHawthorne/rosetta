# Slot 3 Video Firmware Function Map

| Property | Value |
|----------|-------|
| Component | Slot 3 Video Firmware Function Map |
| Location | Bank $FF |
| Address Range | $FFC800 - $FFCFFF |
| Size | 2,048 bytes |


**Sources:** `GSFirmware/Monitor/C3XXCODE.aii`, `GSFirmware/Monitor/SLOT3.C8.CF.aii`
**ROM Location:** Bank $FF ($FFC300-$FFC3FF, $FFC800-$FFCFFF)

---

## $C300-$C3FF: Slot ROM Space (Always Visible)

These routines are in the 256-byte slot ROM space and do NOT require claiming $C800 space. Critical for maintaining Apple IIe compatibility.

### Primary Entry Points

| Address | Label | Description |
|---------|-------|-------------|
| $C300 | (entry) | Main entry point (SEP #$40, BVS to BASICENT) |
| $C305 | BASICIN | BASIC input entry (SEC, then BASICENT) |
| $C307 | BASICOUT | BASIC output entry (CLC, CLV, then BASICENT) |

### Pascal 1.1 Protocol Header

| Address | Label | Description |
|---------|-------|-------------|
| $C309 | (signature) | $01 - Generic signature byte |
| $C30A | (device) | $88 - Device type (80-column video) |
| $C30B | JPINIT | Offset to Pascal INIT routine |
| $C30C | JPREAD | Offset to Pascal READ routine |
| $C30D | JPWRITE | Offset to Pascal WRITE routine |
| $C30E | JPSTAT | Offset to Pascal STATUS routine |

### 128K Memory Support

| Address | Label | Description |
|---------|-------|-------------|
| $C311 | MOVEC | JMP to memory move (main↔aux bank) |
| $C314 | XFER | Transfer control cross-bank |

### Internal Routines ($C3xx)

| Address | Label | Description |
|---------|-------|-------------|
| $C320 | BASICENT | Common BASIC entry (sets up, jumps to $C8) |
| $C340 | JBASINIT | JMP to BASICINIT in $C800 |
| $C344 | JPINIT | Claims $C8, JMP to PINIT |
| $C348 | JPREAD | Claims $C8, JMP to PASCALREAD |
| $C34C | JPWRITE | Claims $C8, JMP to PWRITE |
| $C350 | JPSTAT | Claims $C8, handles status request |
| $C360 | PSTERR | Return status error (X=3) |
| $C364 | PNOTRDY | Return not ready (C=0) |
| $C370 | SETC8 | Set MSLOT, claim $C800 space |
| $C3E0 | FIXCURSHIFTER | Reset cursor blink counter |
| $C3F0 | ESCIN | Escape input translation table |

---

## $C800-$CFFF: Expansion ROM Space (Shared)

These routines require that Slot 3 has claimed the $C800 space by reading any address in $C300-$C3FF.

### Initialization ($C800-$C840)

| Address | Label | Description |
|---------|-------|-------------|
| $C800 | PINIT1_0 | Pascal 1.0 init (legacy, JMP to PINIT1_0) |
| $C803 | BASICINIT | Full BASIC initialization |
| $C810 | C3HOOKS | Set CSW/KSW to $C307/$C305 |
| $C820 | GETKEY | Wait for keypress, update RND seed |

### Pascal I/O Hooks ($C84D-$C9AF)

| Address | Label | Description |
|---------|-------|-------------|
| $C84D | (maintained) | JMP to JPREAD (Pascal 1.0 input hook) |
| $C850 | BOUT | Binary output from Monitor |
| $C854 | BIN | Binary input from Monitor |
| $C858 | C8BASIC | Common BASIC in/out handler |
| $C9AA | (maintained) | Pascal 1.0 output (LDA CHAR, JMP JPWRITE) |
| $C9B0 | PINIT | Pascal standard init (M_PASCAL+M_MOUSE) |
| $C9B5 | PINIT2 | Common Pascal init path |
| $C9C0 | PASCALREAD | Pascal character input |
| $C9D0 | PWRITE | Pascal character output |

### Character Output ($C860-$C9A0)

| Address | Label | Description |
|---------|-------|-------------|
| $C860 | BPRINT | BASIC print character (main output) |
| $C8A0 | BIORET | Exit from BASIC I/O, restore regs |
| $C900 | BINPUT | BASIC input with cursor display |
| $C910 | BINPUT4 | Input loop: show cursor, wait for key |

### Escape Sequence Processing ($CA00-$CAB0)

| Address | Label | Description |
|---------|-------|-------------|
| $CA00 | ESCAPING | Main escape handler |
| $CA40 | @1 | Escape key lookup loop |
| $CA50 | @2 | Execute escape function |
| $CA60 | @3 | Check special escapes (Ctrl-D/E/Q) |
| $CA80 | ESCCHAR | Control char table for escape keys |
| $CA98 | ESCTAB | ASCII keys recognized in escape mode |
| $CAA9 | ESCNUM | Number of escape keys |

### Cursor Management ($CB00-$CB70)

| Address | Label | Description |
|---------|-------|-------------|
| $CB00 | CSETUP | Sync cursor from user CH/CV changes |
| $CB10 | GETCUR | Get current cursor position |
| $CB20 | GETCUR2 | Set OURCH, handle 80-col CH pinning |
| $CB30 | DECCHFF | Decrement cursor horizontal |
| $CB40 | DECCHFF2 | Continue decrement, store |
| $CB50 | WDTCHFF | Set cursor to window width - 1 |
| $CB70 | BASCALCC | Calculate screen base from CV |

### Control Character Dispatch ($CB80-$CBFF)

| Address | Label | Description |
|---------|-------|-------------|
| $CB80 | CTLCHAR0 | Execute CTL only if M_CTL=0 |
| $CB90 | CTLCHAR | Always execute CTL character |
| $CBC0 | CTLADL | Low byte address table |
| $CBE0 | CTLADH | High byte address table (bit 7=always) |

### Control Character Handlers ($CC00-$CD40)

| Address | Label | Description |
|---------|-------|-------------|
| $CC00 | X_CUR_ON | Cursor on (Pascal) - ENQ handler |
| $CC10 | X_CUR_OFF | Cursor off (Pascal) - ACK handler |
| $CC20 | X_BELLC | Ring bell - BEL handler |
| $CC40 | X_BS | Backspace - BS handler |
| $CC60 | X_CR | Carriage return - CR handler |
| $CC80 | X_EM | Home cursor - EM handler |
| $CCA0 | X_FS | Forward space - FS handler |
| $CCC0 | X_US | Reverse line feed - US handler |
| $CCE0 | X_SO | Normal video - SO handler |
| $CD00 | X_SI | Inverse video - SI handler |
| $CD10 | X_CHCUR | Change cursor - RS handler |

### Line Feed & Scrolling ($CD20-$CDB0)

| Address | Label | Description |
|---------|-------|-------------|
| $CD20 | X_LF | Line feed - LF handler |
| $CD40 | SCROLLDN | Scroll window down - SYN handler |
| $CD50 | SCROLLUP | Scroll window up (also for X_LF) |
| $CD60 | SCROLLIT | Common scroll routine (speed-optimized) |

### Clear Routines ($CDB0-$CE00)

| Address | Label | Description |
|---------|-------|-------------|
| $CDB0 | X_VT | Clear to end of screen - VT handler |
| $CDD0 | X_FF | Home and clear screen - FF handler |
| $CDE0 | X_SUB | Clear current line - SUB handler |
| $CDF0 | X_GS | Clear to end of line - GS handler |
| $CE00 | X_GSEOLZ | Clear from Y to end of line |
| $CE20 | CLR40 | Clear line (40-column) |
| $CE30 | CLR80 | Clear line (80-column) |
| $CE50 | CLRHALF | Clear right half (for 40→80 convert) |

### Mode Switching ($CE60-$CEC0)

| Address | Label | Description |
|---------|-------|-------------|
| $CE60 | X_DC1 | Enter 40-column mode - DC1 handler |
| $CE80 | X_DC1A | 40-column: do screen conversion |
| $CEA0 | X_DC1B | Complete mode switch |
| $CEB0 | X_DC2 | Enter 80-column mode - DC2 handler |
| $CEC0 | DO40 | Set 40-column window parameters |
| $CED0 | FULL40 | Set full 40-column window |
| $CEE0 | FULL80 | Set full 80-column window |
| $CEF0 | SAVWDTH | Common window setup |
| $CF00 | SETTOP | Set WNDTOP for text/graphics |

### Mouse Text ($CF10-$CF30)

| Address | Label | Description |
|---------|-------|-------------|
| $CF10 | MOUSEOFF | Disable MouseText - CAN handler |
| $CF20 | MOUSEON | Enable MouseText - ESC handler |

### Quit/Exit ($CF30-$CF70)

| Address | Label | Description |
|---------|-------|-------------|
| $CF30 | X_NAK | Quit firmware - NAK handler |
| $CF40 | X_NAK2 | Internal quit (force 40-col, reset hooks) |
| $CF50 | QUIT | Turn off 80-column mode |
| $CF60 | QUIT2 | Clear alternate charset, destroy MODE |
| $CF70 | SETCOUT1 | Set CSW to COUT1 |
| $CF80 | SETKEYIN | Set KSW to KEYIN |

### Screen Mode Conversion ($CF90-$D000)

| Address | Label | Description |
|---------|-------|-------------|
| $CF90 | SCRN84 | Convert 80 to 40 columns |
| $CFB0 | SCRN48 | Convert 40 to 80 columns |
| $CFD0 | SCRNRET | Common exit for conversion |

### Cursor Vertical ($CFE0-$CFF0)

| Address | Label | Description |
|---------|-------|-------------|
| $CFE0 | VTABC | Set BASL from CV, update OURCV |
| $CFF0 | VTABCZ | Set BASL with window left offset |

---

## Character Pick/Store Routines

| Address | Label | Description |
|---------|-------|-------------|
| $D000 | UPSHFT | Upshift lowercase to uppercase |
| $D010 | PICKY | Pick character from screen |
| $D040 | PPICKY | Pascal pick (save Y, call PICKY) |
| $D050 | PPICKY2 | Inner pick loop |
| $D080 | STORCH | Store character with inverse handling |
| $D0A0 | STORY | Store character at cursor |
| $D0C0 | PSTORY | Pascal store |
| $D0E0 | PSTORY2 | Inner store logic |

---

## Escape Cursor Display

| Address | Label | Description |
|---------|-------|-------------|
| $D100 | ESCON | Turn on escape cursor (+) |
| $D120 | ESCON2 | Store escape cursor |
| $D130 | ESCON4 | Restore registers |
| $D140 | ESCON6 | RTS exit |
| $D150 | ESCOFF | Turn off escape cursor |

---

## Pascal Cursor Invert

| Address | Label | Description |
|---------|-------|-------------|
| $D180 | PASINV | Invert character for Pascal cursor |

---

## Pascal Zero Page Setup

| Address | Label | Description |
|---------|-------|-------------|
| $D1C0 | PSETUP | Set up ZP for Pascal I/O |

---

## GOTOXY Processing

| Address | Label | Description |
|---------|-------|-------------|
| $D200 | GETX | Process GOTOXY X/Y coordinates |
| $D220 | PSETX | Store X coordinate |
| $D240 | DOBASL | Update OLDBASL/H for Pascal |
| $D260 | PWRITERET | Exit with cursor display |
| $D280 | PCTL | Pascal control character |
| $D2A0 | STARTXY | Start GOTOXY sequence |

---

## ROM Copy to Language Card

| Address | Label | Description |
|---------|-------|-------------|
| $D300 | COPYROM | Copy F8 ROM to language card RAM |
| $D340 | @1 | Determine LC bank configuration |
| $D360 | @2 | Set up copy |
| $D380 | @11 | Copy loop ($F800-$FFFF) |
| $D3A0 | @22 | Exit point |

---

## Cursor Display

| Address | Label | Description |
|---------|-------|-------------|
| $D400 | SHOWCUR | Display cursor character |
| $D420 | SHOWCUR2 | Inverse cursor display |
| $D440 | SHOWCUR4 | Custom/checker cursor |

---

## Update (Cursor Blink & Key Check)

| Address | Label | Description |
|---------|-------|-------------|
| $D500 | UPDATE | Main update routine |
| $D520 | @1 | Check CURSHIFTER countdown |
| $D540 | (cursor swap) | Swap cursor characters |
| $D580 | (key check) | Check for keypress |

---

## Hooks Setup

| Address | Label | Description |
|---------|-------|-------------|
| $D600 | SETHOOKS | Set CSW/KSW to $C3 hooks |

---

## Keyboard Input (Event Manager Aware)

| Address | Label | Description |
|---------|-------|-------------|
| $D700 | XRDKBD | Read keyboard (Event Manager integration) |
| $D720 | XBITKBD | Test keyboard (non-blocking) |
| $D740 | XBKB2 | Direct $C000 keyboard test |
| $D760 | TSTNXTEVENT | Check Event Manager for events |
| $D780 | TSTNXTEVENT2 | Process desk accessory event |
| $D7A0 | NOEVMKEYS | No Event Manager keys available |
| $D7C0 | GETEVMEVENT | Get key from Event Manager |
| $D7E0 | CALLEVM | Call Event Manager GetNextEvent |

---

## Function Calling Conventions

### BASIC Mode

```asm
; Initialize 80-column mode
        JSR $C300           ; Claims $C8, initializes

; After PR#3, output goes through CSW ($36-37) = $C307
        LDA #'A'+$80        ; Character with high bit set
        JSR $FDED           ; COUT → CSW → $C307 → BPRINT

; Input goes through KSW ($38-39) = $C305
        JSR $FD0C           ; KEYIN → KSW → $C305 → BINPUT
```

### Pascal Mode

```asm
; Initialize
        JSR $C30B           ; Pascal INIT (offset in protocol header)
        ; OR
        JSL >$FFC9B0        ; Direct call to PINIT

; Output (high bit clear = normal, set = inverse)
        LDA #'A'            ; Character
        JSR $C30D           ; Pascal WRITE

; Input
        JSR $C30C           ; Pascal READ
        ; Returns character in A, X=0 if success
```

### 128K Memory Support

```asm
; MOVEC: Copy memory across banks
; Set up: A1=source start, A2=source end, A4=dest
        LDA #<SOURCE        ; Source start
        STA A1L
        LDA #>SOURCE
        STA A1H
        LDA #<SOURCE_END
        STA A2L
        LDA #>SOURCE_END
        STA A2H
        LDA #<DEST
        STA A4L
        LDA #>DEST
        STA A4H
        SEC                 ; C=1: Main→Aux
        JSR $C311           ; MOVEC
        ; On return: A1=A2+1, A4 updated

; XFER: Transfer execution
        LDA #<TARGET
        STA $3ED
        LDA #>TARGET
        STA $3EE
        SEC                 ; C=1: Go to aux bank
        CLV                 ; V=0: Standard ZP/stack
        JMP $C314           ; XFER (does not return)
```

---

## Internal Helper Functions

These are called within the firmware but follow standard patterns:

| Address | Label | Stack Frame |
|---------|-------|-------------|
| BASCALCC | $CB70 | Input: A=CV; Output: BASL/BASH set |
| VTABC | $CFE0 | Input: none (uses CV); Output: BASL/BASH, OURCV |
| VTABCZ | $CFF0 | Input: none; Output: BASL/BASH with WNDLFT |
| GETCUR | $CB10 | Input: none; Output: Y=cursor position |
| PICKY | $D010 | Input: Y=position; Output: A=character |
| STORY | $D0A0 | Input: A=char, Y=position; Output: stored |
| SCROLLIT | $CD60 | Input: Y=direction (0=down, 1=up) |

---

## Address Summary by Function Category

### Maintained Entry Points (backward compatibility)

| Address | Purpose |
|---------|---------|
| $C300 | Main entry |
| $C305 | BASIC input |
| $C307 | BASIC output |
| $C311 | MOVEC (128K) |
| $C314 | XFER (128K) |
| $C800 | Pascal 1.0 init |
| $C84D | Pascal read hook |
| $C9AA | Pascal write hook |

### Speed-Optimized Routines

| Address | Label | Notes |
|---------|-------|-------|
| $CD60 | SCROLLIT | Switches to 2.8MHz during scroll |
| $D500 | UPDATE | Forces 1MHz for consistent blink timing |
| $D300 | COPYROM | Uses fast mode for ROM copy |

### Event Manager Integration Points

| Address | Label | Tool Call |
|---------|-------|-----------|
| $D700 | XRDKBD | EMStatus ($0606), GetNextEvent ($0A06) |
| $D720 | XBITKBD | EventAvail ($0B06) |

---

## References

- `GSFirmware/Monitor/C3XXCODE.aii` - Slot ROM ($C3xx) source
- `GSFirmware/Monitor/SLOT3.C8.CF.aii` - Expansion ROM ($C800) source
- `GSFirmware/Monitor/BFUNC.80COL.aii` - Monitor integration hooks
- Apple IIGS Firmware Reference, Chapter 7