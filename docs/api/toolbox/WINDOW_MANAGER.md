# Window Manager ($0E) - Complete Technical Reference

## Overview

| Property | Value |
|----------|-------|
| Component | Window Manager |
| Tool Number | $0E |
| Location | Bank $FD, Offset $0000 |
| Address Range | $FD0000 - $FD3FFF |
| Size | 16,384 bytes (16KB) |
| ROM Versions | ROM01, ROM3 |

## Historical Context: The WIMP Revolution

### From Command Lines to Windows

Before graphical user interfaces, users interacted with computers through text commands:

```
The Evolution of User Interfaces
═══════════════════════════════════════════════════════════════════════════

    1970s: Command Line              1984: Macintosh/IIGS Window System
    ┌────────────────────────┐      ┌──────────────────────────────────────┐
    │ A>DIR                  │      │┌──── My Document ─────────────[□]┐   │
    │ A>COPY FILE1 FILE2     │      ││ ┌──── Another Doc ────────[□]┐ │   │
    │ A>DELETE OLDFILE       │      ││ │                            │ │   │
    │ A>TYPE README.TXT      │      ││ │  Users can see and         │ │   │
    │ A>_                    │      ││ │  manipulate multiple       │ │   │
    │                        │      ││ │  documents at once!        │ │   │
    │                        │      ││ │                          ▲ │ │   │
    └────────────────────────┘      ││ └─────────────────────────[█]┘ │   │
                                    │└────────────────────────────────┘   │
    One task at a time.             └──────────────────────────────────────┘
    Remember all commands.
                                     Overlapping windows, visual feedback,
                                     direct manipulation with mouse.
```

### The WIMP Paradigm

The IIGS Window Manager implements the **WIMP** paradigm (Windows, Icons, Menus, Pointer):

```
WIMP Components and Their Managers
═══════════════════════════════════════════════════════════════════════════

    ┌───────────────────────────────────────────────────────────────────┐
    │  WINDOWS          ICONS           MENUS            POINTER        │
    │                                                                   │
    │  ┌─────────┐      ┌───┐          ┌─────────┐      ┌───┐          │
    │  │ Doc 1   │      │ 📄 │          │File Edit│      │ ↖ │          │
    │  │ ─────── │      └───┘          └─────────┘      └───┘          │
    │  │         │    Document            Pull-down       Mouse         │
    │  └─────────┘    Finder              System          Cursor        │
    │                                                                   │
    │  Window         Finder +          Menu Manager    Event Manager   │
    │  Manager        Desktop                           + QuickDraw     │
    │  ($0E)          Manager           ($0F)           ($06 + $04)     │
    └───────────────────────────────────────────────────────────────────┘
```

### Why Overlapping Windows?

The window metaphor borrowed from physical desktops where papers overlap:

```
Physical Desktop Metaphor → Digital Windows
═══════════════════════════════════════════════════════════════════════════

    Real Desk                           Computer Desktop
    ┌─────────────────────────────┐    ┌─────────────────────────────┐
    │  ┌──────┐                   │    │  ┌──────────────┐           │
    │  │Letter│   ┌────────┐      │    │  │ Letter.doc   │ ┌────────┐│
    │  │      │   │Invoice │      │    │  │              │ │Spreadsh││
    │  └──────│   │        │      │    │  │ Dear Sir,    │ │        ││
    │         │   └────────│      │    │  │              │ │  $1234 ││
    │    ┌────│───┐        │      │    │  └──────────────│ │        ││
    │    │Report  │        │      │    │         ┌──────│─┴────────┘│
    │    │        │────────┘      │    │         │Email           │ │
    │    └────────┘               │    │         │                │ │
    └─────────────────────────────┘    │         └────────────────┘ │
                                       └─────────────────────────────┘

    - Shuffle documents (bring to front, send behind)
    - Work on multiple things simultaneously
    - Visual reminder of pending work
```

## Window Architecture

### The Window as a Virtual Document

A window is an abstraction layer between the application's data and the screen:

