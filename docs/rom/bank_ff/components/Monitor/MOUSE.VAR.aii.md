# MOUSE.VAR.aii -- Mouse Variables, Screen Holes, and KeyGLU Interface

| Property | Value |
|----------|-------|
| Component | MOUSE.VAR.aii -- Mouse Variables, Screen Holes, and KeyGLU Interface |
| Location | Bank $FF |
| Address Range | $FF7600 - $FFBFFF |
| Size | 18,944 bytes |


## Purpose

`MOUSE.VAR.aii` defines the memory-mapped variables ("screen holes") and hardware
interface documentation for the Apple IIGS built-in mouse firmware. This is an
equates-and-documentation file -- it contains no executable code, only EQU directives
and extensive protocol documentation.

The file defines Slot 0/4 screen hole addresses for position, button state, mode,
and clamping; and documents the KeyGLU ($C024/$C027) mouse data interface including
the read protocol, contamination recovery, and signed delta encoding.

Author: Fern Bachman (1985-1987). Converted from EdAsm format, 5/8/91.

## Key Routines

This file defines no routines (equates only). Routines that USE these variables:

| Routine | Source File | Description |
|---------|-------------|-------------|
| `SETMOUSE` | MOUSE.MISC.aii | Set mouse mode (A = mode byte) |
| `SERVEMOUSE` | MOUSE.MISC.aii | Service mouse interrupt (update position) |
| `READMOUSE` | MOUSE.MISC.aii | Read current position and button state |
| `CLEARMOUSE` | MOUSE.MISC.aii | Zero position and button state |
| `POSMOUSE` | MOUSE.MISC.aii | Set absolute position from screen holes |
| `CLAMPMOUSE` | MOUSE.MISC.aii | Set min/max clamping bounds (A=0:X, A=1:Y) |
| `HOMEMOUSE` | MOUSE.MISC.aii | Move to clamp minimum position |
| `INITMOUSE` | MOUSE.MISC.aii | Initialize mouse to default state |

## Data Structures

### Slot 0 Screen Holes -- CLAMPMOUSE Temporaries

| Address | Name | Size | Description |
|---------|------|------|-------------|
| $0478 | `LOWLO` | 1 byte | Low byte of minimum clamp value |
| $0578 | `LOWHI` | 1 byte | High byte of minimum clamp value |
| $04F8 | `HIGHLO` | 1 byte | Low byte of maximum clamp value |
| $05F8 | `HIGHHI` | 1 byte | High byte of maximum clamp value |

Usage: Store desired clamp bounds in these locations, then call CLAMPMOUSE
with A=0 (X axis) or A=1 (Y axis).

### Slot 4 Screen Holes -- Mouse State Variables

| Address | Name | Size | Description |
|---------|------|------|-------------|
| $047C | `LO` | 1 byte | Low byte of absolute X position |
| $04FC | `LO+$80` | 1 byte | Low byte of absolute Y position |
| $057C | `HI` | 1 byte | High byte of absolute X position |
| $05FC | `HI+$80` | 1 byte | High byte of absolute Y position |
| $067C | `INFO` | 1 byte | Clamp info (bits 6,7 encode Y-axis clamp state) |
| $06FC | `SPARE` | 1 byte | Reserved temporary storage |
| $077C | `BUTTON` | 1 byte | Button and movement status (see bitmap) |
| $07FC | `MOUSMODE` | 1 byte | Operating mode and interrupt enables |

### Bank $E1 Mouse Parameter Area ($E10190-$E10197)

| Address | Name | Size | Description |
|---------|------|------|-------------|
| $E10190 | `LOWABSX` | 1 byte | X position low byte (mirror) |
| $E10191 | `LOWABSY` | 1 byte | Y position low byte (mirror) |
| $E10192 | `HIGHABSX` | 1 byte | X position high byte (mirror) |
| $E10193 | `HIGHABSY` | 1 byte | Y position high byte (mirror) |
| $E10194 | `MSEINFO` | 1 byte | Info byte mirror (Y clamp bits) |
| $E10195 | `MSESPARE` | 1 byte | Reserved temp for mouse routine |
| $E10196 | `MSESTAT` | 1 byte | Button 0/1 interrupt status mirror |
| $E10197 | `MSEMODE` | 1 byte | Mode byte mirror |

### Bank $E1 Mouse Clamp Values ($E102B8-$E102BF)

