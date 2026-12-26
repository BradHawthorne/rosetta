# Control Manager ($10) - Complete Technical Reference

## Overview

| Property | Value |
|----------|-------|
| Component | Control Manager |
| Tool Number | $10 |
| Location | Bank $FD, Offset $7000 |
| Address Range | $FD7000 - $FDAFFF |
| Size | 16,384 bytes (16KB) |
| ROM Versions | ROM01, ROM3 |
## Historical Context: Direct Manipulation UI

### From Commands to Controls

The GUI revolution introduced **direct manipulation** - users interact with visual
objects that respond to their actions:

```
The Evolution of User Interaction
═══════════════════════════════════════════════════════════════════════════

    Command Line Era                     Direct Manipulation Era
    ──────────────────────────────       ──────────────────────────────────
    > SET VOLUME=75                      ┌────────────────────────────────┐
    > OK                                 │ Volume: ▓▓▓▓▓▓░░░░ [75%]       │
                                         │          ◄──●──────────►       │
    "What was the command?"              │            ↑                   │
    "Did it work?"                       │       Drag slider              │
    "What's the current setting?"        │                                │
                                         │  [✓] Mute    ( ) Stereo        │
                                         │                                │
                                         │     [ Apply ]  [ Cancel ]      │
                                         └────────────────────────────────┘

    - Type a command                     - See current state visually
    - Hope you remember syntax           - Drag to adjust
    - No feedback until done             - Immediate visual feedback
                                         - Buttons confirm actions
```

### Why "Controls"?

The term "control" comes from physical control panels - buttons, switches, sliders,
and dials that let users interact with machines:

```
Physical Controls → Digital Controls
═══════════════════════════════════════════════════════════════════════════

    Stereo System                        Apple IIGS Application
    ┌─────────────────────────┐         ┌─────────────────────────────────┐
    │                         │         │                                 │
    │  [POWER]  [TAPE] [CD]   │         │  [ New ] [ Open ] [ Save ]      │
    │                         │         │  ← Push Buttons                 │
    │    ◯ FM    ◯ AM         │         │                                 │
    │    ← Radio Buttons      │         │  ◯ Draft    ◯ Normal   ◯ Best  │
    │                         │         │  ← Radio Buttons                │
    │  ┌─┐ BASS  ┌─┐ TREBLE   │         │                                 │
    │  │█│       │ │          │         │  [✓] Spell check                │
    │  │█│       │ │          │         │  [✓] Auto-save                  │
    │  │█│       │█│          │         │  ← Checkboxes                   │
    │  │█│       │█│          │         │                                 │
    │  │█│       │█│          │         │  ◄░░░░░░░░░░░█░░░░░░░░░░░►      │
    │  └─┘       └─┘          │         │  ← Scroll Bar / Slider          │
    └─────────────────────────┘         └─────────────────────────────────┘

    Users already know how to use these physical metaphors!
```

### Control Definition Procedures (DefProcs)

Apple's elegant solution for extensible controls - each control type has a
"definition procedure" that handles drawing and tracking:

```
Control DefProc Architecture
═══════════════════════════════════════════════════════════════════════════

    When Control Manager needs to draw or track a button:

    1. Look up control's defProc
    2. Call defProc with message:
       - Draw yourself
       - Hit test this point
       - Track mouse
       - Calculate size

    ┌─────────────────────────────────────────────────────────────────────┐
    │                     Control Manager                                  │
    │                                                                      │
    │    ┌─────────────────────────────────────────────────────────────┐  │
    │    │            defProc Dispatch Table                           │  │
    │    │                                                             │  │
    │    │    $80000000 → Simple Button DefProc                        │  │
    │    │    $81000000 → Checkbox DefProc                             │  │
    │    │    $82000000 → Radio Button DefProc                         │  │
    │    │    $83000000 → Scroll Bar DefProc                           │  │
    │    │    $84000000 → Grow Box DefProc                             │  │
    │    │    $85000000 → Static Text DefProc                          │  │
    │    │    $86000000 → Edit Text DefProc (→ LineEdit)               │  │
    │    │    $87000000 → Icon DefProc                                 │  │
    │    │    $88000000 → Picture DefProc                              │  │
    │    │    Custom    → Application-defined DefProc                  │  │
    │    └─────────────────────────────────────────────────────────────┘  │
    └─────────────────────────────────────────────────────────────────────┘

    This architecture allows:
    - Consistent control behavior
    - Custom controls using same framework
    - Easy addition of new control types
```

