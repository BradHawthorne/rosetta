# Slot 4 Mouse Firmware

| Property | Value |
|----------|-------|
| Component | Slot 4 Mouse Firmware |
| Location | Bank $FF |
| Address Range | $FFC400 - $FFC4FF |
| Size | 256 bytes |
| Source | Apple IIGS Monitor ROM mouse firmware |

**Source:** Apple IIGS Monitor ROM mouse firmware
**ROM Location:** Bank $FF ($FFC400-$FFC4FF + dispatch routines in Monitor)
**Size:** 256 bytes (slot ROM) + ~1KB (dispatch routines)

## Historical Context

### Evolution Timeline

| Year | Author | Contribution |
|------|--------|--------------|
| 1984 | Fern Bachman | Original Apple Mouse II protocol implementation |
| 1984-1989 | Joe Bo | IIGS adaptation, Mouse Tools integration |
| 1985-1987 | Fern Bachman | Variable and interface documentation |

### Project Codenames

The source files reference two project names:
- **Phoenix Mouse** - C4XXCODE.aii (slot ROM code)
- **Cortland Mouse** - MOUSE.MISC.aii (dispatch routines)

"Cortland" was Apple's internal codename for the Apple IIGS project.

### Why This Firmware Exists

The Apple IIGS needed to support three distinct mouse usage patterns:

1. **ProDOS 8 Applications** - Programs expecting the Apple Mouse II card interface via slot 4 screen holes
2. **GS/OS Toolbox Applications** - Programs using the Mouse Manager toolbox (Mouse Tools in Misc Tools)
3. **Hybrid Applications** - Programs that needed both interfaces

This created a challenge: the IIGS had no physical mouse card in slot 4, but software expected to find one there. The solution was a firmware-based "virtual" mouse card that:

- Reads actual mouse data from the KeyGlu chip (ADB controller)
- Translates it to the Apple Mouse II card's screen hole format
- Also updates Bank $E1 toolbox locations
- Calls Mouse Tools for standardized behavior

### Control Panel Integration

The Control Panel "Slots" screen allows users to configure slot 4 as:
- **Built-in Mouse** - Enables this virtual mouse firmware
- **Your Card** - Disables virtual mouse, allows physical card

When "Built-in Mouse" is selected, the slot 4 ROM space contains this firmware.

---

## Architecture

### Dual-Interface Design

```
┌───────────────────────────────────────────────────────────────┐
│                    Mouse Data Flow                             │
├───────────────────────────────────────────────────────────────┤
│                                                               │
│                     ┌─────────────┐                           │
│                     │   ADB Bus   │                           │
│                     │   (Mouse)   │                           │
│                     └──────┬──────┘                           │
│                            │                                  │
│                            ▼                                  │
│                     ┌─────────────┐                           │
│                     │  KeyGlu     │  Hardware registers:      │
│                     │  Chip       │  $C024 (data)             │
│                     │             │  $C027 (status)           │
│                     └──────┬──────┘                           │
│                            │                                  │
│              ┌─────────────┴─────────────┐                    │
│              │                           │                    │
│              ▼                           ▼                    │
│    ┌──────────────────┐       ┌──────────────────┐           │
│    │ Slot 4 Firmware  │       │  Mouse Manager   │           │
│    │ ($C4xx)          │       │  (Tool $03)      │           │
│    │                  │       │                  │           │
│    │ Updates screen   │       │  Updates Bank    │           │
│    │ holes at:        │◄─────►│  $E1 locations:  │           │
│    │ $47C, $4FC,      │ sync  │  $E10190-$E10197 │           │
│    │ $57C, $5FC, etc. │       │                  │           │
│    └────────┬─────────┘       └────────┬─────────┘           │
│             │                          │                      │
│             ▼                          ▼                      │
│    ┌──────────────────┐       ┌──────────────────┐           │
│    │ ProDOS 8 Apps    │       │ GS/OS Toolbox    │           │
│    │ (Apple Mouse II  │       │ Applications     │           │
│    │  compatible)     │       │                  │           │
│    └──────────────────┘       └──────────────────┘           │
│                                                               │
└───────────────────────────────────────────────────────────────┘
```

### Parameter Synchronization