```
Window Abstraction Architecture
═══════════════════════════════════════════════════════════════════════════

                          Application
                              │
                              │ "Draw at (100, 50)"
                              ▼
    ┌──────────────────────────────────────────────────────────────────┐
    │                      Window Manager                              │
    │  ┌────────────────────────────────────────────────────────────┐ │
    │  │                    Window Record                            │ │
    │  │  ┌─────────────────────────────────────────────────────┐   │ │
    │  │  │ Content Origin: (20, 30)    ← Where content starts   │   │ │
    │  │  │ Scroll Position: (150, 0)   ← How far scrolled       │   │ │
    │  │  │ Visible Region: {...}       ← What's not obscured    │   │ │
    │  │  │ Clip Region: {...}          ← Combined clipping      │   │ │
    │  │  └─────────────────────────────────────────────────────┘   │ │
    │  └────────────────────────────────────────────────────────────┘ │
    │                              │                                   │
    │            Coordinate Transform: (100,50) → (120-150, 80)        │
    │            Clip to visible region                                │
    │                              │                                   │
    └──────────────────────────────│───────────────────────────────────┘
                                   ▼
    ┌──────────────────────────────────────────────────────────────────┐
    │                         QuickDraw                                │
    │                  (Draws to screen buffer)                        │
    └──────────────────────────────────────────────────────────────────┘

    The application draws to a "virtual canvas" that can be larger
    than the window. The Window Manager handles:
    - Scrolling (showing different parts of the virtual canvas)
    - Clipping (only drawing what's visible)
    - Coordinate translation (from content to screen coordinates)
```

### Window Anatomy

```
Anatomy of a Standard Document Window (Frame Type $02)
═══════════════════════════════════════════════════════════════════════════

    ┌─[□]──────────────── Document Title ────────────────────[□][□]─┐
    │  │                                                      │  │  │
    │Close                                                  Zoom │  │
    │Box                                                    Box  │  │
    │                                                            │  │
    │    ┌─────────────────────────────────────────────────┐    │  │
    │    │                                                 │    │  │
    │    │              Content Area                       │    │  │
    │    │                                                 │    │  │
    │    │   (Application draws here)                      │    │  │
    │    │                                                 │    │  │
    │    │                                                 │    │▲ │
    │    │                                                 │    │█ │
    │    │                                                 │    │█ │Vertical
    │    │                                                 │    │░ │Scroll
    │    │                                                 │    │░ │Bar
    │    │                                                 │    │░ │
    │    │                                                 │    │▼ │
    │    └─────────────────────────────────────────────────┘    │  │
    │    ◄░░░░░░░█████████████░░░░░░░░░░░░░░░░░░░░░░░░░░░░►├───┤  │
    │    Horizontal Scroll Bar                              Grow │  │
    │                                                       Box  │  │
    └───────────────────────────────────────────────────────────[▓]┘

    Window Parts (returned by FindWindow / PointToWPart):
    ─────────────────────────────────────────────────────────────────
    wInDesk      ($00)  - Desktop (outside all windows)
    wInMenuBar   ($01)  - Menu bar area
    wInContent   ($02)  - Content area (application's drawing area)
    wInDrag      ($03)  - Title bar (draggable)
    wInGrow      ($04)  - Grow box (resize corner)
    wInGoAway    ($05)  - Close box
    wInZoom      ($06)  - Zoom box
    wInInfo      ($07)  - Info bar (optional)
    wInFrame     ($08)  - Frame (border, scroll bars)
```

### Window Record Structure

```
Window Record (WindRec) - Complete Layout
═══════════════════════════════════════════════════════════════════════════

    Offset  Size  Field           Description
    ──────────────────────────────────────────────────────────────────────
    $00     4     wNext           → Next window in linked list
    $04     4     wPort           → Window's GrafPort
    $08     4     wDefProc        → Window definition procedure
    $0C     4     wRefCon         → Application reference constant
    $10     4     wContDraw       → Content draw callback
    $14     4     wInfoDraw       → Info bar draw callback
    $18     2     wFrame          Frame type (see below)
    $1A     2     wInfoHeight     Info bar height in pixels
    $1C     4     wDataH          Content data width
    $20     4     wDataV          Content data height
    $24     4     wScrollH        Horizontal scroll position
    $28     4     wScrollV        Vertical scroll position
    $2C     4     wMaxGrowH       Maximum width
    $30     4     wMaxGrowV       Maximum height
    $34     4     wScrollAmtH     Horizontal scroll increment
    $38     4     wScrollAmtV     Vertical scroll increment
    $3C     4     wPageAmtH       Horizontal page scroll
    $40     4     wPageAmtV       Vertical page scroll
    $44     8     wInfoRect       Info bar rectangle
    $4C     8     wContentRect    Content rectangle
    $54     8     wStructRect     Structure (outer) rectangle
    $5C     4     wControls       → Control list head
    $60     2     wKind           Window kind (for DA vs app)
    $62     2     wVisible        Visibility flag
    $64     4     wTitle          → Title string (Pascal string)
    $68     16    wZoomRect       Zoomed/unzoomed rectangles
    $78     ...   (GrafPort data follows)

    Memory Layout Diagram:
    ┌────────────────────────────────────────────────────────────────────┐
    │ $00: wNext              $04: wPort              $08: wDefProc      │
    │ ┌──────────────────┐   ┌──────────────────┐   ┌──────────────────┐│
    │ │→ Next Window     │   │→ GrafPort        │   │→ WDEF Proc       ││
    │ └──────────────────┘   └──────────────────┘   └──────────────────┘│
    │                                                                    │
    │ $18: wFrame     $1C: wDataH/V          $24: wScrollH/V            │
    │ ┌───────────┐   ┌──────────────────┐   ┌──────────────────────┐   │
    │ │ Type=$02  │   │ 5000 │ 3000     │   │  150 │   0           │   │
    │ │(Document) │   │ Virtual canvas   │   │ Current scroll pos   │   │
    │ └───────────┘   └──────────────────┘   └──────────────────────┘   │
    └────────────────────────────────────────────────────────────────────┘
```