## Control Architecture

### Control Hierarchy

```
Control Ownership and Linking
═══════════════════════════════════════════════════════════════════════════

    Window Record
    ┌────────────────────────────────────────────────────────────────────┐
    │ wControls ─────────────────────────────────────────────────────────┼───┐
    └────────────────────────────────────────────────────────────────────┘   │
                                                                              │
                                                                              ▼
    ┌─────────────────┐     ┌─────────────────┐     ┌─────────────────┐
    │ Control #1      │     │ Control #2      │     │ Control #3      │
    │ (OK Button)     │────►│ (Cancel Button) │────►│ (Scroll Bar)    │──► NULL
    ├─────────────────┤     ├─────────────────┤     ├─────────────────┤
    │ ctlNext ────────┼─────│ ctlNext ────────┼─────│ ctlNext = NULL  │
    │ ctlOwner ───────┼───► │ ctlOwner ───────┼───► │ ctlOwner ───────┼───►
    │ ctlRect         │     │ ctlRect         │     │ ctlRect         │
    │ ctlProc ────────┼──┐  │ ctlProc ────────┼──┐  │ ctlProc ────────┼──┐
    │ ctlValue = 0    │  │  │ ctlValue = 0    │  │  │ ctlValue = 42   │  │
    └─────────────────┘  │  └─────────────────┘  │  └─────────────────┘  │
                         │                       │                       │
                         ▼                       ▼                       ▼
                    Button DefProc          Button DefProc         ScrollBar DefProc

    Controls in a window form a linked list.
    The Control Manager traverses this list for:
    - Drawing all controls (DrawControls)
    - Finding clicked control (FindControl)
    - Disposing all controls (KillControls)
```

### Control Record Structure

```
Control Record (CtlRec) - Complete Layout
═══════════════════════════════════════════════════════════════════════════

    Offset  Size  Field           Description
    ──────────────────────────────────────────────────────────────────────
    $00     4     ctlNext         → Next control in window's list
    $04     4     ctlOwner        → Window that owns this control
    $08     8     ctlRect         Control's bounding rectangle (4 words)
    $10     1     ctlFlag         Control flags (visible, enabled, etc.)
    $11     1     ctlHilite       Hilite state (0-255)
    $12     2     ctlValue        Current value (for scrollbars, etc.)
    $14     4     ctlProc         → Definition procedure
    $18     4     ctlAction       → Action procedure (callback)
    $1C     4     ctlData         → Control-specific data
    $20     4     ctlRefCon       Application reference constant
    $24     4     ctlColor        → Custom color table
    $28     var   ctlTitle        Title string (Pascal string)

    Memory Layout Diagram:
    ┌────────────────────────────────────────────────────────────────────┐
    │ $00: ctlNext                      $04: ctlOwner                    │
    │ ┌──────────────────────────┐     ┌──────────────────────────┐     │
    │ │ → Next control or NULL   │     │ → Owner window           │     │
    │ └──────────────────────────┘     └──────────────────────────┘     │
    │                                                                    │
    │ $08: ctlRect (8 bytes)                                             │
    │ ┌────────────────────────────────────────────────────────────┐    │
    │ │  top (2)  │  left (2)  │  bottom (2)  │  right (2)         │    │
    │ │    10     │     50     │      25      │     120            │    │
    │ └────────────────────────────────────────────────────────────┘    │
    │                                                                    │
    │ $10: ctlFlag       $11: ctlHilite      $12: ctlValue              │
    │ ┌──────────────┐  ┌──────────────┐    ┌──────────────────────┐   │
    │ │ %00000100    │  │     0        │    │        42            │   │
    │ │ (visible)    │  │  (normal)    │    │  (scroll position)   │   │
    │ └──────────────┘  └──────────────┘    └──────────────────────┘   │
    │                                                                    │
    │ $14: ctlProc                          $18: ctlAction              │
    │ ┌──────────────────────────┐         ┌──────────────────────┐    │
    │ │ $83000000 (scroll bar)   │         │ → Action callback    │    │
    │ └──────────────────────────┘         └──────────────────────┘    │
    └────────────────────────────────────────────────────────────────────┘
```

