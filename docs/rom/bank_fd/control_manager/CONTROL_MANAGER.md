# Control Manager Documentation (Tool #10)

| Property | Value |
|----------|-------|
| Component | Control Manager Documentation (Tool #10) |
| Tool Number | $10 (16) |
| Location | Bank $FD |
| Address Range | $FD7000 - $FDAFFF |
| Size | 16,384 bytes |
| ROM Versions | 3.2 |
| Source Files | `GSToolbox/ControlMgr/` |


Source: `GSToolbox/ControlMgr/`
ROM Location: Banks $FD-$FE (Toolbox)
Version: 3.2
Tool Number: $10 (16)

## Overview

The Control Manager handles user interface controls. Originally written by Dan Oliver, it manages buttons, checkboxes, radio buttons, scroll bars, and custom controls. Controls are drawn, tracked, and respond to user interaction through a unified API.

### Key Features

1. **Standard controls** - Buttons, checkboxes, radio buttons, scroll bars
2. **Custom defProcs** - Extensible control types
3. **Control tracking** - Mouse interaction handling
4. **Value management** - Min/max/current values
5. **Color tables** - Customizable appearance
6. **Drag support** - DragControl for movable controls

## Control Architecture

### Control List

Each window maintains a linked list of controls:

```
Window Control List:
  window.wControls ──► Control A
                      │ CtlNext
                      ▼
                      Control B
                      │ CtlNext
                      ▼
                      Control C
                      │ CtlNext = 0
                      ▼
                      (end)
```

### Control Record

```
Control Record ($28 bytes):
  ┌────────────────────────────────────────┐
  │ CtlNext (4)     - Next control pointer │
  │ CtlOwner (4)    - Window port          │
  │ CtlRect (8)     - Bounding rectangle   │
  │ CtlFlag (1)     - Flags                │
  │ CtlHilite (1)   - Highlight state      │
  │ CtlValue (2)    - Current value        │
  │ CtlProc (4)     - Definition proc      │
  │ CtlAction (4)   - Action procedure     │
  │ CtlData (4)     - Control data         │
  │ CtlRefCon (4)   - Reference constant   │
  │ CtlColor (4)    - Color table pointer  │
  └────────────────────────────────────────┘
```

### Extended Record (Scroll Bars)

```
Scroll Bar Extension:
  ┌────────────────────────────────────────┐
  │ Standard Control ($00-$27)             │
  ├────────────────────────────────────────┤
  │ Thumb (8)       - Thumb rectangle      │
  │ PageRegion (8)  - Page region bounds   │
  └────────────────────────────────────────┘
```

## Standard Control Types

### Simple Button

```
Simple Button:
  ┌─────────────────────────┐
  │        OK               │
  └─────────────────────────┘

Properties:
  - Rectangular outline
  - Centered text title
  - Momentary action (returns on release)
  - CtlData: pointer to title string
  - Part code: BUTT_PART (2)
```

### Checkbox

```
Checkbox:
  ┌──┐
  │✓ │ Enable sounds
  └──┘

Properties:
  - Square box with optional check mark
  - Label to right of box
  - Value: 0=unchecked, 1=checked
  - Toggles on click
  - Part code: CHECK_PART (3)
```

### Radio Button

```
Radio Button:
  ◉ Option A
  ○ Option B
  ○ Option C

Properties:
  - Circle with optional fill
  - Label to right
  - Value: 0=off, 1=on
  - Grouped for mutual exclusion
  - Part code: RADIO_PART (4)
```

### Scroll Bar

```
Vertical Scroll Bar:
  ┌───┐
  │ ▲ │  ← UP_PART (5)
  ├───┤
  │   │  ← UPP_PART (7) - page up
  │   │
  ├───┤
  │███│  ← THUMB_PART (129)
  ├───┤
  │   │  ← DOWNP_PART (8) - page down
  │   │
  ├───┤
  │ ▼ │  ← DOWN_PART (6)
  └───┘

Properties:
  - Arrows at ends
  - Draggable thumb
  - Page regions above/below thumb
  - Value: position (0 to max-view)
  - Extended record with Thumb/PageRegion
```

## Control Tracking

### TrackControl Flow

```
TrackControl(startPt, action, ctlHandle):
  1. Determine which part was clicked
  2. While mouse button down:
     a. Highlight part if mouse in part
     b. Unhighlight if mouse leaves
     c. Call action procedure (if provided)
  3. On release:
     - Return final part code (0 if outside)
```

### Action Procedure

The action procedure is called during tracking:

```
ActionProc(ctlHandle, partCode):
  - Called repeatedly while tracking
  - Use for continuous actions (scrolling)
  - Can modify control value
```

## Definition Procedure

Custom controls implement a defProc that responds to messages:

### DefProc Messages

| Message | Input | Output | Description |
|---------|-------|--------|-------------|
| drawCntl (0) | hilite flag | - | Draw control |
| calcCRect (1) | - | drag rect | Compute drag bounds |
| testCntl (2) | point | part code | Hit test |
| initCntl (3) | - | - | Additional init |
| dispCntl (4) | - | - | Additional cleanup |
| posCntl (5) | delta | - | Drag completed |
| thumbCntl (6) | - | drag info | Setup for thumb drag |
| dragCntl (7) | - | - | Perform dragging |
| autoTrack (8) | - | - | Called during track |
| newValue (9) | value | - | Value changed |
| setParams (10) | min, max | - | Range changed |
| moveCntl (11) | h, v | - | Move control |
| recSize (12) | - | size | Return record size |

### drawCntl Parameter

| Value | Meaning |
|-------|---------|
| 0 | Draw normal state |
| 1-253 | Draw with part highlighted |
| 255 | Draw inactive (dimmed) |

## Color Tables

### Simple Button Colors

```
Color Table (10 bytes):
  simpOutline  - Outline color
  simpNorBack  - Normal background
  simpSelBack  - Selected background
  simpNorText  - Normal text color
  simpSelText  - Selected text color
```

### Scroll Bar Colors

```
Color Table (16 bytes):
  scrollOutline   - Outline color
  ArrowNorColor   - Normal arrow
  ArrowSelColor   - Selected arrow
  ArrowBackColor  - Arrow background
  ThumbNorColor   - Thumb color (4 bytes)
  PageRgnColor    - Page region color
  InactiveColor   - Inactive state
```

## Tool Calls

### Initialization

| Call | Number | Description |
|------|--------|-------------|
| CtlBootInit | $0110 | Boot initialization |
| CtlStartUp | $0210 | Application startup |
| CtlShutDown | $0310 | Application shutdown |
| CtlVersion | $0410 | Get version number |
| CtlReset | $0510 | Reset |
| CtlStatus | $0610 | Check if active |

### Control Creation

| Call | Number | Description |
|------|--------|-------------|
| NewControl | $0910 | Create new control |
| NewControl2 | $3110 | Extended creation |
| DisposeControl | $0A10 | Dispose control |
| KillControls | $0B10 | Dispose all in window |

### Control Drawing

| Call | Number | Description |
|------|--------|-------------|
| DrawControls | $1010 | Draw all in window |
| DrawOneCtl | $2510 | Draw single control |
| HiliteControl | $1110 | Set highlight state |
| ShowControl | $1210 | Make visible |
| HideControl | $1310 | Make invisible |
| EraseControl | $2410 | Erase control |

### Control Interaction

| Call | Number | Description |
|------|--------|-------------|
| TrackControl | $1410 | Track mouse in control |
| TestControl | $1510 | Hit test point |
| FindControl | $1610 | Find control at point |
| SetCtlAction | $1710 | Set action procedure |
| GetCtlAction | $1810 | Get action procedure |

### Control Values

| Call | Number | Description |
|------|--------|-------------|
| GetCtlValue | $1910 | Get current value |
| SetCtlValue | $1A10 | Set current value |
| GetCtlParams | $1D10 | Get min/max values |
| SetCtlParams | $1C10 | Set min/max values |

### Control Properties

| Call | Number | Description |
|------|--------|-------------|
| SetCtlRefCon | $1B10 | Set reference constant |
| GetCtlRefCon | $2610 | Get reference constant |
| SetCtlTitle | $2010 | Set control title |
| GetCtlTitle | $2110 | Get control title |
| SetCtlData | $2E10 | Set control data |
| GetCtlData | $2D10 | Get control data |
| SetCtlColor | $2310 | Set color table |
| GetCtlColor | $2710 | Get color table |

### Control Movement

| Call | Number | Description |
|------|--------|-------------|
| MoveControl | $1E10 | Move to position |
| DragControl | $1F10 | Drag with constraints |
| SetCtlRect | $2910 | Set bounding rectangle |
| GetCtlRect | $2A10 | Get bounding rectangle |

### Extended Calls

| Call | Number | Description |
|------|--------|-------------|
| GetCtlID | $2B10 | Get control ID |
| SetCtlID | $2C10 | Set control ID |
| GetCtlMoreFlags | $2F10 | Get extended flags |
| SetCtlMoreFlags | $3010 | Set extended flags |
| FindTargetControl | $3210 | Find target control |
| MakeThisCtlTarget | $2810 | Make control target |
| HandleControl | $3310 | Handle control event |

## Startup Sequence

```
CtlStartUp(userID, zpAddress):
  1. Allocate direct page
  2. Allocate data area
  3. Initialize icon font
  4. Set up graphics mode (320/640)
  5. Calculate arrow dimensions
  6. Register with Tool Locator
```

## Source Files

| File | Description |
|------|-------------|
| ControlMgr.asm | Main Control Manager source |
| equates.asm | Control Manager equates |
| defprocs.asm | Standard definition procedures |
| SuperControl.asm | Extended control support |
| SuperEquates.asm | Extended equates |
| NewControl2.asm | NewControl2 implementation |
| StatTextProc.asm | Static text control |
| PicProc.asm | Picture control |
| CtlPatch.asm | Patches |

## Version History

| Date | Author | Change |
|------|--------|--------|
| 1986 | Dan Oliver | Original implementation |
| Aug 27, 1987 | Dan Oliver | Start ROMing |
| Jun 29, 1988 | Steven Glass | DragRect call linkage |
| Jul 24, 1988 | Steven Glass | Scroll bar value validation |
| Jan 4, 1991 | Dave Lyons | minScrollDelay added |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| Window Manager | Window controls |
| Menu Manager | Pop-up menus |
| QuickDraw | Control drawing |
| Dialog Manager | Dialog controls |
| Resource Manager | Control templates |

## References

- GSToolbox/ControlMgr/*.asm
- Apple IIGS Toolbox Reference Volume 2