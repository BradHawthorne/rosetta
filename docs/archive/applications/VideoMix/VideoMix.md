# VideoMix - Video Overlay Control

## Overview

VideoMix is a utility for controlling the Apple IIGS Video Overlay Card (Tool #33). It consists of an INIT that performs card detection and an NDA that provides a user interface for configuring video overlay, graphics mixing, and video adjustment.

Key Features:
1. **Key color selection** - Pick transparent color
2. **Video/Graphics mixing** - Dissolve controls
3. **Video adjustment** - Tint and color controls
4. **Pick from screen** - Color picker tool
5. **Keyboard shortcuts** - Quick toggle controls

## Components

```
VideoMix.INIT:
  - Loads Tool #33 at boot time
  - Performs Video Overlay Card presence test
  - Handles long interrupt-off period safely

VideoMix.NDA:
  - User interface for overlay control
  - Key color configuration
  - Video/graphics dissolve mixing
  - Video signal adjustment
```

## Version History

```
Version 1.1 F1 (4/24/89):
  - Changed period to once per second
  - Fixed tool load/unload timing
  - Added LoadVDTool/UnLoadVDTool routines

Version 1.1 F2 (4/25/89):
  - Fixed WeLoadedIt/WeStartedIt initialization

Version 1.2 (7/13/89):
  - Fixed button mousedown event retention
  - Fixed DAInit/DAOpen tool call issues

Version 1.2 Final (11/3/89):
  - Final release

Version 1.3 (4/3/90, 7/12/91):
  - Fixed ESC key crash bug
  - Fixed update problem when tool not loaded
  - Updated copyright
```

## NDA Modes (SelectMode)

```
Mode Values:
  11 - Key Color Selection (default)
  2  - Video/Graphics Mix
  3  - Video Adjust
  77 - About Box
  98 - No Card Error
  99 - Tool Error
```

## Key Color Selection (Mode 11)

```
Color Grid:
  - 16-color palette display
  - Click to select key (transparent) color
  - Current color highlighted
  - Supports 320 and 640 modes

Pick from Screen:
  - Hand cursor for screen picking
  - Click anywhere to sample color
  - Sets sampled color as key color
```

## Video/Graphics Mix (Mode 2)

```
Dissolve Sliders:
  - Left slider: Key color dissolve
  - Right slider: Non-key dissolve
  - 7 levels each (0-6)
  - Graphics at top, Video at bottom

Dissolve Levels:
  DissLevel[0] = 0      - Full video
  DissLevel[1] = 5462
  DissLevel[2] = 16384
  DissLevel[3] = 27308
  DissLevel[4] = 38230
  DissLevel[5] = 49152
  DissLevel[6] = 60075  - Full graphics
  DissLevel[7] = 65535

ESC Key Function:
  - Toggle between default and last saved
  - Default: Key=6 (graphics), Non-Key=0 (video)
```

## Video Adjust (Mode 3)

```
Tint Control:
  - Up/Down arrows adjust hue
  - Hold Open-Apple for fast adjustment
  - VDInConvAdj(InHueAdj, AdjInc/AdjDec)

Color Control:
  - Up/Down arrows adjust saturation
  - Hold Open-Apple for fast adjustment
  - VDInConvAdj(InSatAdj, AdjInc/AdjDec)

Arrow Positions:
  ArrowHX/ArrowHY - Tint arrow location
  ArrowCX/ArrowCY - Color arrow location
```

## Keyboard Shortcuts

```
Key Bindings:
  ESC     - Toggle default/saved dissolve
  I/i     - Toggle interlace mode
  Return  - Confirm (like OK button)
```

## Control Handles

```
CHandle Array:
  CHandle[1]  - OK button (Video Adjust)
  CHandle[2]  - Video/Graphics Mix button
  CHandle[3]  - Video Adjust button
  CHandle[4]  - OK button (Mix mode)
  CHandle[5]  - Cancel button
  CHandle[7]  - OK button (About box)
  CHandle[12] - Pick from Screen checkbox
```

## Video Overlay Card Calls

```
Tool #33 Functions:
  VDKeySetKCol(R,G,B) - Set key color RGB
  VDKeyGetKCol        - Get key color
  VDKeySetKDiss       - Set key dissolve
  VDKeyGetKDiss       - Get key dissolve
  VDKeySetNKDiss      - Set non-key dissolve
  VDKeyGetNKDiss      - Get non-key dissolve
  VDInConvAdj         - Adjust video input
  VDGGControl         - Graphics generator control
  GetKeyIndex         - Get key color index
```

## Window Parameters

```
Window Position:
  Top:    30
  Left:   10
  Bottom: 184
  Right:  175

Window Dimensions:
  Width2/Height2 - Content area size

Slider Positions:
  SliderX1/SliderY1 - Left slider
  SliderX2/SliderY2 - Right slider
  SlidePos1/SlidePos2 - Current positions
  SlideMin/SlideMax - Slider bounds
```

## Hand Cursor

```
Custom Cursor:
  - 18 slices, 4 words wide
  - Hot spot at (1, 6) or (1, 8)
  - Hand shape for picking colors
  - Defined via StuffHex calls
```

## NDA Entry Points

```
DAOpen:
  - Create window
  - Load Tool #33
  - Initialize controls and dissolve values

DAClose:
  - Close window
  - Unload Tool #33

DAAction:
  - Handle events (mouse, key, update)
  - Process control clicks
  - Update displays

DAInit:
  - Initialize on startup
  - Set default values
  - Create hand cursor
```

## Files

| File | Description |
|------|-------------|
| VideoMix.INIT/vdinit.asm | Boot-time card detection |
| VideoMix.INIT/makefile | INIT build script |
| VideoMix.NDA/PokeyNDA.Pii | Main NDA Pascal source |
| VideoMix.NDA/PokeyUnit.Pii | Support unit |
| VideoMix.NDA/VideoMixNDA.rii | Resource definitions |
| VideoMix.NDA/makefile | NDA build script |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| Tool #33 | Video Overlay Card control |
| Desk Manager | NDA hosting |
| Window Manager | Control window |
| Control Manager | Buttons, checkboxes |
| QuickDraw | Color picker, drawing |
| Event Manager | Mouse/keyboard input |