### Control Flags

```
Control Flags Bit Layout
═══════════════════════════════════════════════════════════════════════════

    ctlFlag ($10) - Primary flags:
    ┌───┬───┬───┬───┬───┬───┬───┬───┐
    │ 7 │ 6 │ 5 │ 4 │ 3 │ 2 │ 1 │ 0 │
    └───┴───┴───┴───┴───┴───┴───┴───┘
      │   │   │   │   │   │   │   └─── ctlInvis: 1 = invisible
      │   │   │   │   │   │   └─────── ctlDisable: 1 = disabled (grayed)
      │   │   │   │   │   └───────────  ctlHilite: 1 = show hilite
      │   │   │   │   └───────────────  ctlTitleIsPtr: 1 = title is pointer
      │   │   │   └───────────────────  ctlProcRefNotPtr: 1 = standard defProc
      │   │   └───────────────────────  Reserved
      │   └───────────────────────────  Reserved
      └───────────────────────────────  Reserved

    ctlMoreFlags ($14) - Extended flags:
    ┌───┬───┬───┬───┬───┬───┬───┬───┬───┬───┬───┬───┬───┬───┬───┬───┐
    │15 │14 │13 │12 │11 │10 │ 9 │ 8 │ 7 │ 6 │ 5 │ 4 │ 3 │ 2 │ 1 │ 0 │
    └───┴───┴───┴───┴───┴───┴───┴───┴───┴───┴───┴───┴───┴───┴───┴───┘
                                  │   │   │   │   └───────────────────
                                  │   │   │   │    ctlInactiveHilite (4 bits)
                                  │   │   │   └── fCtlTarget: is keyboard target
                                  │   │   └────── fCtlCanBeTarget: can receive focus
                                  │   └────────── fCtlWantEvents: wants all events
                                  └────────────── fCtlProcNotPtr: custom defProc

    Common Flag Combinations:
    ─────────────────────────────────────────────────────────────────────
    $00    - Normal, visible, enabled
    $01    - Invisible
    $02    - Disabled (grayed out)
    $1002  - Can be keyboard target (for tab navigation)
```

### Standard Control Types

```
Built-in Control DefProcs
═══════════════════════════════════════════════════════════════════════════

    ProcRef         Type              Visual
    ──────────────────────────────────────────────────────────────────────
    $80000000       Simple Button     ┌──────────────┐
                                      │   [ OK ]     │
                                      └──────────────┘

    $81000000       Checkbox          [✓] Option enabled
                                      [ ] Option disabled

    $82000000       Radio Button      ◉ Selected option
                                      ○ Unselected option

    $83000000       Scroll Bar        ▲
                                      █  ← Thumb
                                      ░
                                      ░
                                      ▼

    $84000000       Grow Box          ┌──┐
                                      │▓▓│ (window resize corner)
                                      └──┘

    $85000000       Static Text       Label text (non-interactive)

    $86000000       Edit Text         ┌──────────────────┐
                    (LineEdit)        │ Editable text    │
                                      └──────────────────┘

    $87000000       Icon              ┌──────┐
                                      │  📄  │ (icon image)
                                      └──────┘

    $88000000       Picture           (QuickDraw picture)
```

## Control Tracking Flow

### Mouse Click to Action

