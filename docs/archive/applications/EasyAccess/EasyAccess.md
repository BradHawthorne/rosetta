# EasyAccess - Keyboard Accessibility

## Overview

EasyAccess provides keyboard accessibility features for Apple IIGS users who have difficulty using a standard keyboard and mouse. Written by Don J. Brady, it implements Sticky Keys and Mouse Keys functionality to make the computer more accessible.

Key Features:
1. **Sticky Keys** - Sequential modifier key input
2. **Mouse Keys** - Numeric keypad controls mouse
3. **Keyboard sounds** - Audio feedback
4. **BRAM settings** - Persistent configuration
5. **ROM 03 support** - Enhanced ADB integration

## Version Information

```
File: EasyAccess.equ
Project: Easy Access for the IIGS
Author: Don J. Brady
Created: 02/09/90
Copyright: Apple Computer, Inc. 1990
```

## Keyboard Scan Codes

```
Modifier Keys:
  kcRESET     = $7F7F - Reset (special)
  kcCONTROL   = $36   - Control key
  kcAPPLE     = $37   - Apple/Command key
  kcSHIFT     = $38   - Shift key
  kcCAPSLOCK  = $39   - Caps Lock
  kcOPTION    = $3A   - Option key

Numeric Keypad:
  kcPAD_0 - kcPAD_9   - Numbers 0-9
  kcPAD_PERIOD   = $41 - Decimal point
  kcPAD_MULTIPLY = $43 - Multiply
  kcPAD_PLUS     = $45 - Plus
  kcPAD_CLEAR    = $47 - Clear
  kcPAD_DIVIDE   = $4B - Divide
  kcPAD_ENTER    = $4C - Enter
  kcPAD_MINUS    = $4E - Minus
  kcPAD_EQUAL    = $51 - Equals

Key Masks:
  kcMask    = $7F7F - Key code mask
  kcKeyUp   = $0080 - Key up flag (bit 7)
  kcFirstMod = kcCONTROL
  kcLastMod  = kcOPTION
  nullKey   = $FF   - No key pressed
```

## Modifier Key Bits

```
KEYMODREG Bit Layout:
  kmApple    = %10000000 - Apple key down
  kmOption   = %01000000 - Option key down
  kmKeypad   = %00010000 - Keypad key
  kmRepeat   = %00001000 - Auto-repeat
  kmCapsLock = %00000100 - Caps Lock on
  kmControl  = %00000010 - Control key down
  kmShift    = %00000001 - Shift key down

  kmMask = kmApple + kmOption + kmControl + kmShift
```

## System Globals

```
Mouse Position:
  EMXPos  = $E100E9 - Global X position
  EMYPos  = $E100EB - Global Y position
  EMBStat = $E100E7 - Mouse button status

Timing:
  TickCnt = $E100DC - System tick counter
```

## Hardware Registers

```
Keyboard:
  KBD       = $E1C000 - Keyboard data
  KBDSTRB   = $E1C010 - Keyboard strobe
  KEYMODREG = $E1C025 - Key modifiers

Mouse/ADB:
  MOUSEDATA = $E1C024 - Mouse data
  DATAREG   = $E1C026 - ADB data register
  KMSTATUS  = $E1C027 - Keyboard/mouse status

Other:
  SPEAKER   = $E1C030 - Speaker toggle
  CYAREG    = $E1C036 - CYA register
```

## ADB Microcontroller RAM

```
(Valid for ADB version $06 only)

Addresses:
  mcMicroStatus = $12 - Micro status byte
  mcStickyBits  = $11 - Sticky key state

mcMicroStatus Bits:
  mcStickyKeysOn = %00010000 - Sticky Keys active
  mcMouseKeysOn  = %00001000 - Mouse Keys active

mcStickyBits Layout:
  Locked Modifiers (high nibble):
    mcLockedApple   = %10000000
    mcLockedOption  = %01000000
    mcLockedControl = %00100000
    mcLockedShift   = %00010000

  Stuck Modifiers (low nibble):
    mcStuckApple   = %00001000
    mcStuckOption  = %00000100
    mcStuckControl = %00000010
    mcStuckShift   = %00000001

  mcStuckMask = %00001111
  mcLockMask  = %11110000
```

## ADB Version Support

```
ADB Versions:
  adbVerROM01   = $05 - ROM 01 version
  adbVerROM03   = $06 - ROM 03 version
  adbNewVersion = $06 - Enhanced version
```

## Mouse Keys Constants

```
Button State Bits:
  mbNewButton0 = $8000 - New button 0 state
  mbOldButton0 = $4000 - Previous button 0
  mbNewButton1 = $1000 - New button 1 state
  mbOldButton1 = $0100 - Previous button 1

State Flags:
  newButton   = %00000100 - Button changed
  newPosition = %00000010 - Position changed

Direction Bits (MouseDirection):
  mdVPlus  = %00000001 - Down
  mdVMinus = %00000010 - Up
  mdHPlus  = %00000100 - Right
  mdHMinus = %00001000 - Left
```

## BRAM Parameters

```
BRAM Offsets:
  bpMKeysDelay = $55 - Mouse Keys initial delay
  bpMKeysAccel = $56 - Mouse Keys acceleration
  bpMKeysSpeed = $57 - Mouse Keys maximum speed
```

## Sticky Keys Operation

```
Sticky Keys allows sequential modifier input:

Normal:     Press Shift+A together
Sticky:     Press Shift, release, press A

States:
  1. Modifier pressed = "stuck" (temporary)
  2. Press again = "locked" (persistent)
  3. Non-modifier key = applies modifier, unsticks
  4. Five Shift presses = toggle Sticky Keys
```

## Mouse Keys Operation

```
Numeric keypad controls mouse movement:

  7 8 9     - Diagonal and vertical up
  4   6     - Left and right
  1 2 3     - Diagonal and vertical down

  5         - Mouse button click
  0         - Hold mouse button
  .         - Release mouse button

Speed:
  - Starts slow (delay period)
  - Accelerates to maximum speed
  - Configurable via BRAM
```

## Toolbox References

```
Tool Calls Used:
  EMStatus     = $0606 - Event Manager status
  GetNextEvent = $0A06 - Get next event
  DrawMenuBar  = $2A0F - Redraw menu bar
  mouseClamps  = $000C - GetAddr mouse clamps
```

## Patch Vector

```
BRAMSetupVec = $25

Used to patch $E10094 vector for
intercepting BRAM setup calls.
```

## Files

| File | Description |
|------|-------------|
| EasyAccess.aii | Main implementation |
| EasyAccess.equ | Equates and constants |
| EasyAccess.make | Build file |
| ReleaseNotes | Version history |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| ADB Manager | Keyboard input |
| Event Manager | Mouse events |
| Battery RAM | Settings storage |
| Desk Manager | INIT loading |
