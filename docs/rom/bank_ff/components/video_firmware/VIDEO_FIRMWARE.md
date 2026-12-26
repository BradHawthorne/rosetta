# Slot 3 Video Firmware (80-Column Text)

| Property | Value |
|----------|-------|
| Component | Slot 3 Video Firmware (80-Column Text) |
| Location | Bank $FF |
| Address Range | $FFC800 - $FFCFFF |
| Size | 2,048 bytes |


**Sources:** `GSFirmware/Monitor/C3XXCODE.aii`, `GSFirmware/Monitor/SLOT3.C8.CF.aii`
**ROM Location:** Bank $FF ($FFC300-$FFC3FF + $FFC800-$FFCFFF)
**Size:** 256 bytes (slot ROM) + 2KB (expansion ROM) = 2,304 bytes

## Historical Context

### Evolution Timeline

| Year | Author | Contribution |
|------|--------|--------------|
| 1981 | R. Auricchio | Original Apple IIe 80-column card firmware |
| 1984 | E. Beernink | Extended 80-column card support |
| 1985-1987 | Fern Bachman | Apple IIGS adaptation, native mode integration |
| 1985-1989 | Joe Bo | Control Panel integration, keyboard input refinements |

### Why This Firmware Exists

The Apple IIGS needed to maintain full compatibility with the Apple IIe's 80-column text card (the "Extended 80-Column Card") while also integrating with the IIGS's native 16-bit toolbox. This created several challenges:

1. **Slot 3 Convention** - The Apple II reserved slot 3 for 80-column cards by convention. Software expected specific entry points at $C300+n.

2. **128K Memory Support** - The IIe's 80-column card provided auxiliary memory bank access. IIGS programs expected AUXMOVE and XFER routines at fixed locations.

3. **Pascal 1.1 Protocol** - Apple's Pascal and ProDOS used a standardized firmware protocol requiring signature bytes and specific entry point offsets.

4. **BASIC Integration** - PR#3 and IN#3 commands had to work identically to the IIe.

5. **Event Manager Awareness** - Unlike the IIe, the IIGS had a cooperative multitasking Event Manager. Keyboard input needed to integrate with desk accessories.

### Architectural Decision: Why Two ROM Spaces?

```
┌─────────────────────────────────────────────────────────────────┐
│                    Apple II Slot ROM Architecture               │
├─────────────────────────────────────────────────────────────────┤
│                                                                 │
│  $Cn00-$CnFF (256 bytes)          $C800-$CFFF (2KB shared)     │
│  ┌─────────────────────┐          ┌─────────────────────────┐  │
│  │ Slot n Private ROM  │ ──────►  │ Expansion ROM Space     │  │
│  │ (always visible     │ claims   │ (shared by all slots)   │  │
│  │  when slot active)  │          │                         │  │
│  └─────────────────────┘          └─────────────────────────┘  │
│                                                                 │
│  The 256-byte $Cn space is too small for complex firmware.     │
│  Slots "claim" the shared $C800 space by reading any address   │
│  in their $Cn page. Only one slot owns $C800 at a time.        │
│                                                                 │
│  For Slot 3:                                                    │
│  $C300-$C3FF → Entry points, protocol headers, MOVEC, XFER     │
│  $C800-$CFFF → Full implementation (I/O, scroll, cursor, etc.) │
│                                                                 │
└─────────────────────────────────────────────────────────────────┘
```

The 65816's limited slot ROM space (256 bytes per slot) forced a two-tier design:
- **$C3xx space**: Entry points, protocol identification bytes, critical 128K routines (MOVEC/XFER) that must always be accessible
- **$C800 space**: Full implementation - too large for 256 bytes, claimed on demand

**Critical Design Constraint:** The $C3xx code cannot call any routines in the $C800 space that might be called by $F8 Monitor routines, because referencing $C300-$C3FF switches in the Slot 3 $C800 ROM, potentially kicking out another peripheral's $C800 code mid-operation.

---

## ROM Memory Map

### $C300-$C3FF: Slot ROM Space