```
Control Click Processing
═══════════════════════════════════════════════════════════════════════════

    User clicks mouse in window content area
                    │
                    ▼
    ┌─────────────────────────────────────────────────────────────────────┐
    │                    FindControl($point, $window)                      │
    │                                                                      │
    │    For each control in window's control list:                       │
    │        If point is in ctlRect AND control is visible/enabled:       │
    │            Return control handle and part code                       │
    └─────────────────────────────────────────────────────────────────────┘
                    │
                    │ Returns: control handle, part code
                    ▼
    ┌─────────────────────────────────────────────────────────────────────┐
    │                    TrackControl($control, $point, $actionProc)       │
    │                                                                      │
    │    1. Hilite the control (visual feedback)                          │
    │    2. While mouse button down:                                       │
    │       - Track mouse position                                         │
    │       - Update hilite based on mouse in/out                         │
    │       - Call actionProc for continuous tracking (scrollbars)        │
    │    3. If mouse released inside:                                      │
    │       - Unhilite                                                     │
    │       - Return part code                                             │
    │    4. If mouse released outside:                                     │
    │       - Unhilite                                                     │
    │       - Return 0                                                     │
    └─────────────────────────────────────────────────────────────────────┘
                    │
                    │ Returns: part code (0 = cancelled)
                    ▼
    ┌─────────────────────────────────────────────────────────────────────┐
    │                    Application Action                                │
    │                                                                      │
    │    Based on control ID and part code:                               │
    │    - Button: perform button action                                   │
    │    - Checkbox: toggle value                                          │
    │    - Radio button: select, deselect others                          │
    │    - Scroll bar: update scroll position                             │
    └─────────────────────────────────────────────────────────────────────┘
```

### Scroll Bar Part Codes

```
Scroll Bar Anatomy and Part Codes
═══════════════════════════════════════════════════════════════════════════

    Vertical Scroll Bar:
    ┌───────────┐
    │     ▲     │ ← inUpArrow (4)
    ├───────────┤
    │░░░░░░░░░░░│ ← inPageUp (6) - click scrolls up one page
    │░░░░░░░░░░░│
    ├───────────┤
    │███████████│ ← inThumb (8) - drag for continuous scroll
    │███████████│
    ├───────────┤
    │░░░░░░░░░░░│ ← inPageDown (7) - click scrolls down one page
    │░░░░░░░░░░░│
    │░░░░░░░░░░░│
    ├───────────┤
    │     ▼     │ ← inDownArrow (5)
    └───────────┘

    Part Code Constants:
    ─────────────────────────────────────────────────────────────────────
    inNone        = 0   ; Not in control
    inButton      = 1   ; Button area
    inCheckBox    = 2   ; Checkbox area
    inRadioButton = 3   ; Radio button
    inUpArrow     = 4   ; Up arrow of scroll bar
    inDownArrow   = 5   ; Down arrow of scroll bar
    inPageUp      = 6   ; Page up area (above thumb)
    inPageDown    = 7   ; Page down area (below thumb)
    inThumb       = 8   ; Scroll bar thumb

    Horizontal Scroll Bar:
    ┌───┬───────────────────────────────────────────┬───┐
    │ ◄ │░░░░░░│██████│░░░░░░░░░░░░░░░░░░░░░░░░░░░░│ ► │
    └───┴───────────────────────────────────────────┴───┘
      │    │      │                                   │
      │    │      └─── inThumb                        └─── inDownArrow (actually right)
      │    └────────── inPageUp (actually left)
      └─────────────── inUpArrow (actually left)
```

## Function Reference

### Initialization Functions

#### CtlStartup ($0210)

```
CtlStartup - Start Control Manager
═══════════════════════════════════════════════════════════════════════════

Call Number: $0210
Category:    Initialization

Purpose:
    Initializes the Control Manager. Must be called before creating
    any controls.

Prerequisites:
    - Tool Locator started
    - Memory Manager started
    - QuickDraw started

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │   User ID       │ ◄─ SP
    └─────────────────┘

Parameters:
    User ID (2 bytes) - Memory Manager user ID

Returns:
    Accumulator contains error code (0 = success)

Example:
    PushWord  myUserID
    _CtlStartup
    BCS   errorHandler
```

### Control Creation Functions

#### NewControl2 ($2C10)