### Window List and Z-Order

```
Window List (Z-Order) Management
═══════════════════════════════════════════════════════════════════════════

    The Window Manager maintains a linked list of windows.
    Order in list = visual stacking order (front to back).

    GetFirstWindow() returns:
         │
         ▼
    ┌─────────┐     ┌─────────┐     ┌─────────┐     ┌─────────┐
    │Window A │────►│Window B │────►│Window C │────►│Window D │──► NULL
    │(Front)  │     │         │     │         │     │(Back)   │
    │wNext ───┼─────►wNext ───┼─────►wNext ───┼─────►wNext=0  │
    └─────────┘     └─────────┘     └─────────┘     └─────────┘

    Visual Result (bird's eye view of screen):
    ┌────────────────────────────────────────────────────────────┐
    │                                                            │
    │   ┌─────────────┐                                          │
    │   │  Window D   │ (Back - drawn first, may be obscured)    │
    │   │  ┌──────────│──────────┐                               │
    │   │  │ Window C │          │                               │
    │   │  │  ┌───────│──────────│───┐                           │
    │   └──│──│Window │B         │   │                           │
    │      │  │  ┌────│──────────│───│────┐                      │
    │      │  │  │Wind│ow A      │   │    │                      │
    │      │  └──│────┘          │   │    │ (Front - drawn last) │
    │      └─────│───────────────┘   │    │                      │
    │            └───────────────────┘    │                      │
    │                                     │                      │
    └─────────────────────────────────────│──────────────────────┘
                                          │
                                          └ Active window (highlighted)

    BringToFront(C):  D → B → A → C  (C moves to front of list)
    SendBehind(A,D):  B → D → A → C  (A inserted after D)
```

## TaskMaster: The Event Loop Engine

### Why TaskMaster Exists

Applications need to respond to many different events. Without TaskMaster, applications
would need hundreds of lines of boilerplate code:

```
Manual Event Loop (Tedious!)        vs.    TaskMaster (Simple!)
════════════════════════════════════      ═══════════════════════════════

@loop:                                    @loop:
    _GetNextEvent                             PushWord #$FFFF
    BCS @gotEvent                             PushLong #TaskRec
    BRA @loop                                 _TaskMaster
                                              PLA
@gotEvent:                                    CMP #wInContent
    ; Check event type                        BEQ @handleContent
    LDA eventType                             CMP #inKey
    CMP #mouseDown                            BEQ @handleKey
    BEQ @checkMouse                           ; etc...
    CMP #keyDown                              BRA @loop
    BEQ @handleKey
    ; ... 20 more event types ...         TaskMaster handles:
                                          - FindWindow automatically
@checkMouse:                              - DragWindow automatically
    ; Find what was clicked               - GrowWindow automatically
    PushLong #eventWhere                  - Scroll bars automatically
    _FindWindow                           - Close box tracking
    PLA                                   - Zoom box tracking
    CMP #wInContent                       - Update events
    BEQ @content                          - Menu selection
    CMP #wInDrag                          - Desk accessories
    BEQ @drag                             - And more!
    CMP #wInGrow
    BEQ @grow
    ; ... handle every case ...

    50+ lines of boilerplate             5 lines of code!
```

### TaskMaster Task Codes