When slot 4 firmware is called, it updates both locations:

| Screen Hole | Bank $E1 | Description |
|-------------|----------|-------------|
| $047C | $E10190 | Low byte of absolute X |
| $04FC | $E10191 | Low byte of absolute Y |
| $057C | $E10192 | High byte of absolute X |
| $05FC | $E10193 | High byte of absolute Y |
| $067C | $E10194 | Info (Y clamp bits) |
| $06FC | $E10195 | Spare (reserved) |
| $077C | $E10196 | Button/status byte |
| $07FC | $E10197 | Mouse mode byte |

**Important:** Updates flow from slot 4 firmware TO Bank $E1, but NOT vice versa. Programs using toolbox calls directly will have updated Bank $E1 values that are not reflected in screen holes until the next slot 4 call.

---

## ROM Memory Map

### $C400-$C4FF: Slot ROM Space

```
$C400 ─┬─ Entry Points ────────────────────────────────────────────
       │  $C400: BASICSTART (BRA to OENTBAS)
       │  $C402: $C6,$C1,$C2  (signature bytes)
       │  $C405: IENTBAS (IN# entry, SEC)
       │  $C407: OENTBAS (PR# entry, CLC)
       │
$C409 ─┼─ Pascal 1.1 Protocol Header ──────────────────────────────
       │  $C409: $01     Generic signature byte
       │  $C40A: $20     Device signature (pointing device)
       │  $C40B-$C40E:   Pascal offsets (all → PERROR)
       │  $C40F: $00     Required zero byte
       │
$C410 ─┼─ Mouse Function Offsets ──────────────────────────────────
       │  $C410: offset  SETMOUSE
       │  $C411: offset  SERVEMOUSE
       │  $C412: offset  READMOUSE (TREADMOUSE)
       │  $C413: offset  CLEARMOUSE
       │  $C414: offset  POSMOUSE
       │  $C415: offset  CLAMPMOUSE (TCLAMPMOUSE)
       │  $C416: offset  HOMEMOUSE (THOMEMOUSE)
       │  $C417: offset  INITMOUSE (TINITMOUSE)
       │  $C418-$C41C: dummy offsets (DIAGMOUSE, etc.)
       │
$C420 ─┼─ Function Implementations ────────────────────────────────
       │  TSETMOUSE, SERVEMOUSE, TINITMOUSE, CLEARMOUSE
       │  POSMOUSE, TCLAMPMOUSE, TREADMOUSE, THOMEMOUSE
       │
$C4xx ─┼─ Support Routines ────────────────────────────────────────
       │  GODOMOUSE - Native mode wrapper for dispatcher
       │  GETMDATA - Read raw KeyGlu mouse data
       │  PERROR - Pascal error return
       │
$C4FB ─┼─ Identification ──────────────────────────────────────────
       │  $C4FB: $D6,$C6,$C1,$C2  Secondary signature
       │  $C4FF: $01              Version number
       │
$C4FF ─┴───────────────────────────────────────────────────────────
```

---

## KeyGlu Hardware Interface

### Why KeyGlu?

The Apple IIGS uses the Apple Desktop Bus (ADB) for all input devices. The KeyGlu chip is a dedicated microcontroller that manages the ADB protocol and provides a simplified interface to the main CPU.

For the mouse:
- KeyGlu accumulates delta movements
- Stores button states
- Signals data availability via status register

### Status Register ($C027)

```
┌───────────────────────────────────────────────────────────────┐
│                KeyGlu Status Register ($C027)                  │
├───────────────────────────────────────────────────────────────┤
│                                                               │
│  Bit 7 ─── Mouse Register Full ─────────────────────────────  │
│            1 = Data available in $C024                        │
│            0 = No data available                              │
│                                                               │
│  Bit 6 ─── Mouse Interrupt Enable ──────────────────────────  │
│            1 = Mouse interrupts enabled                       │
│            0 = Mouse interrupts disabled                      │
│            (Read/Write)                                       │
│                                                               │
│  Bit 5 ─── (Used by FDB handlers) ──────────────────────────  │
│  Bit 4 ─── (Used by FDB handlers) ──────────────────────────  │
│  Bit 3 ─── (Used by keyboard handlers) ─────────────────────  │
│  Bit 2 ─── (Used by keyboard handlers) ─────────────────────  │
│                                                               │
│  Bit 1 ─── Position Type Available ─────────────────────────  │
│            0 = X position available (first read)              │
│            1 = Y position available (second read)             │
│            Also indicates contamination if set before read    │
│                                                               │
│  Bit 0 ─── (Used by FDB handlers) ──────────────────────────  │
│                                                               │
│  Interrupt Detection:                                         │
│    If (Bit7=1 AND Bit6=1) then mouse interrupt is pending    │
│                                                               │
└───────────────────────────────────────────────────────────────┘
```

