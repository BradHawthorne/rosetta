# Window Manager Documentation (Tool #0E)

| Property | Value |
|----------|-------|
| Component | Window Manager Documentation (Tool #0E) |
| Tool Number | $0E (14) |
| Location | Bank $FD |
| Address Range | $FD0000 - $FD3FFF |
| Size | 16,384 bytes |
| ROM Versions | 3.0 |
| Source Files | Apple IIGS ROM (Window Manager, Tool #$0E) |


Source: Apple IIGS ROM (Window Manager, Tool #$0E)
ROM Location: Banks $FD-$FE (Toolbox)
Version: 3.0
Tool Number: $0E (14)

## Overview

The Window Manager provides windowing services for Apple IIGS applications. Originally written by Dan Oliver, it manages overlapping windows, the desktop, and integrates with TaskMaster for event-driven programming.

### Key Features

1. **Overlapping windows** - Z-ordered window stack
2. **Desktop management** - Background and gray region
3. **TaskMaster** - High-level event loop
4. **Custom defProcs** - Extensible window types
5. **Frame controls** - Built-in scrollbars, close, zoom

## Window Architecture

### Window Stack

```
Window Stack (Z-order):
  topwind ──► Window A (front)
              │ wNext
              ▼
              Window B
              │ wNext
              ▼
              Window C (back)
              │ wNext = 0
              ▼
              (bottom)
```

### Window Record

The window record embeds a GrafPort plus window-specific data:

```
Window Record (212 bytes):
  ┌────────────────────────────────────────┐
  │ wNext (4)      - Link to next window   │
  ├────────────────────────────────────────┤
  │ wPort (170)    - Embedded GrafPort     │
  │   - PortSCB, ImageRef, Width           │
  │   - BoundsRect, PortRect               │
  │   - ClipRgn, VisRgn                    │
  │   - Patterns, Pen, Font, Colors        │
  ├────────────────────────────────────────┤
  │ wDefProc (4)   - Definition procedure  │
  │ wRefCon (4)    - Application data      │
  │ wContDraw (4)  - Content draw routine  │
  │ wReserved (4)                          │
  │ wStrucRgn (4)  - Structure region      │
  │ wContRgn (4)   - Content region        │
  │ wUpdateRgn (4) - Update region         │
  │ wControls (4)  - Content controls      │
  │ wFrameCtls (4) - Frame controls        │
  │ wFrame (2)     - Frame flags           │
  └────────────────────────────────────────┘
```

### Window Regions

```
Window Regions:
  ┌─────────────────────────────────────┐
  │ Structure Region (wStrucRgn)        │
  │  ┌──────────────────────────────┐   │
  │  │ Title Bar / Frame            │   │
  │  ├──────────────────────────────┤   │
  │  │                              │   │
  │  │  Content Region (wContRgn)   │   │
  │  │                              │   │
  │  │  ┌──────────────────────┐    │   │
  │  │  │ Update Region        │    │   │
  │  │  │ (needs redraw)       │    │   │
  │  │  └──────────────────────┘    │   │
  │  │                              │   │
  │  └──────────────────────────────┘   │
  └─────────────────────────────────────┘
```

## Frame Flags

The wFrame word controls window appearance and behavior:

| Flag | Description |
|------|-------------|
| F_TITLE ($8000) | Has title bar |
| F_CLOSE ($4000) | Has close box |
| F_ZOOM ($0100) | Has zoom box |
| F_GROW ($0400) | Has grow box |
| F_RSCRL ($1000) | Has right scroll bar |
| F_BSCRL ($0800) | Has bottom scroll bar |
| F_INFO ($0010) | Has information bar |
| F_MOVE ($0080) | Allow drag by title bar |
| F_VIS ($0020) | Window is visible |
| F_HILITED ($0001) | Frame is highlighted |

## TaskMaster

TaskMaster provides a high-level event loop that handles common window operations automatically.

### TaskMaster Flow

```
TaskMaster Loop:
  1. Call GetNextEvent
  2. Process event based on taskMask:
     - Menu key equivalents (TM_MENUKEY)
     - Update events (TM_UPDATE)
     - Find window (TM_FINDW)
     - Menu selection (TM_MENUSLT)
     - Window dragging (TM_DRAGW)
     - Content clicks (TM_CONTENT)
     - Close/Zoom/Grow handling
  3. Return action code and data
```

### Extended Task Record

```
Extended Task Record (46 bytes):
  Event Record:
    what (2)       - Event code
    message (4)    - Event message
    when (4)       - Tick count
    where (4)      - Mouse position
    modifiers (2)  - Modifier keys

  TaskMaster Extensions:
    taskData (4)   - Return value (window, menu ID, etc.)
    taskMask (4)   - Feature mask
    lastClickWhen (4) - For double-click detection
    clickCount (2) - Click count
    taskData2-4    - Additional return data
    lastClickY/X   - Last click position
```

### TaskMaster Return Codes

| Code | Name | Meaning |
|------|------|---------|
| $0000 | inNull | No action needed |
| $0010 | wInDesk | Desktop click |
| $0011 | wInMenuBar | Menu bar click |
| $0013 | winContent | Content click |
| $0014 | wInDrag | Drag region |
| $0015 | wInGrow | Grow box |
| $0016 | wInGoAway | Close box |
| $0017 | wInZoom | Zoom box |
| $0021 | wInControl | Control click |

## Window Definition Procedure

Custom window types are created with definition procedures (defProcs).

### DefProc Messages

| Message | Description |
|---------|-------------|
| wDraw (0) | Draw window frame |
| wHit (1) | Hit test point |
| wCalcRgns (2) | Calculate regions |
| wNew (3) | Additional initialization |
| wDispose (4) | Additional cleanup |
| wRecSize (7) | Return extra record size |

### wCallDefProc

Generic defProc interface for extended operations:

```
Set Operations (0-11):
  wSetTitle, wSetColorTable, wSetZoomRect...

Get Operations (12-24):
  wGetTitle, wGetColorTable, wGetZoomRect...

Action Operations (25-33):
  wDrawInfo, wZoomWindow, wStartMove, wStartGrow...
```

## Desktop Management

### GrayRgn

The desktop region (GrayRgn) represents the available screen area minus the menu bar.

```
Desktop Structure:
  ┌──────────────────────────────┐
  │ Menu Bar                     │ ← Not part of GrayRgn
  ├──────────────────────────────┤
  │                              │
  │        Desktop               │ ← GrayRgn
  │        (GrayRgn)             │
  │                              │
  │   ┌──────────┐               │
  │   │ Window   │               │
  │   └──────────┘               │
  │                              │
  └──────────────────────────────┘
```

### FloorRgn

FloorRgn is the desktop minus windows above a given point, used for efficient redrawing.

## Tool Calls

### Initialization

| Call | Number | Description |
|------|--------|-------------|
| WindBootInit | $010E | Boot initialization |
| WindStartUp | $020E | Application startup |
| WindShutDown | $030E | Application shutdown |
| WindVersion | $040E | Get version |
| WindReset | $050E | Reset |
| WindStatus | $060E | Check if active |

### Window Creation/Destruction

| Call | Number | Description |
|------|--------|-------------|
| NewWindow | $090E | Create window from params |
| OpenWindow | $0A0E | Create and show window |
| CloseWindow | $0B0E | Close and dispose |
| DisposeWindow | $0C0E | Dispose without animation |
| NewWindow2 | $610E | Extended creation |

### Window State

| Call | Number | Description |
|------|--------|-------------|
| ShowWindow | $120E | Make visible |
| HideWindow | $130E | Make invisible |
| SelectWindow | $110E | Bring to front |
| BringToFront | $240E | Move to front |
| SendBehind | $220E | Move behind another |
| ShowHide | $230E | Toggle visibility |

### Window Properties

| Call | Number | Description |
|------|--------|-------------|
| SetWTitle | $0F0E | Set title |
| GetWTitle | $100E | Get title |
| SetWRefCon | $260E | Set refcon |
| GetWRefCon | $270E | Get refcon |

### Drawing

| Call | Number | Description |
|------|--------|-------------|
| BeginUpdate | $1E0E | Begin update drawing |
| EndUpdate | $1F0E | End update drawing |
| DrawControls | $350E | Draw all controls |
| RefreshDesktop | $390E | Redraw desktop |

### Regions

| Call | Number | Description |
|------|--------|-------------|
| GetVisHandle | $2E0E | Get visible region |
| GetContentRgn | $2B0E | Get content region |
| GetStructRgn | $2C0E | Get structure region |
| GetUpdateRgn | $2D0E | Get update region |
| SetContentRgn | $2F0E | Set content region |

### Hit Testing

| Call | Number | Description |
|------|--------|-------------|
| FindWindow | $170E | Find window at point |
| FrontWindow | $150E | Get front window |
| GetNextWindow | $160E | Get next in Z-order |

### Moving/Sizing

| Call | Number | Description |
|------|--------|-------------|
| MoveWindow | $190E | Move to position |
| SizeWindow | $1C0E | Change size |
| DragWindow | $1A0E | Interactive drag |
| GrowWindow | $1B0E | Interactive resize |
| ZoomWindow | $1D0E | Toggle zoom state |

### TaskMaster

| Call | Number | Description |
|------|--------|-------------|
| TaskMaster | $360E | High-level event loop |
| TaskMasterDA | $5F0E | DA-aware TaskMaster |
| CompileText | $380E | Compile text template |

### Port Management

| Call | Number | Description |
|------|--------|-------------|
| SetPort | QuickDraw | Set current port |
| GetPort | QuickDraw | Get current port |
| SetOriginMask | $340E | Set origin behavior |
| GetWMgrPort | $200E | Get WM port |

## Startup Sequence

```
WindStartUp(userID):
  1. Initialize zero page
  2. Allocate global data area
  3. Create GrayRgn from screen bounds minus menu bar
  4. Initialize desktop pattern
  5. Set up Window Manager port
  6. Register with Tool Locator
```

## Source Files

| File | Description |
|------|-------------|
| windmgr.asm | Main Window Manager source |
| WindMgrEquates.asm | Equates and structures |
| WDefProc.asm | Window definition procedure |
| WCtlDef.asm | Window control definitions |
| task.asm | TaskMaster implementation |
| NewCalls.asm | Extended API calls |
| WMPatch.asm | Patches |
| wm.loader.asm | Loader segment |

## Version History

| Date | Author | Change |
|------|--------|--------|
| 1986 | Dan Oliver | Original implementation |
| May 11, 1989 | Mensch | Longer window titles |
| Jul 19, 1989 | Mensch | New task mask equates |
| Jun 19, 1992 | Dave Lyons | cantUpdateErr for UpdateWindow |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| Event Manager | Shares zero page, events |
| QuickDraw | Drawing, regions, ports |
| Control Manager | Window controls |
| Menu Manager | Menu bar integration |
| Desk Manager | NDA windows |
| Memory Manager | Handle allocation |

## References

- Apple IIGS ROM (Window Manager, Tool #$0E)
- Apple IIGS Toolbox Reference Volume 1