```
TaskMaster Return Codes
═══════════════════════════════════════════════════════════════════════════

    TaskMaster calls your application's event loop with a task code
    indicating what needs to be handled:

    Code     Name           When Returned
    ──────────────────────────────────────────────────────────────────────
    $0000    inNull         No event (idle time)
    $0001    inKey          Key press in your window
    $0002    inBtnDwn       Button down (rare - usually processed)
    $0003    inBtnUp        Button released
    $0004    inUpdate       Window needs redrawing
    $0005    inDisk         Disk inserted
    $0006    inNetwork      Network event
    $0007    inDevice       Device event

    Mouse in Window Parts (already processed):
    ──────────────────────────────────────────────────────────────────────
    $0020    inMenuBar      Menu selected → Menu ID in taskData
    $0021    inContent      Click in your content area
    $0022    inDrag         Window was dragged (handled)
    $0023    inGrow         Window was resized (handled)
    $0024    inGoAway       Close box clicked (you close window)
    $0025    inZoom         Zoom box clicked (handled)
    $0026    inInfo         Click in info bar
    $0027    inSpecial      Special region click
    $0028    inDeskTop      Desktop background clicked
    $0029    inSysWindow    DA window clicked (handled)
    $002A    inControl      Control activated → control handle in taskData

    TaskRecord Structure:
    ┌────────────────────────────────────────────────────────────────────┐
    │ $00: wmTaskMask (4)     Which events to process                   │
    │ $04: wmLastClick (4)    Tick of last click (double-click detect)  │
    │ $08: wmClickCount (2)   Number of rapid clicks                    │
    │ $0A: wmTaskData (4)     Event-specific data (menu ID, control)    │
    │ $0E: wmTaskData2 (4)    Additional data                           │
    │ $12: wmTaskData3 (4)    Additional data                           │
    │ $16: wmTaskData4 (4)    Additional data                           │
    │ $1A: wmLastClickPt (4)  Location of last click                    │
    │ $1E: wmEvent (16)       The actual Event record                   │
    └────────────────────────────────────────────────────────────────────┘
```

## Function Reference

### Initialization Functions

#### WindStartup ($020E)

```
WindStartup - Start Window Manager
═══════════════════════════════════════════════════════════════════════════

Call Number: $020E
Category:    Initialization

Purpose:
    Initializes the Window Manager. Creates the desktop GrafPort,
    initializes the window list, and prepares for window operations.

Prerequisites:
    - Tool Locator must be started
    - Memory Manager must be started
    - QuickDraw must be started (for drawing)
    - Event Manager must be started (for input)

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │   User ID       │ ◄─ SP
    └─────────────────┘

Parameters:
    User ID (2 bytes) - Memory Manager user ID for allocations

Returns:
    Accumulator contains error code (0 = success)

Errors:
    $0E01 - Invalid parameter
    $0E03 - Already started

Example:
    ; Typical startup sequence
    PushWord  myUserID
    _MMStartup                   ; Memory first

    PushWord  myUserID
    PushWord  #320               ; Screen width
    PushWord  #200               ; Screen height
    _QDStartup                   ; QuickDraw second

    PushWord  myUserID
    _EMStartup                   ; Event Manager

    PushWord  myUserID
    _WindStartup                 ; Window Manager last
    BCS   errorHandler
```

### Window Creation Functions

#### NewWindow ($090E)

```
NewWindow - Create a New Window
═══════════════════════════════════════════════════════════════════════════

Call Number: $090E
Category:    Creation

Purpose:
    Creates a new window with the specified attributes. The window is
    created invisible; call ShowWindow to display it.

Stack Frame:
    Before:                              After:
    ┌─────────────────────────────┐     ┌─────────────────────────────┐
    │      Return Address         │     │      Return Address         │
    ├─────────────────────────────┤     ├─────────────────────────────┤
    │      Space (4 bytes)        │     │   Window Pointer (4)        │ ◄─SP
    ├─────────────────────────────┤     └─────────────────────────────┘
    │      Title Pointer (4)      │
    ├─────────────────────────────┤
    │      RefCon (4)             │
    ├─────────────────────────────┤
    │      ContentDraw (4)        │
    ├─────────────────────────────┤
    │      InfoDraw (4)           │
    ├─────────────────────────────┤
    │      Frame Type (2)         │
    ├─────────────────────────────┤
    │      Top (2)                │
    ├─────────────────────────────┤
    │      Left (2)               │
    ├─────────────────────────────┤
    │      Bottom (2)             │
    ├─────────────────────────────┤
    │      Right (2)              │ ◄─ SP
    └─────────────────────────────┘

Parameters:
    Right (2)       - Right edge of content area
    Bottom (2)      - Bottom edge of content area
    Left (2)        - Left edge of content area
    Top (2)         - Top edge of content area
    Frame (2)       - Window frame type (see below)
    InfoDraw (4)    - Info bar draw callback (or NULL)
    ContentDraw (4) - Content draw callback (or NULL)
    RefCon (4)      - Application reference value
    Title (4)       - Pointer to Pascal string title

Returns:
    Window Pointer (4) - Handle to new window, or NULL on error

Frame Types:
    $00 - Plain (no frame, content only)
    $01 - Alert (close box only, no resize)
    $02 - Document (full controls: close, zoom, grow, scroll)
    $03 - Desk Accessory (limited controls)
    $04 - Modal Dialog (no controls)
    $05 - Modeless Dialog (close box only)

Content Draw Callback:
    Called when window content needs redrawing.
    On entry: A = window pointer, GrafPort set to window
    Must preserve all registers except A, X, Y
```