| Address | Name | Size | Description |
|---------|------|------|-------------|
| $E102B8 | `LOWXCLAMP` | 2 bytes | X axis minimum clamp (16-bit) |
| $E102BA | `LOWYCLAMP` | 2 bytes | Y axis minimum clamp (16-bit) |
| $E102BC | `HIXCLAMP` | 2 bytes | X axis maximum clamp (16-bit) |
| $E102BE | `HIYCLAMP` | 2 bytes | Y axis maximum clamp (16-bit) |

### BUTTON Status Byte Layout ($077C)

```
Bit 7: BTN0 DOWN NOW    - Button 0 currently pressed
Bit 6: LAST BTN0 READ   - Button 0 was down at previous READMOUSE
Bit 5: X,Y MOV SINCE    - Mouse moved since last READMOUSE
Bit 4: BTN1 DOWN NOW    - Button 1 currently pressed
Bit 3: VBL INT           - Vertical blank interrupt occurred
Bit 2: BUT INT           - Button-change interrupt occurred
Bit 1: MOV INT           - Movement interrupt occurred
Bit 0: LAST BTN1 READ   - Button 1 was down at previous READMOUSE
```

### MOUSMODE Byte Layout ($07FC)

```
Bits 7-4: RESERVED (must be zero)
Bit 3: VBL INT enable   - Enable vertical blank interrupts
Bit 2: BUT INT enable   - Enable button-change interrupts
Bit 1: MOV INT enable   - Enable movement interrupts
Bit 0: OFF/ON           - Mouse active (1) or inactive (0)
```

Common values: $00=off, $01=polled, $03=movement IRQ, $05=button IRQ,
$09=VBL IRQ, $0F=all IRQs enabled.

## Architecture Notes

### Screen Hole Addressing
"Screen holes" are non-displayed bytes within text page 1 ($0400-$07FF) due to
interleaved memory mapping. Slot 4 uses column $xC ($047C, $04FC, $057C, etc.).
The X register is loaded with slot*16 ($40 for slot 4) as an index.

### KeyGLU Hardware Interface
The IIGS integrates mouse support into the KeyGLU chip (unlike the Apple II Mouse
Card's dedicated 6805). Two registers provide the data path:
- **$C024** (read-only): Mouse data register (multiplexed X/Y deltas + buttons)
- **$C027** (mixed): Status/control register (shared with keyboard/FDB handlers)

### VBL Interrupt-Driven Position Updates
When VBL interrupts are enabled (MOUSMODE bit 3), SERVEMOUSE is called each
vertical blank. It reads deltas from $C024, accumulates into absolute position
(screen holes and bank $E1 mirrors), applies clamping, and updates button state.

### Mouse Data Read Protocol
Reading $C024 requires careful sequencing:
1. Check $C027 bit 7: if 0, no data available.
2. If bit 7=1, check $C027 bit 1:
   - Bit 1=0: Data valid. Read $C024 twice (1st=X+btn1, 2nd=Y+btn0).
   - Bit 1=1: Data contaminated. Read $C024 once to flush, discard, exit.
3. Never use indexed addressing (LDA $C024,X) -- spurious page-crossing reads
   will advance the X/Y state machine and corrupt data.

### Delta Encoding Format
Each $C024 byte: bit 7 = button state, bits 6-0 = signed 7-bit delta.
Bit 6=0: positive (0 to +63), bit 6=1: negative (-1 to -64, two's complement).
Positive X = rightward, positive Y = downward (screen coordinates).

### Dual Storage (Screen Holes vs Bank $E1)
Mouse state is maintained in parallel: screen holes (bank $00, $047C-$07FC) for
the classic Apple II firmware interface, and bank $E1 ($E10190-$E10197 +
$E102B8-$E102BF) for IIGS toolbox mouse calls. MOUSE.MISC.aii synchronizes
between the two on every READMOUSE/SETMOUSE/CLAMPMOUSE call.

## Cross-References

- **MOUSE.MISC.aii** -- Implements all mouse firmware routines that use these variables
- **C4XXCODE.aii** -- Slot 4 firmware entry points ($C400-$C4FF) that dispatch to
  MOUSE.MISC routines; also references bank $E1 mirrors
- **Firmware.Equates.aii** -- Defines LOWABSX through MSEMODE at bank $E1 offsets
  and LOWXCLAMP/HIYCLAMP at $E102B8+
- **Monitor.aii** -- INCLUDEs this file during assembly (third equates include)
- **SLOT.ARBITER.aii** -- Manages slot arbitration that affects mouse card access