```
$C300 ─┬─ Entry Points ────────────────────────────────────────────
       │  $C300: BASICENT (SEP #$40, BVS to init)
       │  $C305: BASICIN  (Input entry point after PR#3)
       │  $C307: BASICOUT (Output entry point after PR#3)
       │
$C309 ─┼─ Pascal 1.1 Protocol Header ──────────────────────────────
       │  $C309: $01     Generic signature byte
       │  $C30A: $88     Device signature (80-column video)
       │  $C30B: PINIT   Offset to Pascal init
       │  $C30C: PREAD   Offset to Pascal read
       │  $C30D: PWRITE  Offset to Pascal write
       │  $C30E: PSTAT   Offset to Pascal status
       │
$C311 ─┼─ 128K Memory Support ─────────────────────────────────────
       │  $C311: JMP MOVEC  (Memory move across banks)
       │  $C314: XFER entry (Transfer control cross-bank)
       │
$C3xx ─┼─ Pascal Jump Vectors ─────────────────────────────────────
       │  JPINIT, JPREAD, JPWRITE, JPSTAT (set up $C8, jump)
       │
$C3xx ─┼─ Support Routines ────────────────────────────────────────
       │  SETC8    Claim $C800 space, set MSLOT
       │  BASICENT Common entry for BASIC in/out
       │  FIXCURSHIFTER Reset cursor blink rate
       │
$C3FF ─┴───────────────────────────────────────────────────────────
```

### $C800-$CFFF: Expansion ROM Space

```
$C800 ─┬─ Initialization ──────────────────────────────────────────
       │  $C800: PINIT1_0  Pascal 1.0 init (legacy)
       │  $C803: BASICINIT Full BASIC initialization
       │
$C84D ─┼─ Pascal Hooks ────────────────────────────────────────────
       │  $C84D: JMP to Pascal read
       │  $C850: BIN/BOUT binary I/O (from Monitor)
       │
$C860 ─┼─ Character Output ────────────────────────────────────────
       │  BPRINT, PWRITE, control character dispatch
       │
$CA00 ─┼─ Escape Sequence Processing ──────────────────────────────
       │  ESCAPING, escape tables (ESCCHAR, ESCTAB)
       │
$CB00 ─┼─ Cursor Management ───────────────────────────────────────
       │  CSETUP, GETCUR, BASCALCC
       │
$CC00 ─┼─ Control Character Handlers ──────────────────────────────
       │  X_BS, X_CR, X_LF, X_VT, X_FF, X_GS, X_SUB, etc.
       │  Control dispatch tables (CTLADL, CTLADH)
       │
$CD00 ─┼─ Mode Switching ──────────────────────────────────────────
       │  X_DC1 (40-col), X_DC2 (80-col), X_NAK (quit)
       │  MOUSEOFF, MOUSEON
       │
$CDC0 ─┼─ Scrolling ───────────────────────────────────────────────
       │  SCROLLDN, SCROLLUP, SCROLLIT
       │
$CE00 ─┼─ Screen I/O ──────────────────────────────────────────────
       │  SCRN48, SCRN84 (mode conversion)
       │  PICKY, STORY, STORCH (character pick/store)
       │  COPYROM (F8 ROM to language card)
       │
$CF00 ─┼─ Keyboard & Utilities ────────────────────────────────────
       │  GETKEY, UPDATE, SHOWCUR
       │  FULL40, FULL80, QUIT, VTABC
       │
$CFD0 ─┼─ Event Manager Integration ───────────────────────────────
       │  XRDKBD, XBITKBD (Event Manager-aware keyboard)
       │  GETEVMEVENT, CALLEVM
       │
$CFFF ─┴─ (Must not cause false read - see constraints) ──────────
```

---

## Pascal 1.1 Firmware Protocol

### Why Pascal Protocol?

In 1978, Apple adopted UCSD Pascal, which needed a standard way to perform I/O on any peripheral device. The "Pascal 1.1 Firmware Protocol" defined:

1. **Identification bytes** at fixed offsets in $Cnxx space
2. **Four standard entry points**: Init, Read, Write, Status
3. **Device type signatures** allowing software to identify cards

This protocol remained critical through ProDOS, GS/OS, and beyond.