#### NewWindow2 ($5A0E)

```
NewWindow2 - Create Window with Extended Options
═══════════════════════════════════════════════════════════════════════════

Call Number: $5A0E
Category:    Creation

Purpose:
    Creates a window using a parameter block for more control,
    including custom WDEF and origin settings.

Stack Frame:
    Before:                              After:
    ┌─────────────────────────────┐     ┌─────────────────────────────┐
    │      Return Address         │     │      Return Address         │
    ├─────────────────────────────┤     ├─────────────────────────────┤
    │      Space (4 bytes)        │     │   Window Pointer (4)        │ ◄─SP
    ├─────────────────────────────┤     └─────────────────────────────┘
    │    Title Pointer (4)        │
    ├─────────────────────────────┤
    │      RefCon (4)             │
    ├─────────────────────────────┤
    │    ParamList Ptr (4)        │
    ├─────────────────────────────┤
    │    ResourceID (2)           │ ◄─ SP
    └─────────────────────────────┘

Parameters:
    ResourceID (2)  - Resource ID if loading from resource (0 = use params)
    ParamList (4)   - Pointer to extended parameter block
    RefCon (4)      - Application reference value
    Title (4)       - Pointer to title string

Parameter Block Structure:
    Offset  Size  Field
    ──────────────────────────────────────────────────
    $00     2     paramLength    Total size of block
    $02     2     wFrameBits     Frame type and options
    $04     4     wTitle         Title pointer
    $08     4     wRefCon        Reference constant
    $0C     8     wZoom          Zoom rectangle
    $14     4     wColor         Color table pointer
    $18     2     wYOrigin       Content Y origin
    $1A     2     wXOrigin       Content X origin
    $1C     4     wDataH         Data width
    $20     4     wDataV         Data height
    $24     4     wMaxH          Max width
    $28     4     wMaxV          Max height
    $2C     4     wScrollVer     Vertical scroll amount
    $30     4     wScrollHor     Horizontal scroll amount
    $34     4     wPageVer       Vertical page amount
    $38     4     wPageHor       Horizontal page amount
    $3C     4     wInfoRefCon    Info bar refcon
    $40     2     wInfoHeight    Info bar height
    $42     4     wFrameDefProc  Custom WDEF pointer
    $46     4     wInfoDefProc   Info bar WDEF
    $4A     4     wContDefProc   Content draw proc
    $4E     8     wPosition      Bounds rectangle
    $56     4     wPlane         Z-order position
    $5A     4     wStorage       Pre-allocated storage
```

### Window Selection Functions

#### SelectWindow ($1A0E)

```
SelectWindow - Select and Activate Window
═══════════════════════════════════════════════════════════════════════════

Call Number: $1A0E
Category:    Selection

Purpose:
    Brings the specified window to the front and activates it.
    Deactivates the previously active window.

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │  WindowPtr (hi) │
    ├─────────────────┤
    │  WindowPtr (lo) │ ◄─ SP
    └─────────────────┘

Side Effects:
    - Window moves to front of window list
    - Previous front window receives deactivate event
    - New front window receives activate event
    - Window frame redrawn (highlighted)

Example:
    PushLong  myWindowPtr
    _SelectWindow
```

#### FindWindow ($150E)