```
NewControl2 - Create Control from Template
═══════════════════════════════════════════════════════════════════════════

Call Number: $2C10
Category:    Creation

Purpose:
    Creates a new control from a template structure. The control is
    automatically added to the window's control list.

Stack Frame:
    Before:                              After:
    ┌─────────────────────────────┐     ┌─────────────────────────────┐
    │      Return Address         │     │      Return Address         │
    ├─────────────────────────────┤     ├─────────────────────────────┤
    │      Space (4 bytes)        │     │   Control Handle (4)        │ ◄─SP
    ├─────────────────────────────┤     └─────────────────────────────┘
    │    Template Ptr (4)         │
    ├─────────────────────────────┤
    │    Window Ptr (4)           │ ◄─ SP
    └─────────────────────────────┘

Parameters:
    Window Ptr (4)   - Window to add control to
    Template Ptr (4) - Pointer to control template

Template Format:
    Offset  Size  Field
    ───────────────────────────────────────────────────
    $00     2     pCount       Parameter count
    $02     4     ctlID        Control identifier
    $06     8     ctlRect      Bounding rectangle
    $0E     4     procRef      DefProc reference
    $12     2     ctlFlag      Control flags
    $14     2     ctlMoreFlags Extended flags
    $16     4     ctlRefCon    Reference constant
    $1A     var   ctlData      Control-specific data

Returns:
    Control Handle (4 bytes) - Handle to new control

Example:
    PushLong #0               ; Space for handle
    PushLong #ButtonTemplate
    PushLong myWindow
    _NewControl2
    PullLong buttonHandle
    BCS   errorHandler
```

#### DisposeControl ($0910)

```
DisposeControl - Dispose Single Control
═══════════════════════════════════════════════════════════════════════════

Call Number: $0910
Category:    Disposal

Purpose:
    Removes a control from its window and releases its memory.

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │  Control (hi)   │
    ├─────────────────┤
    │  Control (lo)   │ ◄─ SP
    └─────────────────┘

Parameters:
    Control (4 bytes) - Control handle to dispose

Side Effects:
    - Control removed from window's control list
    - Control memory freed
    - Window update region may be invalidated
```

#### KillControls ($1810)

```
KillControls - Dispose All Controls in Window
═══════════════════════════════════════════════════════════════════════════

Call Number: $1810
Category:    Disposal

Purpose:
    Disposes all controls belonging to a window. Typically called
    when closing a window.

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │  Window (hi)    │
    ├─────────────────┤
    │  Window (lo)    │ ◄─ SP
    └─────────────────┘

Parameters:
    Window (4 bytes) - Window whose controls to dispose
```

### Control Display Functions

#### DrawControls ($0B10)

```
DrawControls - Draw All Controls in Window
═══════════════════════════════════════════════════════════════════════════

Call Number: $0B10
Category:    Display

Purpose:
    Draws all visible controls in a window. Called after window
    content needs repainting.

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │  Window (hi)    │
    ├─────────────────┤
    │  Window (lo)    │ ◄─ SP
    └─────────────────┘

Side Effects:
    - Iterates through window's control list
    - Calls each control's defProc with draw message
    - Respects visibility and clipping
```

#### HiliteControl ($1710)

```
HiliteControl - Set Control Hilite State
═══════════════════════════════════════════════════════════════════════════

Call Number: $1710
Category:    Display

Purpose:
    Changes the hilite state of a control, affecting its visual
    appearance (enabled, disabled, highlighted, hidden).

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │   Hilite State  │
    ├─────────────────┤
    │  Control (hi)   │
    ├─────────────────┤
    │  Control (lo)   │ ◄─ SP
    └─────────────────┘

Parameters:
    Control (4 bytes) - Control to modify
    Hilite State (2)  - New hilite value

Hilite Values:
    0       - Normal (enabled, not hilited)
    1-253   - Hilited variants (control-specific)
    254     - Inactive (grayed out, like disabled)
    255     - Hidden (invisible)

Example:
    ; Disable a button
    PushLong  buttonHandle
    PushWord  #254            ; Inactive
    _HiliteControl

    ; Re-enable
    PushLong  buttonHandle
    PushWord  #0              ; Normal
    _HiliteControl
```

### Control Tracking Functions

#### FindControl ($0E10)