### Protocol Header Structure

```
Offset    Value    Meaning
──────────────────────────────────────────────────
$Cn05     $38      "Disk" signature (not used by video)
$Cn07     $18      "Clock" signature (not used by video)
$Cn09     $01      Generic signature (required)
$CnOA     $88      Device-specific (80-column video = $88)
$Cn0B     offset   Points to PINIT routine
$Cn0C     offset   Points to PREAD routine
$Cn0D     offset   Points to PWRITE routine
$Cn0E     offset   Points to PSTATUS routine
```

Device signature $88 indicates "80-column text display". Software detecting this value knows it can call the four entry points for terminal-style I/O.

### Status Call Request Codes

| Code | Request | Response |
|------|---------|----------|
| $00 | Output ready? | C=1 if ready (always true for video) |
| $01 | Input available? | C=1 if key pressed, else C=0 |

Error return: X = 3 (bad request code)

---

## 128K Memory Support (MOVEC/XFER)

### Historical Background

The Apple IIe Extended 80-Column Card added 64KB of "auxiliary" memory, creating a 128KB system. Two routines at fixed addresses allowed software to:

1. **MOVEC** ($C311): Copy memory between main and auxiliary banks
2. **XFER** ($C314): Transfer execution to code in the other bank

The IIGS preserved these entry points for IIe compatibility, though the IIGS's native mode offered superior memory management.

### MOVEC: Cross-Bank Memory Move

```
┌───────────────────────────────────────────────────────────────┐
│                    MOVEC Operation                             │
├───────────────────────────────────────────────────────────────┤
│                                                               │
│  Input:                                                       │
│    A1 ($3C-$3D) = Source start address                       │
│    A2 ($3E-$3F) = Source end address                         │
│    A4 ($42-$43) = Destination start address                  │
│    Carry = Direction:                                         │
│      C=1: Main ($00) → Auxiliary ($01)                       │
│      C=0: Auxiliary ($01) → Main ($00)                       │
│                                                               │
│  Operation:                                                   │
│    1. Save registers and memory state                        │
│    2. Switch to 2.8MHz for speed                             │
│    3. Calculate transfer length: A2 - A1                     │
│    4. Use 65816 MVN/MVP block move instructions              │
│    5. Update A1 = A2 + 1, A4 = A4 + length + 1               │
│    6. Restore speed and registers                            │
│                                                               │
│  The IIGS implementation uses native 65816 MVN/MVP           │
│  instructions rather than the IIe's byte-by-byte loop,       │
│  making it significantly faster.                             │
│                                                               │
└───────────────────────────────────────────────────────────────┘
```

### XFER: Cross-Bank Execution Transfer

```
┌───────────────────────────────────────────────────────────────┐
│                    XFER Operation                              │
├───────────────────────────────────────────────────────────────┤
│                                                               │
│  Input:                                                       │
│    $3ED-$3EE = Destination address to execute                │
│    Carry = Bank selection:                                    │
│      C=1: Transfer to auxiliary memory                       │
│      C=0: Transfer to main memory                            │
│    V flag = Zero page/stack selection:                       │
│      V=0: Use standard zero page/stack                       │
│      V=1: Use alternate zero page/stack                      │
│                                                               │
│  Operation:                                                   │
│    1. Preserve accumulator                                   │
│    2. Configure STATEREG for target bank                     │
│    3. Configure zero page/stack per V flag                   │
│    4. JMP ($3ED) - indirect jump to target                   │
│                                                               │
│  Unlike MOVEC, this does NOT return. Control transfers       │
│  entirely to the destination code.                           │
│                                                               │
└───────────────────────────────────────────────────────────────┘
```

---

## $C800 Space Claiming Protocol

### The Problem

The Apple II architecture provided only 256 bytes per slot ($Cn00-$CnFF), insufficient for complex firmware. A shared 2KB space at $C800-$CFFF was designated, but only one slot could "own" it at a time.

### The Solution