```
FindWindow - Find Window at Point
═══════════════════════════════════════════════════════════════════════════

Call Number: $150E
Category:    Query

Purpose:
    Determines which window (if any) contains the specified point,
    and which part of the window was hit.

Stack Frame:
    Before:                              After:
    ┌─────────────────────────────┐     ┌─────────────────────────────┐
    │      Return Address         │     │      Return Address         │
    ├─────────────────────────────┤     ├─────────────────────────────┤
    │    Space (4 - ptr)          │     │    Window Pointer (4)       │
    ├─────────────────────────────┤     ├─────────────────────────────┤
    │    Space (2 - part)         │     │    Window Part (2)          │ ◄─SP
    ├─────────────────────────────┤     └─────────────────────────────┘
    │    Point Y (2)              │
    ├─────────────────────────────┤
    │    Point X (2)              │ ◄─ SP
    └─────────────────────────────┘

Parameters:
    Point X (2) - X coordinate to test (global)
    Point Y (2) - Y coordinate to test (global)

Returns:
    Window Part (2) - Which part was hit (see window anatomy)
    Window Ptr (4)  - Window containing point (NULL if desktop)

Window Parts:
    $00 wInDesk     - Desktop (no window)
    $01 wInMenuBar  - Menu bar
    $02 wInContent  - Content area
    $03 wInDrag     - Title bar
    $04 wInGrow     - Grow box
    $05 wInGoAway   - Close box
    $06 wInZoom     - Zoom box
    $07 wInInfo     - Info bar
    $08 wInFrame    - Window frame
```

### Window Display Functions

#### ShowWindow ($1E0E)

```
ShowWindow - Make Window Visible
═══════════════════════════════════════════════════════════════════════════

Call Number: $1E0E
Category:    Display

Purpose:
    Makes the window visible on screen. The window's content draw
    callback will be called to draw the initial content.

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │  WindowPtr (hi) │
    ├─────────────────┤
    │  WindowPtr (lo) │ ◄─ SP
    └─────────────────┘

Side Effects:
    - wVisible flag set to true
    - Window added to visible region calculations
    - Content draw callback invoked
    - Windows behind may receive update events
```

#### HideWindow ($1F0E)

```
HideWindow - Make Window Invisible
═══════════════════════════════════════════════════════════════════════════

Call Number: $1F0E
Category:    Display

Purpose:
    Hides the window from view without destroying it.
    The window remains in memory and can be shown again.

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │  WindowPtr (hi) │
    ├─────────────────┤
    │  WindowPtr (lo) │ ◄─ SP
    └─────────────────┘

Side Effects:
    - wVisible flag cleared
    - Desktop and other windows may receive update events
    - Window no longer receives mouse events
```

### Content and Update Functions

#### BeginUpdate ($300E)

```
BeginUpdate - Begin Window Update
═══════════════════════════════════════════════════════════════════════════

Call Number: $300E
Category:    Update

Purpose:
    Prepares a window for updating by setting its visible region to
    match its update region. Call before redrawing window content.

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │  WindowPtr (hi) │
    ├─────────────────┤
    │  WindowPtr (lo) │ ◄─ SP
    └─────────────────┘

Side Effects:
    - Sets clipRgn to intersection of visRgn and updateRgn
    - Enables drawing only in areas that need updating

Usage Pattern:
    ; Handle inUpdate task code
    PushLong  theWindow
    _BeginUpdate

    ; Draw your content (only damaged areas will actually draw)
    JSL   DrawContent

    PushLong  theWindow
    _EndUpdate
```

#### EndUpdate ($310E)

```
EndUpdate - End Window Update
═══════════════════════════════════════════════════════════════════════════

Call Number: $310E
Category:    Update

Purpose:
    Completes a window update by clearing the update region and
    restoring the normal visible region.

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │  WindowPtr (hi) │
    ├─────────────────┤
    │  WindowPtr (lo) │ ◄─ SP
    └─────────────────┘

Side Effects:
    - Clears updateRgn (marks window as fully drawn)
    - Restores visRgn to normal
```

#### StartDrawing ($2A0E) / EndDrawing ($2B0E)

```
StartDrawing / EndDrawing - Content Drawing Brackets
═══════════════════════════════════════════════════════════════════════════

Call Numbers: $2A0E (Start), $2B0E (End)
Category:     Drawing

Purpose:
    Prepares for and completes drawing in a window's content area.
    Sets up the GrafPort with proper origin and clipping.

Usage:
    PushLong  myWindow
    _StartDrawing

    ; Draw your content
    ; Coordinates are relative to content area, (0,0) = top-left
    PushWord  #100            ; X
    PushWord  #50             ; Y
    _MoveTo
    PushLong  #myString
    _DrawString

    PushLong  myWindow
    _EndDrawing

Note:
    StartDrawing automatically accounts for scroll position,
    so you draw in "document coordinates" not screen coordinates.
```

