# autostart.aii -- Auto-Start Monitor ROM

| Property | Value |
|----------|-------|
| Component | autostart.aii -- Auto-Start Monitor ROM |
| Location | Bank $FF |
| Address Range | $FF7600 - $FFBFFF |
| Size | 18,944 bytes |


## Purpose

This file implements the Apple IIGS Autostart ROM, occupying the $F800-$FFFF address
space. It provides the classic Apple II monitor entry points maintained since the
original Apple II (1977), extended for the 65816 processor and IIGS-specific features.
The code handles:

- Hardware reset and cold/warm boot sequencing
- Boot device scanning (slots 7-1, AppleTalk, RAM/ROM disk)
- Lo-res graphics primitives (PLOT, HLINE, VLINE, CLRSCR)
- Text I/O: COUT, VIDOUT, BASCALC, VTAB, CR, LF, HOME, SCROLL
- Character output utilities: PRBYTE, PRHEX, PRBLNK
- Keyboard input: KEYIN, RDCHAR, GETLN (line editor)
- Escape sequence handling for cursor movement
- Memory operations: MOVE, VERIFY, block fill
- Bell routines (dispatch to bank $FF speaker code)
- Bank-switching utilities for calling native-mode code in bank $FF
- Monitor command parser (CHRTBL/SUBTBL dispatch tables)
- Interrupt handler entry points (IRQ, BRK)
- Machine identification bytes

The 65816 runs in emulation mode for Apple II compatibility, switching to native
mode only for IIGS-specific operations via the GOTOBANKFF dispatcher.

## Key Routines