```
┌───────────────────────────────────────────────────────────────┐
│                 $C800 Space Claiming                           │
├───────────────────────────────────────────────────────────────┤
│                                                               │
│  To claim $C800 space:                                        │
│    1. Read any address $Cn00-$CnFF (where n = slot number)   │
│    2. This switches slot n's ROM into $C800-$CFFF            │
│                                                               │
│  To release $C800 space:                                      │
│    LDA $CFFF  ; Reading $CFFF releases the claim             │
│                                                               │
│  Slot 3's SETC8 routine:                                      │
│    LDX #$C3     ; Slot 3                                     │
│    STX MSLOT    ; Record which slot owns $C8                 │
│    LDX CLRROM   ; Read $CFFF to release any previous claim   │
│    RTS          ; $C800 now contains Slot 3 ROM              │
│                                                               │
│  IMPORTANT: The act of calling into $C3xx space claims       │
│  the $C800 space. This is why $C3 routines cannot call       │
│  $C8 routines that other peripherals might need!             │
│                                                               │
└───────────────────────────────────────────────────────────────┘
```

### The $CFFE/$CFFF Constraint

A critical constraint in the source:

```
; WARNING: Instruction at $CFFE must NOT be one that does
; false read to $CFFF. An RTS is an instruction which does
; a false read of $CFFF and therefore cannot be located at $CFFE.
```

The 6502/65816 performs "false reads" during certain instruction cycles. If code at $CFFE performed a false read of $CFFF, it would accidentally release the $C800 space mid-execution, causing crashes.

---

## Mode Byte ($57B)

The MODE byte in screen hole $57B controls all video firmware behavior:

```
Bit 7 ─── M_PASCAL ($80) ────────────────────────────────────────
          │  1 = Pascal mode active
          │  In Pascal mode:
          │    - CR does NOT auto-add LF
          │    - Cursor on/off controllable via ENQ/ACK
          │    - Output goes through PWRITE
          │
Bit 6 ─── M_PAS1_0 ($40) ────────────────────────────────────────
          │  1 = Pascal 1.0 compatibility mode
          │  Legacy support for older Pascal programs
          │
Bit 5 ─── M_MOUSE ($20) ─────────────────────────────────────────
          │  1 = MouseText DISABLED
          │  0 = MouseText ENABLED (chars $00-$1F → graphics)
          │
Bit 4 ─── M_CTL2 ($10) ──────────────────────────────────────────
          │  1 = Control characters DISABLED
          │  ESC-Ctrl-D sets, ESC-Ctrl-E clears
          │  When set, control chars display instead of execute
          │
Bit 3 ─── M_GOXY ($08) ──────────────────────────────────────────
          │  1 = GOTOXY sequence in progress
          │  Set by $1E (RS), cleared after X,Y received
          │  Pascal cursor positioning protocol
          │
Bit 2 ─── M_CURSOR ($04) ────────────────────────────────────────
          │  1 = Cursor display DISABLED (Pascal only)
          │  ENQ ($05) clears, ACK ($06) sets
          │
Bit 1 ─── M_VMODE ($02) ─────────────────────────────────────────
          │  1 = Inverse video mode
          │  SO ($0E) clears, SI ($0F) sets
          │
Bit 0 ─── M_CTL ($01) ───────────────────────────────────────────
          │  1 = Escape/control processing enabled
          │  Set by RDCHAR for escape sequence input
          │  Cleared after each character displayed
```

---

## Control Character Processing

### Control Code Dispatch Architecture

The firmware uses an elegant dispatch table mechanism:

```
┌───────────────────────────────────────────────────────────────┐
│              Control Character Dispatch                        │
├───────────────────────────────────────────────────────────────┤
│                                                               │
│  Character received ($00-$1F)                                 │
│           │                                                   │
│           ▼                                                   │
│  ┌─────────────────┐                                          │
│  │ Check M_CTL and │  If control chars disabled,             │
│  │ M_CTL2 bits     │  display as MouseText/literal           │
│  └────────┬────────┘                                          │
│           │ enabled                                           │
│           ▼                                                   │
│  ┌─────────────────┐                                          │
│  │ CTLADL table    │  Low byte of handler address            │
│  │ CTLADH table    │  High byte (bit 7 = always execute)     │
│  └────────┬────────┘                                          │
│           │                                                   │
│           ▼                                                   │
│     JMP to handler (X_BS, X_CR, X_LF, etc.)                  │
│                                                               │
│  CTLADH encoding:                                             │
│    $00 = Control not implemented                              │
│    Bit 7 set = Always execute (CR, LF, BEL, BS)             │
│    Bit 7 clear = Execute only if M_CTL+M_CTL2 allow         │
│                                                               │
└───────────────────────────────────────────────────────────────┘
```