### TaskMaster

#### TaskMaster ($220E)

```
TaskMaster - Main Event Loop Handler
═══════════════════════════════════════════════════════════════════════════

Call Number: $220E
Category:    Events

Purpose:
    The main event dispatch loop. Handles most window operations
    automatically and returns task codes for application-specific events.

Stack Frame:
    Before:                              After:
    ┌─────────────────────────────┐     ┌─────────────────────────────┐
    │      Return Address         │     │      Return Address         │
    ├─────────────────────────────┤     ├─────────────────────────────┤
    │      Space (2)              │     │    Task Code (2)            │ ◄─SP
    ├─────────────────────────────┤     └─────────────────────────────┘
    │    TaskRecord Ptr (4)       │
    ├─────────────────────────────┤
    │    TaskMask (2)             │ ◄─ SP
    └─────────────────────────────┘

Parameters:
    TaskMask (2)       - Which events to process (usually $FFFF = all)
    TaskRecord Ptr (4) - Pointer to task record for results

Returns:
    Task Code (2) - What action is needed (see TaskMaster Task Codes)
    TaskRecord updated with event details

TaskMask Bits:
    Bit 0  - Process mouse events
    Bit 1  - Process keyboard events
    Bit 2  - Process update events
    Bit 3  - Process activate events
    Bit 4  - Process disk events
    Bit 5  - Process network events
    Bit 6  - Process device events
    Bit 13 - Enable desk accessories
    Bit 14 - Enable menu handling
    Bit 15 - Enable cursor tracking
```

## Error Codes

```
Window Manager Error Codes
═══════════════════════════════════════════════════════════════════════════

    Code    Name              Description
    ──────────────────────────────────────────────────────────────────────
    $0000   wmNoError         No error
    $0E01   wmParamErr        Invalid parameter
    $0E02   wmPortErr         Invalid GrafPort
    $0E03   wmNotStarted      Window Manager not started
    $0E04   wmNoWindow        Window not found
    $0E05   wmNoRoomForWind   Cannot allocate window
    $0E06   wmBadTemplate     Invalid window template
    $0E07   wmBadRecSize      Invalid record size
    $0E08   wmBadWDefProc     Invalid window definition procedure
```

## Usage Examples

### Example 1: Simple Document Window

```asm
;═══════════════════════════════════════════════════════════════════════════
; Create and display a document window
;═══════════════════════════════════════════════════════════════════════════

CreateDocWindow ENTRY
                ; Create the window
                PushLong #0             ; Space for result
                PushLong #WindowTitle   ; Title
                PushLong #0             ; RefCon
                PushLong #DrawMyContent ; Content draw callback
                PushLong #0             ; No info bar
                PushWord #$00A2         ; Document with scroll bars
                PushWord #30            ; Top
                PushWord #20            ; Left
                PushWord #180           ; Bottom
                PushWord #300           ; Right
                _NewWindow
                PullLong myWindowPtr
                BCS   @error

                ; Set the data size (virtual canvas)
                PushLong myWindowPtr
                PushWord #0             ; DataH high
                PushWord #1000          ; DataH low (1000 pixels wide)
                PushWord #0             ; DataV high
                PushWord #2000          ; DataV low (2000 pixels tall)
                _SetDataSize

                ; Show the window
                PushLong myWindowPtr
                _ShowWindow

                ; Select it (bring to front)
                PushLong myWindowPtr
                _SelectWindow

                CLC
                RTL

@error          SEC
                RTL

;───────────────────────────────────────────────────────────────────────────
; Content draw callback
; Called whenever window content needs redrawing
;───────────────────────────────────────────────────────────────────────────
DrawMyContent
                ; A = window pointer on entry
                ; Draw whatever your document contains
                ; Coordinates are document-relative (scroll-adjusted)

                PushWord #0             ; X
                PushWord #0             ; Y
                _MoveTo

                PushLong #HelloString
                _DrawString

                ; Draw more content...

                RTL

WindowTitle     DC.B  12, "My Document", 0
HelloString     DC.B  12, "Hello World"
```

### Example 2: TaskMaster Event Loop