```
FindControl - Find Control at Point
═══════════════════════════════════════════════════════════════════════════

Call Number: $0E10
Category:    Tracking

Purpose:
    Determines which control (if any) contains the specified point.

Stack Frame:
    Before:                              After:
    ┌─────────────────────────────┐     ┌─────────────────────────────┐
    │      Return Address         │     │      Return Address         │
    ├─────────────────────────────┤     ├─────────────────────────────┤
    │      Space (4 bytes)        │     │   Control Handle (4)        │
    ├─────────────────────────────┤     ├─────────────────────────────┤
    │      Space (2 bytes)        │     │   Part Code (2)             │ ◄─SP
    ├─────────────────────────────┤     └─────────────────────────────┘
    │      Window (4)             │
    ├─────────────────────────────┤
    │      Point Y (2)            │
    ├─────────────────────────────┤
    │      Point X (2)            │ ◄─ SP
    └─────────────────────────────┘

Parameters:
    Point X (2)  - X coordinate (local to window)
    Point Y (2)  - Y coordinate (local to window)
    Window (4)   - Window to search

Returns:
    Part Code (2)        - Which part of control was hit (0 if none)
    Control Handle (4)   - Control at point (NULL if none)
```

#### TrackControl ($2310)

```
TrackControl - Track Mouse in Control
═══════════════════════════════════════════════════════════════════════════

Call Number: $2310
Category:    Tracking

Purpose:
    Handles mouse tracking within a control, providing visual feedback
    and returning the part code where the mouse was released.

Stack Frame:
    Before:                              After:
    ┌─────────────────────────────┐     ┌─────────────────────────────┐
    │      Return Address         │     │      Return Address         │
    ├─────────────────────────────┤     ├─────────────────────────────┤
    │      Space (2 bytes)        │     │   Part Code (2)             │ ◄─SP
    ├─────────────────────────────┤     └─────────────────────────────┘
    │    Control Handle (4)       │
    ├─────────────────────────────┤
    │    Action Proc (4)          │
    ├─────────────────────────────┤
    │    Start Point Y (2)        │
    ├─────────────────────────────┤
    │    Start Point X (2)        │ ◄─ SP
    └─────────────────────────────┘

Parameters:
    Start Point (4)  - Initial mouse position
    Action Proc (4)  - Callback for continuous tracking (or NULL)
    Control (4)      - Control to track

Returns:
    Part Code (2) - Part where released (0 = released outside)

Action Procedure:
    For scroll bars, the action proc is called continuously while
    tracking. It receives the control handle and part code:

    ActionProc(controlHandle, partCode)
        ; Called repeatedly while mouse in scroll area
        ; Update scroll position, redraw content
        RTL
```

### Control Value Functions

#### GetCtlValue ($1410) / SetCtlValue ($2010)

```
GetCtlValue / SetCtlValue - Get/Set Control Value
═══════════════════════════════════════════════════════════════════════════

Call Numbers: $1410 (Get), $2010 (Set)
Category:     Attributes

Purpose:
    Gets or sets the current value of a control.
    For scroll bars: scroll position
    For checkboxes: 0 = unchecked, 1 = checked
    For radio buttons: 0 = unselected, 1 = selected

GetCtlValue Stack:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │
    ├─────────────────┤         ├─────────────────┤
    │   Space (2)     │         │   Value (2)     │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │  Control (hi)   │
    ├─────────────────┤
    │  Control (lo)   │ ◄─ SP
    └─────────────────┘

SetCtlValue Stack:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │   New Value     │
    ├─────────────────┤
    │  Control (hi)   │
    ├─────────────────┤
    │  Control (lo)   │ ◄─ SP
    └─────────────────┘

Example:
    ; Toggle a checkbox
    PushWord  #0              ; Space
    PushLong  checkboxHandle
    _GetCtlValue
    PLA                       ; Get current value
    EOR   #1                  ; Toggle
    PHA
    PushLong  checkboxHandle
    _SetCtlValue
```

### Targeting Functions

#### MakeThisCtlTarget ($3510)

```
MakeThisCtlTarget - Set Keyboard Focus to Control
═══════════════════════════════════════════════════════════════════════════

Call Number: $3510
Category:    Targeting

Purpose:
    Makes the specified control the keyboard target (focus).
    The control must have fCtlCanBeTarget set.

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │  Control (hi)   │
    ├─────────────────┤
    │  Control (lo)   │ ◄─ SP
    └─────────────────┘

Side Effects:
    - Previous target receives "lost focus" message
    - New target receives "got focus" message
    - Visual indication updated (insertion point, highlight)
```

