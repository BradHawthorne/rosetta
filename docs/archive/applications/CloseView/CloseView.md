# CloseView - Screen Magnification

## Overview

CloseView is an accessibility tool that provides screen magnification for Apple IIGS users with visual impairments. Written by Don J. Brady, it magnifies a portion of the screen around the cursor, with configurable zoom levels and display options.

Key Features:
1. **Screen magnification** - 2x to 12x zoom
2. **Cursor tracking** - Magnified view follows cursor
3. **Invert option** - White-on-black display
4. **Keyboard control** - Toggle via keyboard shortcuts
5. **BRAM persistence** - Settings saved in battery RAM

## Version Information

```
File: CloseViewII.equ
Project: Close View GS
Author: Don J. Brady
Created: 12/05/89
Copyright: Apple Computer, Inc. 1989, 1990
```

## Change Flag Bits

```
State Change Flags:
  cfOnOff     = $80 - Change on/off state
  cfMagnify   = $40 - Change magnification state
  cfPowerUp   = $20 - Increase zoom level
  cfPowerDown = $10 - Decrease zoom level
  cfInvert    = $08 - Toggle invert mode
```

## Hardware Registers

```
Memory Addresses:
  VirtualScreen  = $012000 - Virtual screen buffer
  RealScreen     = $E12000 - Physical screen memory
  SCBData        = $E19D00 - Scan line control bytes
  ColorTableData = $E19E00 - Color palettes

System Globals:
  EMXPos     = $E100E9 - Mouse X position
  EMYPos     = $E100EB - Mouse Y position
  TickCnt    = $E100DC - System tick counter

Hardware:
  SHADOW     = $E1C035 - Shadow register
  NEWVIDEO   = $E1C029 - Video control register
  VGCINT     = $E1C023 - VGC interrupt register
  KBD        = $E1C000 - Keyboard data
  KBDSTRB    = $E1C010 - Keyboard strobe
  KEYMODREG  = $E1C025 - Key modifiers
  SPEAKER    = $E1C030 - Speaker toggle
```

## Battery RAM Settings

```
BRAM Location: $5B (cvBRAM)

Bit Layout:
  Bits 0-3: Power level (zoom factor)
  Bit 4:    Use keyboard shortcuts (cvUseKeys)
  Bit 5:    Magnify active (cvMagnify)
  Bit 6:    Invert display (cvInvert)
  Bit 7:    CloseView enabled (cvEnabled)

Masks:
  cvPowerMask = %00001111 - Power bits
  cvUseKeys   = %00010000 - Keyboard shortcuts
  cvMagnify   = %00100000 - Magnification active
  cvInvert    = %01000000 - Invert colors
  cvEnabled   = %10000000 - Feature enabled

Default: cvUseKeys + 2 (2x zoom, shortcuts enabled)
```

## Zoom Levels

```
Power Settings:
  Power 0 = 2x magnification
  Power 1 = 3x magnification
  Power 2 = 4x magnification
  Power 3 = 6x magnification
  Power 4 = 8x magnification
  Power 5 = 12x magnification
```

## Status Record

```
CVStatusRec Structure:
┌─────────────────────────────────────────────────────────────────────────┐
│ Offset │ Name     │ Size │ Description                                 │
├────────┼──────────┼──────┼─────────────────────────────────────────────┤
│ $00    │ enabled  │ 2    │ CloseView enabled flag                      │
│ $02    │ invert   │ 2    │ Invert display flag                         │
│ $04    │ magnify  │ 2    │ Magnification active                        │
│ $06    │ usekeys  │ 2    │ Keyboard shortcuts enabled                  │
│ $08    │ power    │ 2    │ Zoom level (2,3,4,6,8,12)                   │
│ $0A    │ noScreen │ 2    │ Screen blanked flag                         │
│ $0C    │ wasOn    │ 2    │ Previous on state                           │
└─────────────────────────────────────────────────────────────────────────┘
```

## Cursor Information

```
CursorInfo Record:
  location (4) - Cursor position (Point)
  height   (2) - Cursor height in lines
  width    (2) - Cursor width in bytes
  hotSpot  (4) - Hot spot position (Point)
```

## QuickDraw Structures

```
LocInfo Record:
  portSCB       (2) - Port SCB
  ptrToPiximage (4) - Pixel image pointer
  width         (2) - Row width in bytes
  boundsRect    (8) - Bounding rectangle

Rectangle:
  top    (2)
  left   (2)
  bottom (2)
  right  (2)

Point:
  v (2) - Vertical coordinate
  h (2) - Horizontal coordinate
```

## Event/Task Records

```
Event Record:
  what      (2) - Event type
  message   (4) - Event data
  when      (4) - Tick count
  where     (4) - Mouse position
  modifiers (2) - Modifier keys

WMTask Record:
  wmEvent         (16) - Event data
  wmTaskData      (4)  - Task data
  wmTaskMask      (4)  - Task mask
  wmLastClickTick (4)  - Last click time
  wmClickCount    (2)  - Click count
  wmTaskData2-4   (12) - Additional data
  wmLastClickPt   (4)  - Last click point
```

## GS/OS Notification

```
Notification Events:
  neReserved    = $0001
  neGSOStoP8    = $0002
  neP8toGSOS    = $0004
  neDiskInsert  = $0008
  neDiskEject   = $0010
  neShutDown    = $0020
  neVolChange   = $0040

AddNotifyProc Macro:
  pea $2034
  jsl $E100B0
```

## Files

| File | Description |
|------|-------------|
| Core.aii | Core magnification engine |
| NDA.aii | NDA interface |
| Patches.aii | System patches |
| Data.aii | Data definitions |
| CloseView.equ | Legacy equates |
| CloseViewII.equ | Current equates |
| CloseView.make | Build file |
| ReleaseNotes | Version history |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| QuickDraw | Screen rendering |
| Event Manager | Cursor tracking |
| ADB Manager | Keyboard shortcuts |
| Battery RAM | Settings persistence |
| Desk Manager | NDA hosting |