### Data Register ($C024)

```
┌───────────────────────────────────────────────────────────────┐
│                 Mouse Data Register ($C024)                    │
├───────────────────────────────────────────────────────────────┤
│                                                               │
│  First Read (X data):                                         │
│  ┌─────┬─────┬─────┬─────┬─────┬─────┬─────┬─────┐           │
│  │  7  │  6  │  5  │  4  │  3  │  2  │  1  │  0  │           │
│  ├─────┼─────┴─────┴─────┴─────┴─────┴─────┴─────┤           │
│  │BTN1 │          X Delta Movement               │           │
│  │DOWN │   Bit 6=0: Positive (0 to +63)         │           │
│  │     │   Bit 6=1: Negative (two's complement)  │           │
│  └─────┴─────────────────────────────────────────┘           │
│                                                               │
│  Second Read (Y data):                                        │
│  ┌─────┬─────┬─────┬─────┬─────┬─────┬─────┬─────┐           │
│  │  7  │  6  │  5  │  4  │  3  │  2  │  1  │  0  │           │
│  ├─────┼─────┴─────┴─────┴─────┴─────┴─────┴─────┤           │
│  │BTN0 │          Y Delta Movement               │           │
│  │DOWN │   Bit 6=0: Positive (0 to +63)         │           │
│  │     │   Bit 6=1: Negative (two's complement)  │           │
│  └─────┴─────────────────────────────────────────┘           │
│                                                               │
│  Button bit meanings:                                         │
│    BTN0 = Primary button (usually left)                      │
│    BTN1 = Secondary button (usually right, if present)       │
│                                                               │
│  Delta range: -64 to +63 ticks per read                      │
│                                                               │
└───────────────────────────────────────────────────────────────┘
```

### Data Contamination

A critical issue with the KeyGlu interface is data contamination. The source documents this:

```
Reading Protocol:
1. Check bit 7 of $C027
   - If 0: No data available, exit
   - If 1: Data available, continue

2. Check bit 1 of $C027
   - If 0: Data is clean, read $C024 twice (X then Y)
   - If 1: Data is contaminated!
     → Read $C024 once to clear
     → Discard the byte
     → Exit without updating position
     → Next read should be clean
```

**Why contamination happens:** Certain indexed 65816 instructions perform "false reads" as part of their execution cycle. If these false reads hit $C024, they can accidentally consume the X data, leaving only Y data available.

---

## Screen Hole Variables

### Slot 4 Mouse Variables

| Address | Name | Description |
|---------|------|-------------|
| $047C | LO | Low byte of absolute X position |
| $04FC | LO+$80 | Low byte of absolute Y position |
| $057C | HI | High byte of absolute X position |
| $05FC | HI+$80 | High byte of absolute Y position |
| $067C | INFO | Info byte (bits 6,7 for Y clamps) |
| $06FC | SPARE | Reserved as temporary storage |
| $077C | BUTTON | Button/interrupt status byte |
| $07FC | MOUSMODE | Mouse mode byte |

### Slot 0 Clamp Parameters

Used during CLAMPMOUSE calls:

| Address | Name | Description |
|---------|------|-------------|
| $0478 | LOWLO | Low byte of low clamp value |
| $04F8 | HIGHLO | Low byte of high clamp value |
| $0578 | LOWHI | High byte of low clamp value |
| $05F8 | HIGHHI | High byte of high clamp value |

---

## Button Status Byte ($077C)