#### TabKey ($3610)

```
TabKey - Handle Tab Key for Navigation
═══════════════════════════════════════════════════════════════════════════

Call Number: $3610
Category:    Targeting

Purpose:
    Moves keyboard focus to the next control that can be targeted.
    Called when Tab key is pressed.

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │  Modifiers (2)  │
    ├─────────────────┤
    │  Window (hi)    │
    ├─────────────────┤
    │  Window (lo)    │ ◄─ SP
    └─────────────────┘

Parameters:
    Window (4)    - Window containing controls
    Modifiers (2) - Shift = reverse direction

Side Effects:
    - Focus moves to next targetable control
    - Wraps around at end of list
```

## Error Codes

```
Control Manager Error Codes
═══════════════════════════════════════════════════════════════════════════

    Code    Name                  Description
    ──────────────────────────────────────────────────────────────────────
    $0000   noError               No error
    $1001   noCtlError            Control not found
    $1002   noSuperCtlError       Super control not found
    $1003   noCtlsError           No controls in window
    $1004   noCtlTargetError      No target control
    $1005   notSuperCtlError      Not a super control
    $1006   noFocusError          Cannot receive focus
```

## Usage Examples

### Example 1: Creating Standard Controls

```asm
;═══════════════════════════════════════════════════════════════════════════
; Create OK and Cancel buttons
;═══════════════════════════════════════════════════════════════════════════

CreateButtons   ENTRY
                ; OK button
                PushLong #0               ; Space for handle
                PushLong #OKButtonTmpl
                PushLong myWindow
                _NewControl2
                PullLong okButtonHdl
                BCS   @error

                ; Cancel button
                PushLong #0
                PushLong #CancelButtonTmpl
                PushLong myWindow
                _NewControl2
                PullLong cancelButtonHdl
                BCS   @error

                CLC
                RTL

@error          SEC
                RTL

;───────────────────────────────────────────────────────────────────────────
; Control Templates
;───────────────────────────────────────────────────────────────────────────
OKButtonTmpl:
                DC.W    8               ; pCount
                DC.L    kOKButtonID     ; ID
                DC.W    150, 200        ; top, left
                DC.W    165, 260        ; bottom, right
                DC.L    $80000000       ; simpleButton
                DC.W    0               ; flags (visible, enabled)
                DC.W    $1002           ; moreFlags (can be target, default)
                DC.L    0               ; refCon
                DC.B    2, "OK"         ; title

CancelButtonTmpl:
                DC.W    8
                DC.L    kCancelButtonID
                DC.W    150, 130
                DC.W    165, 190
                DC.L    $80000000
                DC.W    0
                DC.W    $1002
                DC.L    0
                DC.B    6, "Cancel"
```

### Example 2: Scroll Bar with Tracking

```asm
;═══════════════════════════════════════════════════════════════════════════
; Handle scroll bar click
;═══════════════════════════════════════════════════════════════════════════

HandleScrollClick ENTRY
                ; Find which control was clicked
                PushLong #0             ; Space for control
                PushWord #0             ; Space for part
                PushLong myWindow
                PushWord eventY
                PushWord eventX
                _FindControl
                PullWord partCode
                PullLong clickedControl

                ; Was it our scroll bar?
                LDA   clickedControl
                CMP   scrollBarHdl
                BNE   @notScrollBar
                LDA   clickedControl+2
                CMP   scrollBarHdl+2
                BNE   @notScrollBar

                ; Track the scroll bar
                PushWord #0             ; Space for result
                PushLong scrollBarHdl
                PushLong #ScrollAction  ; Action procedure
                PushWord eventY
                PushWord eventX
                _TrackControl
                PullWord partCode

                ; Part code tells us where released
                LDA   partCode
                BEQ   @cancelled        ; Released outside
                CMP   #inThumb
                BEQ   @thumbDrag        ; Thumb was dragged
                ; Arrow or page clicks handled in ScrollAction
                BRA   @done

@thumbDrag:
                ; Get final scroll position
                PushWord #0
                PushLong scrollBarHdl
                _GetCtlValue
                PLA
                STA   scrollPosition

                ; Redraw content at new position
                JSL   RedrawContent

@done:
@cancelled:
@notScrollBar:
                RTL

;───────────────────────────────────────────────────────────────────────────
; Scroll action procedure - called continuously while tracking
;───────────────────────────────────────────────────────────────────────────
ScrollAction:
                ; Parameters: control handle, part code
                ; (on stack, called by TrackControl)

                LDA   1,S               ; Get part code
                CMP   #inUpArrow
                BEQ   @scrollUp
                CMP   #inDownArrow
                BEQ   @scrollDown
                CMP   #inPageUp
                BEQ   @pageUp
                CMP   #inPageDown
                BEQ   @pageDown
                RTL

@scrollUp:
                ; Decrease value by line increment
                JSL   ScrollUpOneLine
                BRA   @updateContent

@scrollDown:
                JSL   ScrollDownOneLine
                BRA   @updateContent

@pageUp:
                JSL   ScrollUpOnePage
                BRA   @updateContent

@pageDown:
                JSL   ScrollDownOnePage

@updateContent:
                JSL   RedrawContent
                RTL
```