### Complete Control Code Table

| Code | Name | Handler | Behavior |
|------|------|---------|----------|
| $05 | ENQ | X_CUR_ON | Cursor on (Pascal only) |
| $06 | ACK | X_CUR_OFF | Cursor off (Pascal only) |
| $07 | BEL | X_BELLC | Ring bell (always executed) |
| $08 | BS | X_BS | Backspace (always executed) |
| $09 | HT | — | Not implemented |
| $0A | LF | X_LF | Line feed + scroll (always executed) |
| $0B | VT | X_VT | Clear to end of screen |
| $0C | FF | X_FF | Home and clear screen |
| $0D | CR | X_CR | Carriage return (always executed) |
| $0E | SO | X_SO | Normal video |
| $0F | SI | X_SI | Inverse video |
| $10 | DLE | — | Not implemented |
| $11 | DC1 | X_DC1 | Enter 40-column mode |
| $12 | DC2 | X_DC2 | Enter 80-column mode |
| $13 | DC3 | — | Not implemented |
| $14 | DC4 | — | Not implemented |
| $15 | NAK | X_NAK | Quit (PR#0/IN#0) |
| $16 | SYN | SCROLLDN | Scroll window down |
| $17 | ETB | SCROLLUP | Scroll window up |
| $18 | CAN | MOUSEOFF | MouseText off |
| $19 | EM | X_EM | Home cursor (no clear) |
| $1A | SUB | X_SUB | Clear current line |
| $1B | ESC | MOUSEON | MouseText on |
| $1C | FS | X_FS | Cursor right |
| $1D | GS | X_GS | Clear to end of line |
| $1E | RS | X_CHCUR | Change cursor character |
| $1F | US | X_US | Cursor up (reverse line feed) |

### BASIC vs Pascal Mode Differences

| Feature | BASIC Mode | Pascal Mode |
|---------|------------|-------------|
| CR behavior | CR + LF | CR only |
| Cursor control | Not available | ENQ/ACK control |
| INVFLG | Checked | M_VMODE checked |
| Character set | Uppercase by default | Alternate charset |
| Output hook | CSW ($36-37) | Direct PWRITE call |

---

## Escape Sequences

### Processing Flow

```
┌───────────────────────────────────────────────────────────────┐
│                 Escape Sequence Processing                     │
├───────────────────────────────────────────────────────────────┤
│                                                               │
│    ESC pressed during RDCHAR/input                            │
│           │                                                   │
│           ▼                                                   │
│    ┌─────────────────┐                                        │
│    │ ESCAPING        │                                        │
│    │  Show '+' cursor│  Inverse '+' indicates escape mode    │
│    └────────┬────────┘                                        │
│             │                                                 │
│             ▼                                                 │
│    ┌─────────────────┐                                        │
│    │ GETKEY          │  Wait for escape function key         │
│    └────────┬────────┘                                        │
│             │                                                 │
│             ▼                                                 │
│    ┌─────────────────┐                                        │
│    │ ESCTAB lookup   │  Search for key in escape table       │
│    └────────┬────────┘                                        │
│             │ found                                           │
│             ▼                                                 │
│    ┌─────────────────┐                                        │
│    │ ESCCHAR lookup  │  Get control char to execute          │
│    │ Bit 7 = stay    │  Bit 7 set = stay in escape mode      │
│    └────────┬────────┘                                        │
│             │                                                 │
│             ▼                                                 │
│    Execute corresponding control character handler            │
│                                                               │
└───────────────────────────────────────────────────────────────┘
```

### Escape Key Table

| Key | Control | Function | Stay in ESC? |
|-----|---------|----------|--------------|
| @ | $0C | Home and clear | No |
| A | $1C | Cursor right | No |
| B | $08 | Cursor left | No |
| C | $0A | Cursor down | No |
| D | $1F | Cursor up | No |
| E | $1D | Clear to EOL | No |
| F | $0B | Clear to EOS | No |
| I | $1F | Cursor up | **Yes** |
| J | $08 | Cursor left | **Yes** |
| K | $1C | Cursor right | **Yes** |
| M | $0A | Cursor down | **Yes** |
| 4 | $11 | 40-column mode | No |
| 8 | $12 | 80-column mode | No |
| ← | $08 | Cursor left | **Yes** |
| ↓ | $0A | Cursor down | **Yes** |
| ↑ | $0B | Cursor up | **Yes** |
| → | $15 | Cursor right | **Yes** |
| Ctrl-D | — | Disable control chars | No |
| Ctrl-E | — | Enable control chars | No |
| Ctrl-Q | $15 | Quit (NAK) | No |

The "Stay in ESC" feature allows repeated cursor movements (ESC-I-I-I moves up three times) without re-pressing ESC.

---

## Screen Scrolling

### Window-Aware Scrolling

The SCROLLIT routine respects the text window bounds:

```
┌───────────────────────────────────────────────────────────────┐
│                 Scroll Window Architecture                     │
├───────────────────────────────────────────────────────────────┤
│                                                               │
│      0                      WNDWDTH                    80     │
│      │                         │                        │     │
│  0 ──┼─────────────────────────┼────────────────────────┼──   │
│      │░░░░░░░░░░░░░░░░░░░░░░░░░│                        │     │
│WNDTOP┼─────────────────────────┤                        │     │
│      │         VISIBLE         │                        │     │
│      │          TEXT           │   (outside window -    │     │
│      │         WINDOW          │    not scrolled)       │     │
│      │                         │                        │     │
│WNDBTM┼─────────────────────────┤                        │     │
│      │░░░░░░░░░░░░░░░░░░░░░░░░░│                        │     │
│  24──┼─────────────────────────┼────────────────────────┼──   │
│      │                         │                        │     │
│                                                               │
│  Only the region from (WNDLFT,WNDTOP) to                     │
│  (WNDLFT+WNDWDTH,WNDBTM) scrolls.                            │
│                                                               │
│  For 80 columns: handles odd/even column boundaries          │
│  For 40 columns: simple byte copy                            │
│                                                               │
└───────────────────────────────────────────────────────────────┘
```

### Speed Optimization

Scrolling temporarily switches to 2.8MHz:

```asm
SCROLLIT    EQU *
            LDA CYAREG      ; Save system speed
            PHA
            ORA #$80        ; Set bit 7 = fast mode
            STA CYAREG      ; Now at 2.8MHz
            JSR @1          ; Do scroll at high speed
            PLA             ; Restore original speed
            STA CYAREG
            RTS
```

This technique, common in IIGS firmware, prevents visible "snow" during screen updates on slower speed settings.

---

## 40/80 Column Mode Conversion

### Why Conversion Is Needed

When switching between 40 and 80 column modes, screen content must be reformatted:

- **40→80**: Each 40-column character expands to occupy even columns; odd columns become spaces
- **80→40**: Every other character is discarded

### SCRN48: 40-Column to 80-Column

```
Before (40-col):    After (80-col):
┌────────────────┐  ┌────────────────────────────────┐
│ HELLO WORLD    │  │ H E L L O   W O R L D          │
└────────────────┘  └────────────────────────────────┘
   40 characters       80 characters (spaces inserted)
```

### SCRN84: 80-Column to 40-Column

```
Before (80-col):    After (40-col):
┌────────────────────────────────┐  ┌────────────────┐
│ HELLO WORLD                    │  │ HLOWR         │
└────────────────────────────────┘  └────────────────┘
   (discards odd columns)             40 characters
```

---

## Cursor Management

### Cursor Styles

The CURSOR byte at screen hole $478 selects the display style:

| Value | Style | Appearance |
|-------|-------|------------|
| $00 | Inverse | Character XOR $80 (flips inverse bit) |
| $FF | Checkerboard | Alternating pattern character |
| Other | Custom | Value displayed (ANDed with inverse mask) |

### Cursor Blinking

The UPDATE routine handles cursor blinking:

```
┌───────────────────────────────────────────────────────────────┐
│                    Cursor Blink Timing                         │
├───────────────────────────────────────────────────────────────┤
│                                                               │
│  CURSHIFTER ($479) counts down each UPDATE call              │
│                                                               │
│  When CURSHIFTER reaches 0:                                   │
│    1. Reset CURSHIFTER from USERFLASH setting                │
│    2. Swap NXTCUR and current cursor character               │
│    3. Display swapped character                               │
│                                                               │
│  USERFLASH in battery RAM controls blink rate:               │
│    Lower value = faster blinking                              │
│    Formula: (USERFLASH XOR 7 - 3) * 2 + 1                    │
│                                                               │
│  The cursor always blinks at 1MHz rate (forced via CYAREG)   │
│  to maintain consistent timing regardless of system speed.    │
│                                                               │
└───────────────────────────────────────────────────────────────┘
```

---

## Event Manager Integration

### Why Event Manager Awareness?

The IIGS introduced cooperative multitasking through the Event Manager. Desk accessories could run alongside the main application. If keyboard input bypassed the Event Manager, desk accessories would never receive key events.

### XRDKBD / XBITKBD Architecture

```
┌───────────────────────────────────────────────────────────────┐
│              Keyboard Input Flow                               │
├───────────────────────────────────────────────────────────────┤
│                                                               │
│                    XRDKBD / XBITKBD                           │
│                          │                                    │
│                          ▼                                    │
│              ┌───────────────────────┐                        │
│              │ Is Event Manager      │                        │
│              │ active? (EMStatus)    │                        │
│              └───────────┬───────────┘                        │
│                    │           │                              │
│                    │ No        │ Yes                          │
│                    ▼           ▼                              │
│           ┌──────────────┐ ┌──────────────────┐               │
│           │ Direct $C000 │ │ GetNextEvent     │               │
│           │ keyboard     │ │ with keyDown +   │               │
│           │ read         │ │ autoKey +        │               │
│           │              │ │ deskAcc events   │               │
│           └──────────────┘ └────────┬─────────┘               │
│                                     │                         │
│                                     ▼                         │
│                        ┌─────────────────────┐                │
│                        │ Desk accessory      │                │
│                        │ event? ($0A)        │                │
│                        └──────────┬──────────┘                │
│                              │         │                      │
│                          Yes │         │ No                   │
│                              ▼         ▼                      │
│                        ┌──────────┐ Return key                │
│                        │ Process  │ from EVMKEYBUFF           │
│                        │ DA event │ ($E11428)                 │
│                        │ (loop)   │                           │
│                        └──────────┘                           │
│                                                               │
└───────────────────────────────────────────────────────────────┘
```

### Event Manager Calls Used

| Function | Tool Call | Purpose |
|----------|-----------|---------|
| EMStatus | $06,$06 (ACTFN) | Check if Event Manager active |
| GetNextEvent | $0A,$06 (GNEFN) | Get keyboard/DA events |
| EventAvail | $0B,$06 (EAFN) | Non-blocking event check |

Event mask $0428 = keyDown ($0008) + autoKey ($0020) + deskAcc ($0400)

---

## Language Card ROM Copy

### COPYROM Operation

When BASIC first initializes (PR#3), COPYROM checks if the language card should receive a copy of the Monitor ROM:

```
┌───────────────────────────────────────────────────────────────┐
│                    COPYROM Logic                               │
├───────────────────────────────────────────────────────────────┤
│                                                               │
│  1. Check RDLCRAM - is language card switched in for read?   │
│     If not, exit (nothing to do)                              │
│                                                               │
│  2. Check F8VERSION ($FFFE) for GOODF8 signature              │
│     If matches, ROM already copied, exit                      │
│                                                               │
│  3. Determine bank configuration:                             │
│     - Check RDLCBNK2 for bank 1 vs bank 2                    │
│     - Check if write-protected                                │
│                                                               │
│  4. Set up for copy:                                          │
│     - Switch to read ROM, write RAM mode                      │
│     - Copy $F800-$FFFF ROM to language card RAM              │
│                                                               │
│  5. Restore original language card configuration              │
│                                                               │
│  This allows software to patch Monitor routines while         │
│  keeping the hardware entry points functional.                │
│                                                               │
└───────────────────────────────────────────────────────────────┘
```

---

## Screen Holes Reference

Screen holes are unused bytes in the text page memory map, repurposed for firmware variables:

| Address | Name | Purpose |
|---------|------|---------|
| $478 | CURSOR | Cursor style ($00=inverse, $FF=checker) |
| $479 | CURSHIFTER | Cursor blink countdown |
| $47A | NXTCUR | Alternating cursor character |
| $47B | CHGCURFLG | Cursor change pending flag |
| $4FB | SYSTEMSPD | System speed mask for CYAREG restore |
| $578 | OLDBASL | Saved BASL for Pascal |
| $579 | OLDBASH | Saved BASH for Pascal |
| $57B | MODE | Mode flags (see Mode Byte section) |
| $5FB | XCOORD | GOTOXY X coordinate (Pascal) |
| $678 | OURCV | Firmware's cursor vertical position |
| $6FB | OURCH | Firmware's cursor horizontal position |

---

## Zero Page Usage

| Address | Name | Purpose |
|---------|------|---------|
| $20 | WNDLFT | Window left edge |
| $21 | WNDWDTH | Window width (40 or 80) |
| $22 | WNDTOP | Window top row |
| $23 | WNDBTM | Window bottom row |
| $24 | CH | Cursor horizontal (Monitor convention) |
| $25 | CV | Cursor vertical |
| $28 | BASL | Screen base address low |
| $29 | BASH | Screen base address high |
| $32 | INVFLG | Inverse/flash mode mask |

---

## Cross-References

| Component | Relationship |
|-----------|--------------|
| **Monitor ROM** | Provides BELL1, KEYIN, COUT1, BASCALC |
| **Event Manager** | Keyboard event routing, desk accessory support |
| **Tool Locator** | Dispatch for EMStatus, GetNextEvent calls |
| **ADB Manager** | Underlying keyboard hardware access |
| **Control Panel** | Cursor flash rate, keyboard settings |
| **Mouse Firmware** | Shares screen hole conventions |

---

## Programming Notes

### Calling Conventions for BASIC

```asm
; Initialize 80-column mode
        JSR $C300       ; or PR#3 from BASIC

; Output a character
        LDA #'A'+$80    ; High bit set for normal
        JSR $FDED       ; COUT routes to $C307

; Input a character
        JSR $FD0C       ; KEYIN routes to $C305
```

### Calling Conventions for Pascal

```asm
; Initialize
        LDX #$30        ; Slot 3
        JSR $Cn0B       ; Call PINIT offset

; Write character (high bit clear for normal)
        LDA #'A'
        LDX #$30
        JSR $Cn0D       ; Call PWRITE offset

; Read character
        LDX #$30
        JSR $Cn0C       ; Call PREAD offset
        ; Character in A with high bit clear
```

### MouseText Display

```asm
; Enable MouseText
        LDA #$1B        ; ESC
        JSR $FDED
        LDA #$0F        ; SO (actually enables)
        JSR $FDED

; Display MouseText characters
        LDA #$40+'@'    ; Open-Apple symbol
        JSR $FDED

; Disable MouseText
        LDA #$18        ; CAN
        JSR $FDED
```

---

## References

- `GSFirmware/Monitor/C3XXCODE.aii` - Slot ROM space ($C3xx)
- `GSFirmware/Monitor/SLOT3.C8.CF.aii` - Expansion ROM ($C800)
- `GSFirmware/Monitor/BFUNC.80COL.aii` - Monitor integration
- Apple IIGS Firmware Reference, Chapter 7
- Apple IIe Technical Reference Manual, Chapter 6
- Inside the Apple IIe, Gary B. Little (1985)