```
┌───────────────────────────────────────────────────────────────┐
│                Button Status Byte Format                       │
├───────────────────────────────────────────────────────────────┤
│                                                               │
│  ┌─────┬─────┬─────┬─────┬─────┬─────┬─────┬─────┐           │
│  │  7  │  6  │  5  │  4  │  3  │  2  │  1  │  0  │           │
│  ├─────┼─────┼─────┼─────┼─────┼─────┼─────┼─────┤           │
│  │BTN0 │LAST │ MOV │BTN1 │ VBL │ BUT │ MOV │LAST │           │
│  │DOWN │BTN0 │SINCE│DOWN │ INT │ INT │ INT │BTN1 │           │
│  │NOW  │READ │LAST │NOW  │     │     │     │READ │           │
│  └─────┴─────┴─────┴─────┴─────┴─────┴─────┴─────┘           │
│                                                               │
│  Bit 7: BTN0 down now (primary button currently pressed)     │
│  Bit 6: Last BTN0 read (button state at previous read)       │
│  Bit 5: X,Y moved since last read                            │
│  Bit 4: BTN1 down now (secondary button currently pressed)   │
│  Bit 3: VBL interrupt occurred                               │
│  Bit 2: Button interrupt occurred                            │
│  Bit 1: Movement interrupt occurred                          │
│  Bit 0: Last BTN1 read (button state at previous read)       │
│                                                               │
│  Button click detection pattern:                              │
│    Was down, now up: Bit7=0, Bit6=1                          │
│    Was up, now down: Bit7=1, Bit6=0                          │
│                                                               │
└───────────────────────────────────────────────────────────────┘
```

---

## Mouse Mode Byte ($07FC)

```
┌───────────────────────────────────────────────────────────────┐
│                Mouse Mode Byte Format                          │
├───────────────────────────────────────────────────────────────┤
│                                                               │
│  ┌─────┬─────┬─────┬─────┬─────┬─────┬─────┬─────┐           │
│  │  7  │  6  │  5  │  4  │  3  │  2  │  1  │  0  │           │
│  ├─────┴─────┴─────┴─────┼─────┼─────┼─────┼─────┤           │
│  │      RESERVED         │ VBL │ BUT │ MOV │ ON/ │           │
│  │                       │ INT │ INT │ INT │ OFF │           │
│  └───────────────────────┴─────┴─────┴─────┴─────┘           │
│                                                               │
│  Bit 3: Enable VBL (vertical blank) interrupts               │
│  Bit 2: Enable button state change interrupts                │
│  Bit 1: Enable movement interrupts                           │
│  Bit 0: Mouse tracking on (1) or off (0)                     │
│                                                               │
│  Common mode values:                                          │
│    $00 = Mouse off                                           │
│    $01 = Mouse on, no interrupts                             │
│    $03 = Mouse on, movement interrupts                       │
│    $05 = Mouse on, button interrupts                         │
│    $09 = Mouse on, VBL interrupts                            │
│    $0F = Mouse on, all interrupts                            │
│                                                               │
└───────────────────────────────────────────────────────────────┘
```

---

## Mouse Functions

### Entry Point Protocol

The firmware uses an offset table at $C410-$C41C. To call a function:

```asm
; Standard Apple Mouse II calling convention:
; 1. Calculate offset from $Cn00 using table
; 2. JSR to that offset

        LDX #$40            ; Slot 4 = $40
        LDY offset_table,X  ; Get function offset
        JSR ($C400),Y       ; Call function
```

Or use the maintained offsets directly after initialization.

### INITMOUSE ($C417 offset → TINITMOUSE)

**Purpose:** Initialize mouse hardware and set defaults

