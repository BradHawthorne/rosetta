# MOUSE.MISC.aii - Bank $FF Mouse Dispatcher and Service Routines

| Property | Value |
|----------|-------|
| Component | MOUSE.MISC.aii - Bank $FF Mouse Dispatcher and Service Routines |
| Location | Bank $FF |
| Address Range | $FF7600 - $FFBFFF |
| Size | 18,944 bytes |


## Purpose

This file contains the bank $FF ROM mouse service routines called from the
slot 4 ($C4xx) firmware via JSL to MOUSE_DISPATCHER. These routines bridge
the legacy Apple II mouse firmware interface (8-bit, screen holes) with the
IIgs Mouse Manager toolbox (16-bit tool calls in tool set $03).

The MOUSE_DISPATCHER entry point is reached from C4XXCODE's GODOMOUSE
routine, which has already set up native mode, fast speed, and passed a
routine index in the X register. The dispatcher uses JMP (MOUSE_RTNES,X)
to vector to the appropriate handler.

The routines manage the two-way synchronization between slot 4 screen hole
locations (the traditional Apple II mouse data interface) and the bank $E1
mouse parameter mirror used by the IIgs Mouse Manager toolbox.

Authors: Fern Bachman, Joe Bo (1984-1989)
MHEXTODEC routine by Rich Williams (1983)

## Key Routines

| Label             | Dispatch Index | Description |
|-------------------|----------------|-------------|
| MOUSE_DISPATCHER  | (entry point)  | CLD + JMP (MOUSE_RTNES,X) indirect dispatch |
| INITMOUSE         | X=$00          | Initialize mouse via InitMouse tool ($1803) |
| CLAMPMOUSE        | X=$02          | Set X/Y clamp bounds via ClampMouse ($1C03) |
| READMOUSE         | X=$04          | Read position/status via ReadMouse ($1703) |
| MOUSEBASIC        | X=$06          | BASIC PR#4/IN#4 mouse I/O handler |
| HOMEMOUSE         | X=$08          | Home mouse to clamp minimums via ($1A03) |
| SETMOUSE          | X=$0A          | Set operating mode via SetMouse ($1903) |
| MHEXTODEC         | (utility)      | Signed 16-bit hex to 5-digit decimal ASCII |
| HEXDEC2           | (utility)      | Unsigned conversion with carry-based sign |

## Data Structures

### MOUSE_RTNES Dispatch Table (6 entries)
```
Offset 0: DC.W INITMOUSE    - Initialize mouse subsystem
Offset 2: DC.W CLAMPMOUSE   - Set position clamp boundaries
Offset 4: DC.W READMOUSE    - Read current position and status
Offset 6: DC.W MOUSEBASIC   - BASIC character I/O handler
Offset 8: DC.W HOMEMOUSE    - Move to clamp range minimums
Offset A: DC.W SETMOUSE     - Set mouse operating mode
```

### Screen Hole Locations (Slot 4)
```
LO       = $047C  Low byte of absolute X position
HI       = $057C  High byte of absolute X position
LO+$80   = $04FC  Low byte of absolute Y position
HI+$80   = $05FC  High byte of absolute Y position
INFO     = $067C  Mouse info byte (clamp flags)
BUTTON   = $077C  Button/interrupt status byte
MOUSMODE = $07FC  Mouse operating mode byte
```

### Bank $E1 Mirror Locations
```
LOWABSX   - X position low byte     HIGABSX  - X position high byte
LOWABSY   - Y position low byte     HIGHABSY - Y position high byte
MSEMODE   - Mouse mode mirror       MSESTAT  - Button status mirror
MSEINFO   - Info byte mirror
LOWXCLAMP - X axis minimum clamp    HIXCLAMP - X axis maximum clamp
LOWYCLAMP - Y axis minimum clamp    HIYCLAMP - Y axis maximum clamp
```

### MOUSEBASIC Input Buffer Format (IN at $0200)
```
Offset $00-$06: sXXXXX,  (signed X position + comma)
Offset $07-$0D: sYYYYY,  (signed Y position + comma)
Offset $0E-$11: sBB<CR>  (signed button code + carriage return)

Sign: $AB ("+") if positive, $AD ("-") if negative
Digits: $B0-$B9 (Apple II ASCII '0'-'9')
Comma: $AC (Apple II ASCII ',')
Button codes: 1=down/was-down, 2=down/was-up, 3=up/was-down, 4=up/was-up
Negative sign on button field = key was pressed
```

### Tool Call Numbers (Tool Set $03 = Mouse Manager)
```
$1703 = ReadMouse    $1803 = InitMouse    $1903 = SetMouse
$1A03 = HomeMouse    $1C03 = ClampMouse
```

## Architecture Notes

- MOUSE_DISPATCHER begins with CLD to clear the decimal flag. The 65816 does
  not automatically clear D on JSL, so if the caller was in BCD mode, all
  arithmetic in these routines would be corrupted. This is a defensive measure.

- READMOUSE performs a two-phase synchronization:
  1. Pre-call: copies screen holes to bank $E1 (in case the app modified them)
  2. Post-call: pulls 6 result bytes from the tool's stack return and stores
     them back into screen holes. Interrupts are disabled (PHP/SEI) throughout
     to ensure atomic multi-byte reads/writes.

- MOUSEBASIC handles both PR#4 (output) and IN#4 (input) modes:
  - Output (C=0): treats the character as a mode command ('0' or '1')
  - Input (C=1): calls READMOUSE, converts X/Y/button to decimal ASCII in
    the input buffer, and returns with X=$11 and A=$8D (CR) for BASIC's GETLN

- MHEXTODEC uses a classic 65xx shift-and-subtract division algorithm:
  - 17 iterations process 16 data bits through a running remainder
  - Each iteration: ROL remainder, compare to 10, subtract if >=10
  - After 16 shifts: remainder = one decimal digit, quotient = remaining value
  - Repeat for each digit until hitting a field boundary (Y = 0, 7, or 14)

- CLAMPMOUSE preserves the non-selected axis: when setting X clamps, it pushes
  the current Y clamp values from bank $E1 unchanged (and vice versa). This
  prevents the tool call from resetting the other axis's bounds.

- HOMEMOUSE copies clamp minimum values into screen holes, then calls the
  HomeMouse tool. The tool actually centers the position within the clamp range
  rather than moving to the absolute minimum.

- INITMOUSE pushes slot number 4 as the parameter for the InitMouse tool call.
  Slot 4 is the only mouse slot on the Apple IIgs; there is no hardware card.

- All tool calls go through DISPATCH1, the firmware's gateway to the toolbox
  locator. Parameters are pushed on the stack per IIgs toolbox conventions
  (16-bit words in REP #$30 mode).

## Cross-References

- **C4XXCODE.aii**: GODOMOUSE sets up native mode + fast speed before JSL here
- **TSETMOUSE** / **TINITMOUSE** (C4XXCODE.aii): 8-bit wrappers called by MOUSEBASIC
- **DISPATCH1**: Firmware toolbox dispatcher gateway for all tool calls
- **IENTBAS** / **OENTBAS** (C4XXCODE.aii): BASIC I/O entry points at $C405/$C407
- **KSWL** / **KSWH**: BASIC keyboard switch vector (low/high bytes)
- **BASL**: Base address of current text screen line (for cursor operations)
- **KBD** ($C000): Keyboard data register (bit 7 = key available)
- **IN** ($0200): BASIC input buffer used for MOUSEBASIC formatted output
- **LOWXCLAMP** / **HIXCLAMP** / **LOWYCLAMP** / **HIYCLAMP**: Bank $E1 clamp storage