### Example 3: Radio Button Group

```asm
;═══════════════════════════════════════════════════════════════════════════
; Handle radio button click (select one, deselect others)
;═══════════════════════════════════════════════════════════════════════════

HandleRadioClick ENTRY
                ; Get current value of clicked radio
                PushWord #0
                PushLong clickedRadio
                _GetCtlValue
                PLA
                BNE   @alreadySelected  ; Already selected, nothing to do

                ; Deselect all radios in group
                PushWord #0             ; Value = 0 (off)
                PushLong radioButton1
                _SetCtlValue

                PushWord #0
                PushLong radioButton2
                _SetCtlValue

                PushWord #0
                PushLong radioButton3
                _SetCtlValue

                ; Select the clicked one
                PushWord #1             ; Value = 1 (on)
                PushLong clickedRadio
                _SetCtlValue

                ; Store selection for application use
                ; (compare control handles to know which was selected)

@alreadySelected:
                RTL
```

## Source Correlation

```
Source File Mapping
═══════════════════════════════════════════════════════════════════════════

    ROM Address     Source File                          Function
    ──────────────────────────────────────────────────────────────────────
    $FD7000        (toolbox source)  Entry dispatcher
    $FD7200        (toolbox source)  CtlStartup/Shutdown
    $FD7400        (toolbox source) NewControl2
    $FD7800        (toolbox source)  FindControl
    $FD7C00        (toolbox source)  TrackControl
    $FD8000        (toolbox source)    Standard defProcs
    $FD8800        (toolbox source)    Button defProc
    $FD8C00        (toolbox source)    Checkbox defProc
    $FD9000        (toolbox source)    Scroll bar defProc
    $FDA000        (toolbox source) Static text
    $FDA400        (toolbox source)     Picture control
```

## Cross-References

### Dependencies

```
Control Manager Dependency Tree
═══════════════════════════════════════════════════════════════════════════

    ┌──────────────────────────────────────────────────────────────────┐
    │                     Control Manager ($10)                         │
    └───────────────────────────────┬──────────────────────────────────┘
                                    │
            ┌───────────────────────┼───────────────────────┐
            ▼                       ▼                       ▼
    ┌───────────────┐       ┌───────────────┐       ┌───────────────┐
    │   QuickDraw   │       │    Window     │       │    Memory     │
    │     ($04)     │       │   Manager     │       │   Manager     │
    │   Drawing     │       │    ($0E)      │       │    ($02)      │
    └───────────────┘       └───────────────┘       └───────────────┘
                                    │
                            ┌───────┴───────┐
                            ▼               ▼
                    ┌───────────┐   ┌───────────┐
                    │ LineEdit  │   │   Event   │
                    │   ($14)   │   │  Manager  │
                    │ (edit txt)│   │   ($06)   │
                    └───────────┘   └───────────┘

    Managers that depend on Control Manager:
    - Dialog Manager ($15) - dialog controls
    - Window Manager ($0E) - window controls (scroll bars, grow)
    - All GUI applications
```

---
*Documentation Version: 2.0*
*Last Updated: 2026-01-26*