**Input:** None (registers don't care)
**Output:** C=0 on success

**Operation:**
1. Calls Mouse Manager InitMouse ($1803) with MouseSlot=4
2. Sets up default clamp values
3. Clears position and button state

### SETMOUSE ($C410 offset → TSETMOUSE)

**Purpose:** Set mouse operating mode

**Input:** A = Mode byte (0-$0F)
**Output:** C=0 on success, C=1 on error (A≥$10)

**Operation:**
1. Validates mode < $10
2. Calls Mouse Manager SetMouse ($1903)
3. Updates both screen hole and Bank $E1 mode bytes

### READMOUSE ($C412 offset → TREADMOUSE)

**Purpose:** Read current mouse position and button state

**Input:** None
**Output:** Screen holes updated with current data, C=0 on success

**Operation:**
1. Syncs screen holes → Bank $E1
2. Calls Mouse Manager ReadMouse ($1703)
3. Pulls result data from stack
4. Updates screen holes with new values

### SERVEMOUSE ($C411 offset)

**Purpose:** Service mouse interrupt

**Input:** None
**Output:** C=0 if mouse interrupt serviced, C=1 if not mouse interrupt

**Operation:**
1. Resets interrupt status bits (1,2,3) in BUTTON
2. Checks/clears VBL interrupt if active
3. Checks KeyGlu for mouse interrupt status
4. Sets appropriate bits in BUTTON
5. Returns C=0 if this was a mouse-related interrupt

**Usage in interrupt handler:**
```asm
        JSR SERVEMOUSE      ; At $C4nn offset
        BCS not_mouse       ; C=1 means not our interrupt
        ; Handle mouse data...
```

### CLEARMOUSE ($C413 offset)

**Purpose:** Clear mouse position to (0,0) and reset button state

**Input:** None
**Output:** C=0 on success

**Operation:**
1. Clears all screen hole positions to 0
2. Clears Bank $E1 positions ($E10190-$E10193) to 0
3. Clears button status byte
4. Reads and discards pending KeyGlu data

### POSMOUSE ($C414 offset)

**Purpose:** Set mouse position to screen hole values

**Input:** Screen holes must be pre-set with desired X,Y values
**Output:** C=0 on success

**Operation:**
1. Reads and discards KeyGlu data (clears pending)
2. Toolbox uses screen hole values as new position

### CLAMPMOUSE ($C415 offset → TCLAMPMOUSE)

**Purpose:** Set clamping bounds for mouse position

**Input:**
- A = 0 for X clamps, 1 for Y clamps
- Slot 0 screen holes set:
  - $478 = Low byte of minimum
  - $578 = High byte of minimum
  - $4F8 = Low byte of maximum
  - $5F8 = High byte of maximum

**Output:** C=0 on success

**Operation:**
1. Saves current mode and info bytes
2. Calls Mouse Manager ClampMouse ($1C03)
3. Updates mode and info with returned values

### HOMEMOUSE ($C416 offset → THOMEMOUSE)

**Purpose:** Move mouse position to center of clamp region

**Input:** None
**Output:** C=0 on success, screen holes updated

**Operation:**
1. Calculates center of X and Y clamp ranges
2. Stores center values in screen holes
3. Calls Mouse Manager HomeMouse ($1A03)
4. Clears pending KeyGlu data

---

## BASIC Input/Output

When IN#4 or PR#4 is executed, the firmware provides mouse data in a text format:

### Input Format (IN#4)

Returns a string in the input buffer at $0200:

```
+sX1X2X3X4X5,+sY1Y2Y3Y4Y5,+sBBcr

Where:
  s     = Sign (+ or -)
  X1-X5 = X position as ASCII decimal (up to 5 digits)
  Y1-Y5 = Y position as ASCII decimal (up to 5 digits)
  s     = Key status (+ if no key, - if key pressed)
  BB    = Button status (1-4)
  cr    = Carriage return

Button values:
  1 = Button still pressed (was down, is down)
  2 = Button released (was down, now up)
  3 = Button pressed (was up, now down)
  4 = Button released (was up, is up)
```

### Output (PR#4)

PR#4 with A=0 or A=1 initializes the mouse:
- A=0: Mouse off
- A=1: Mouse on with movement interrupts

---

## Mouse Tools Integration

The slot 4 firmware calls Mouse Tools (part of Misc Tools, Tool $03) for actual operations:

| Function | Tool Call | Description |
|----------|-----------|-------------|
| InitMouse | $1803 | Initialize mouse for specified slot |
| ReadMouse | $1703 | Read position and status |
| SetMouse | $1903 | Set operating mode |
| HomeMouse | $1A03 | Center mouse in clamp region |
| ClampMouse | $1C03 | Set position bounds |

The GODOMOUSE routine in the firmware:
1. Saves registers and speed
2. Switches to native mode (CLC/XCE)
3. Sets high speed (CYAREG bit 7)
4. Calls MOUSE_DISPATCHER via JSL
5. Restores emulation mode and speed

---

## Interrupt Handling

### VBL Interrupt Integration

The SERVEMOUSE routine checks for and acknowledges VBL interrupts:

```asm
SERVEMOUSE:
        LDA #$0E            ; Clear bits 1,2,3
        TRB BUTTON
        LDA >IRQ_INTFLAG    ; Check VBL status
        TAY
        AND #$08            ; Bit 3 = VBL active
        BEQ @1              ; Not VBL, skip
        STA CLRVBLINT       ; Acknowledge VBL
        ; Clear IRQ_INTFLAG bit 3
        LDA #$08
@1:     TAY
        TSB BUTTON          ; Set VBL bit in status
        ; Check for mouse-specific interrupt...
```

### Interrupt Detection

To determine if an interrupt came from the mouse:

```asm
        LDA $C027           ; KeyGlu status
        BMI has_data        ; Bit 7 = data available
        ; Not mouse interrupt
has_data:
        BVC not_mouse_int   ; Bit 6 = interrupts enabled
        ; Bit 7=1 AND Bit 6=1 means mouse interrupt
```

---

## Programming Examples

### Initialize and Read Mouse (ProDOS 8 Style)

```asm
MOUSE   EQU $C400           ; Slot 4 base

        ; Initialize mouse
        LDY #$17            ; INITMOUSE offset
        JSR (MOUSE)

        ; Set mode to tracking + movement interrupts
        LDA #$03
        LDY #$10            ; SETMOUSE offset
        JSR (MOUSE)

        ; Read position
        LDY #$12            ; READMOUSE offset
        JSR (MOUSE)

        ; Get X position
        LDA $47C            ; X low byte
        LDX $57C            ; X high byte

        ; Get Y position
        LDA $4FC            ; Y low byte
        LDX $5FC            ; Y high byte

        ; Check button
        LDA $77C            ; Button status
        BMI button_down     ; Bit 7 = button 0 down
```

### Set Clamp Bounds

```asm
        ; Set X clamps to 0-319
        LDA #0
        STA $478            ; Low byte of min
        STA $578            ; High byte of min
        LDA #<319
        STA $4F8            ; Low byte of max
        LDA #>319
        STA $5F8            ; High byte of max

        LDA #0              ; A=0 for X clamps
        LDY #$15            ; CLAMPMOUSE offset
        JSR (MOUSE)

        ; Set Y clamps to 0-199
        LDA #0
        STA $478
        STA $578
        LDA #<199
        STA $4F8
        LDA #0
        STA $5F8

        LDA #1              ; A=1 for Y clamps
        LDY #$15            ; CLAMPMOUSE offset
        JSR (MOUSE)
```

---

## Cross-References

| Component | Relationship |
|-----------|--------------|
| **ADB Manager** | Underlying hardware communication |
| **Mouse Manager** | Toolbox interface (Tool $03) |
| **Misc Tools** | Contains Mouse Tools implementation |
| **Control Panel** | Slot 4 configuration |
| **KeyGlu** | Hardware interface chip |
| **VBL Interrupt** | Timing synchronization |

---

## Notes

1. **False Read Warning** - Some 65816 indexed instructions cause false reads. Avoid indexed access to $C024 or data may be lost/corrupted.

2. **Speed Optimization** - The firmware switches to 2.8MHz (CYAREG bit 7) during tool calls for faster execution.

3. **Pascal Protocol** - The Pascal 1.1 protocol header exists but all four entry points (PINIT, PREAD, PWRITE, PSTATUS) return errors. The mouse is not usable via Pascal I/O.

4. **GS/OS Applications** - Native toolbox applications should use Mouse Manager directly rather than slot 4 firmware for better integration.

5. **Screen Hole Timing** - Screen holes are updated atomically during READMOUSE but may be stale if only toolbox calls are used.

---

## References

- Slot 4 mouse slot-ROM firmware
- Mouse dispatch routines
- Mouse variable documentation
- Apple IIGS Firmware Reference, Chapter 8
- Apple IIGS Toolbox Reference, Mouse Manager
- Apple Mouse II Technical Reference