| Routine | Address | Description |
|---------|---------|-------------|
| PLOT | $F800 | Plot single lo-res pixel at (Y=X, A=Y) |
| PLOT1 | $F80E | Plot with pre-calculated base and mask (XOR nibble replace) |
| HLINE | $F819 | Draw horizontal lo-res line from (Y,A) to (H2,A) |
| VLINE | $F828 | Draw vertical lo-res line from (Y,A) to (Y,V2) |
| CLRSCR | $F832 | Clear full lo-res screen (48 rows) |
| CLRTOP | $F836 | Clear graphics portion only (40 rows, leave text window) |
| GBASCALC | $F847 | Calculate lo-res/text base address -> GBASL/GBASH |
| SETCOL | $F864 | Set lo-res COLOR byte (duplicates nibble) |
| SCRN | $F871 | Read lo-res pixel color at (Y,A) |
| DBTOE1 | -- | Set Data Bank Register to $E1 (aux memory access) |
| GOTOBANKFF | -- | Universal dispatch to bank $FF native-mode routines |
| MAINSIDE | -- | Return from native mode to emulation mode |
| SETMEMORY00 | -- | Zero main RAM $0800-$BFFF (cold start, uses MVN) |
| INSDS2 | $F88E | Get 6502-compatible instruction length |
| GET816LEN | $F890 | Get full 65816 instruction length |
| INSTDSP | $F8D0 | Disassemble one instruction at PC |
| PRNTYX/PRNTAX | $F940/$F941 | Print hex values (Y then X, or A then X) |
| PRBLNK/PRBL2 | $F948/$F94A | Print 3 spaces / X spaces |
| PCADJ | $F953 | Adjust PC by instruction length or branch displacement |
| TEXT2COPY | $F962 | Toggle text page 2 auto-copy to bank $E0 (VBL task) |
| NEWRESET2 | -- | Cold start: zero memory, show title, init, check Control Panel |
| D2D | -- | Disk ][ detection (scan slots 4-7, check ROM signature bytes) |
| T480CARD | -- | Test for 80-column card in slot 3 |
| OLDIRQ | $FA40 | IRQ/BRK vector redirect to IIGS handler |
| BREAK | $FA4C | BRK handler: save registers, vector through BRKV ($03F0) |
| RESET | $FA62 | Main reset vector: init hardware, validate warm start, boot |
| PWRUP | $FAA6 | Cold start: set page-3 vectors, begin boot scan |
| SLOOP | $FABA | Boot scan loop: check slot ROM IDs ($20,$00,$03), JMP to boot |
| WHO2BOOT | -- | Read startup preference from battery RAM, dispatch boot |
| INIT | $FB2F | Initialize video: text mode, page 1, lo-res, clear status |
| SETTXT | $FB39 | Switch to full-screen text mode |
| SETGR | $FB40 | Switch to lo-res graphics (mixed mode, 4-line text window) |
| SETWND | $FB4B | Set text window boundaries (top, left, width, bottom) |
| TABV | $FB5B | Vertical tab to row in A |
| SETPWRC | $FB6F | Compute reset validation byte (SOFTEV+1 XOR $A5) |
| VIDWAIT | $FB78 | Check for Ctrl-S pause during output |
| VERSION | $FBB3 | ROM version byte ($06 for IIGS) |
| BASCALC | $FBC1 | Calculate text base address -> BASL/BASH |
| BELL1 | $FBDD | Ring bell (dispatch to bank $FF speaker routine) |
| PREAD | $FB1E | Read paddle value (0-255) for paddle X |
| STORADV | $FBF0 | Store character at cursor and advance |
| ADVANCE | $FBF4 | Advance cursor right (wrap + LF if past window edge) |
| VIDOUT | $FBFD | Main video output (handles 40/80 col routing) |
| BS | $FC10 | Backspace: cursor left with wrap to previous line |
| UP | $FC1A | Cursor up (stop at WNDTOP) |
| VTAB | $FC22 | Set cursor to line in CV, recalculate base address |
| HOME | $FC58 | Clear window and home cursor |
| CR | $FC62 | Carriage return: CH=0 then line feed |
| LF | $FC66 | Line feed: CV++ with scroll at bottom |
| SCROLL | $FC70 | Scroll window up one line (dispatch to bank $FF) |
| CLREOL | -- | Clear to end of line |
| CLREOP | $FC42 | Clear to end of page |
| COUT | $FDED | Character output through CSW hook vector |

## Data Flow

```
Power-On / RESET Button:
  CPU vectors to RESET ($FA62)
    -> Enable alt mem access (NEWVIDEO bit 0)
    -> Set emulation mode, disable IRQ, clear decimal
    -> NEWRESET (bank $FF early init)
    -> Set STATEREG memory state
    -> GOTOBANKFF(9) for machine init
    -> T480CARD (check 40/80 col preference)
    -> Validate PWREDUP = SOFTEV+1 XOR $A5
       |
       +-- Match: NOFIX -> WARMUPAPTALK -> JMP (SOFTEV)  [warm start]
       |
       +-- No match: PWRUP -> NEWRESET2 -> page-3 vectors -> WHO2BOOT
                                                               |
                                    +--SCAN2BOOT--+  +-specific slot-+  +-AppleTalk-+
                                    |             |  |               |  |           |
                                    v             v  v               v  v           v
                                  SLOOP: scan slots 7->1, check IDs, JMP (LOC0) to boot

Character Output:
  COUT ($FDED) -> JMP (CSWL) [CSW vector]
    -> If 40-col: VIDWAIT (Ctrl-S check) -> VIDOUT -> STORADV/CR/LF/BS/etc.
    -> If 80-col: routes to SLOT3.C8.CF firmware via $C3xx hooks

Lo-Res Graphics:
  SETGR -> TXTCLR + MIXSET + CLRTOP
  PLOT(Y=col, A=row) -> GBASCALC -> PLOT1 (XOR nibble replace)
  HLINE/VLINE: loop calling PLOT/PLOT1

Boot Scan (SLOOP):
  For each slot $C7 down to $C1:
    Read ROM bytes at offsets 1, 3, 5
    Compare with DISKID table ($20, $00, $03)
    If all match: JMP (LOC0) -> slot's boot code
    If none match: NODISK -> display error message
```

## Architecture Notes

### Bank $FF Dispatch Mechanism (GOTOBANKFF)

The monitor runs in emulation mode (bank $00), but many IIGS routines reside in
bank $FF. GOTOBANKFF provides the bridge:
1. Switches to native 65816 mode (CLC + XCE)
2. Saves and forces high speed (CYAREG bit 7)
3. Calls `JSL MDISPATCH` with function code in Y register
4. Restores speed and returns to emulation mode (SEC + XCE)

Dispatch codes include: $00=char output, $04=VTAB, $05=HOME, $06=SCROLL,
$0A=CLREOP, $09=INIT, $93=BRK display, $94=GETNUM, $95=PREAD, $98=NODISK msg,
$99=DISASEM, $9B=BS cursor, $9E=BELL, $A0=BELL2, $A4=title, $A5=REGDSP, etc.

### Monitor Command Tables (CHRTBL/SUBTBL)

The monitor command parser uses two parallel tables:
- CHRTBL: Maps input characters to internal command codes
- SUBTBL: Low bytes of handler addresses (high byte always $FE)

Commands include: G(o), L(ist/disassemble), M(ove), N(ormal), I(nverse),
P(attern search), R(esume), S(tep), T(race), V(erify), X(ecute long),
Z(ap/fill), U(tility), Q(uit), and Control-key commands.

### Disk ][ Detection (D2D)

Scans slots 4-7 checking ROM signature bytes at odd offsets (1, 3, 5) against
known values ($20, $00, $03). Byte at offset $FF must be $00 or $FF. Builds a
bitmap of detected Disk ][ interfaces. Used to configure system speed -- the
1 MHz Disk ][ requires slow speed mode during access.

### Reset Validation

The warm/cold start decision uses a checksum: `PWREDUP ($03F4) = SOFTEV+1 XOR $A5`.
If this relationship holds after a reset, the soft entry vector ($03F2) is considered
valid and execution jumps through it (warm start). Otherwise, full cold start occurs.

### ROM Identification Bytes

Fixed addresses allow software to detect the machine:
- $FBB3 (VERSION) = $06 for IIGS
- $FBBF = $00 (ROM sub-revision)
- $FBC0 = $E0 (//e-compatible machine class)
- REGIDA/REGIDX/REGIDY at $FB53-$FB5A encode hardware capabilities

### Screen Base Address Calculation

BASCALC/GBASCALC convert line number (0-23) to physical memory address using the
Apple II's interleaved screen layout. For line number `000ABCDE`:
- High byte: `000001CD` ($04-$07)
- Low byte: `EABAB000` (interleaved pattern)

This non-linear mapping is a direct consequence of Steve Wozniak's original
hardware design minimizing chip count.

## CPU Vector Table ($FFFA-$FFFF)

The 65816 CPU vectors occupy the top 6 bytes of bank $00/$FF:

| Address | Vector | Mode | Target | Description |
|---------|--------|------|--------|-------------|
| $00FFFA | NMI | Emulation | $FFFA62 | → RESET handler |
| $00FFFC | RESET | Emulation | $FFFA62 | → RESET handler |
| $00FFFE | IRQ/BRK | Emulation | $FFFA40 | → OLDIRQ dispatcher |
| $FFFFEA | NMI | Native | - | Not used (IIGS never in native at NMI) |
| $FFFFEE | IRQ | Native | $FFC074 | → TOEBRKIRQ |

Note: The emulation-mode vectors are aliased from bank $00 (which reads ROM at $FF).

## Page 3 Vectors ($03F0-$03FF)

The monitor establishes these vectors during cold start (PWRUP):

| Address | Vector | Purpose |
|---------|--------|---------|
| $03D0 | BRKV-LO | BRK handler low byte (also warm start entry if DOS active) |
| $03D2 | BRKV-HI | BRK handler high byte |
| $03F0 | BRKV | BRK/debug vector (JMP indirect here after BRK save) |
| $03F2 | SOFTEV | Soft entry vector (warm start, JMP through here) |
| $03F4 | PWREDUP | Reset validation = (SOFTEV+1) XOR $A5 |
| $03F5 | (reserved) | |
| $03F6 | A1L/A1H | Address 1 (monitor start address) |
| $03F8 | A2L/A2H | Address 2 (monitor end address) |
| $03FA | A4L/A4H | Address 4 (store address) |
| $03FC | reserved | User vectors |
| $03FE | IRQLOC | User IRQ vector (when using old-style IRQ chain) |

### Reset Validation Algorithm

```
Cold start sets:
  SOFTEV = $E000 (Applesoft entry point)
  PWREDUP = ($E0 + 1) XOR $A5 = $E1 XOR $A5 = $44

On reset:
  IF PWREDUP == (SOFTEV high byte +1) XOR $A5
    THEN warm start: JMP (SOFTEV)
    ELSE cold start: full initialization
```

---

## Cross-References

- **SLOT3.C8.CF.aii**: 80-column firmware activated by VIDOUT when RD80VID is set;
  BASCALC shared algorithm; cursor/window variables shared
- **Bank $FF (MDISPATCH)**: Handles native-mode operations dispatched via
  GOTOBANKFF -- scrolling, cursor, bell, disassembly, register display
- **CP.TABLES.aii**: Boot error messages (BOOTMSGA, DISKMSGA, CHKDEVMSGA) displayed
  by NODISK path; CPDEFTBL startup slot preference read by WHO2BOOT
- **GSFirmware/Monitor/CP.MAIN.aii**: Control Panel entered via SHOWCP on boot
  (Solid-Apple key held during reset)
- **GSFirmware/Diagnostics**: SYSDIAG entered when diagnostic conditions detected
- **BASIC.SYSTEM**: BASCONT/XBASIC in SUBTBL vector to BASIC cold/warm start
- **GS.OS/Boot/ProBoot.src**: ProDOS boot continues after SLOOP jumps to slot ROM