```asm
;═══════════════════════════════════════════════════════════════════════════
; Main event loop using TaskMaster
;═══════════════════════════════════════════════════════════════════════════

EventLoop       ENTRY
@loop:
                PushWord #0             ; Space for task code
                PushLong #MyTaskRec     ; Task record
                PushWord #$FFFF         ; All events
                _TaskMaster
                PLA                     ; Get task code

                CMP   #inNull
                BEQ   @loop             ; No event, continue

                CMP   #inUpdate
                BEQ   @doUpdate

                CMP   #inContent
                BEQ   @doContent

                CMP   #inGoAway
                BEQ   @doClose

                CMP   #inMenuBar
                BEQ   @doMenu

                CMP   #inKey
                BEQ   @doKey

                BRA   @loop             ; Unhandled event

@doUpdate:
                ; Window needs redrawing
                LDA   MyTaskRec+wmEvent+evMessage
                STA   theWindow
                LDA   MyTaskRec+wmEvent+evMessage+2
                STA   theWindow+2

                PushLong theWindow
                _BeginUpdate

                ; Your drawing code here
                JSL   DrawContent

                PushLong theWindow
                _EndUpdate
                BRA   @loop

@doContent:
                ; User clicked in content area
                ; Handle the click...
                BRA   @loop

@doClose:
                ; Close box clicked - close the window
                LDA   MyTaskRec+wmEvent+evMessage
                STA   theWindow
                LDA   MyTaskRec+wmEvent+evMessage+2
                STA   theWindow+2

                PushLong theWindow
                _CloseWindow
                BRA   @checkQuit

@doMenu:
                ; Menu selection - get menu/item ID from TaskData
                LDA   MyTaskRec+wmTaskData
                AND   #$FFFF            ; Menu ID
                ; Handle menu selection...
                BRA   @loop

@doKey:
                ; Key press
                LDA   MyTaskRec+wmEvent+evMessage
                ; Handle keystroke...
                BRA   @loop

@checkQuit:
                ; Check if all windows closed
                PushLong #0             ; Space
                _FrontWindow
                PullLong temp
                ORA   temp+2
                BNE   @loop             ; Still have windows

                ; All done
                RTL
```

### Example 3: Scrolling Content

```asm
;═══════════════════════════════════════════════════════════════════════════
; Set up a window for scrolling
;═══════════════════════════════════════════════════════════════════════════

SetupScrolling  ENTRY
                ; Set the virtual document size
                PushLong myWindow
                PushWord #0             ; High word
                PushWord #2000          ; Document is 2000 pixels wide
                PushWord #0
                PushWord #5000          ; Document is 5000 pixels tall
                _SetDataSize

                ; Set scroll increment (arrow clicks)
                PushLong myWindow
                PushWord #0
                PushWord #16            ; Scroll 16 pixels per arrow click
                PushWord #0
                PushWord #16
                _SetScroll

                ; Set page amount (page up/down)
                PushLong myWindow
                PushWord #0
                PushWord #200           ; Scroll 200 pixels per page
                PushWord #0
                PushWord #200
                _SetPage

                ; Set maximum size for grow box
                PushLong myWindow
                PushWord #0
                PushWord #500           ; Max 500 pixels wide
                PushWord #0
                PushWord #400           ; Max 400 pixels tall
                _SetMaxGrow

                ; The Window Manager now handles all scrolling automatically!
                ; - Scroll bar thumbs reflect current position
                - Arrow clicks scroll by SetScroll amount
                ; - Page clicks scroll by SetPage amount
                ; - Dragging thumb scrolls to position
                ; - Content draw callback called after scrolling

                RTL
```

## Cross-References

### Dependencies

```
Window Manager Dependency Tree
═══════════════════════════════════════════════════════════════════════════

    ┌──────────────────────────────────────────────────────────────────┐
    │                       Window Manager ($0E)                        │
    └───────────────────────────────┬──────────────────────────────────┘
                                    │
                    ┌───────────────┼───────────────┐
                    ▼               ▼               ▼
            ┌───────────┐   ┌───────────┐   ┌───────────┐
            │ QuickDraw │   │  Event    │   │  Memory   │
            │   ($04)   │   │  Manager  │   │  Manager  │
            │  Drawing  │   │   ($06)   │   │   ($02)   │
            └───────────┘   │   Input   │   │ Allocation│
                            └───────────┘   └───────────┘
                                    │
                            ┌───────┴───────┐
                            ▼               ▼
                    ┌───────────┐   ┌───────────┐
                    │    ADB    │   │  Scheduler│
                    │  Manager  │   │   ($07)   │
                    │   ($09)   │   └───────────┘
                    └───────────┘

    Managers that depend on Window Manager:
    - Control Manager ($10) - window controls
    - Menu Manager ($0F) - menu bar integration
    - Dialog Manager ($15) - dialog windows
    - Desk Manager ($05) - desk accessories
```

---
*Documentation Version: 2.0*
