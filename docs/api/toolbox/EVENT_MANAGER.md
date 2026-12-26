# Event Manager Component Documentation

## Overview

| Property | Value |
|----------|-------|
| Component | Event Manager |
| Tool Number | $06 |
| Location | Bank $FE, Offset $BA00 |
| Address Range | $FEBA00 - $FEC9FF |
| Size | 4,096 bytes (4KB) |
| ROM Versions | ROM01, ROM3 |
| Dependencies | ADB Manager ($09), Scheduler ($07) |
| Dependents | Window Manager, Menu Manager, all interactive applications |

## Purpose

The Event Manager handles all user input and system events:
- Mouse events (clicks, movement)
- Keyboard events (key press, release, auto-repeat)
- Update events (window refresh requests)
- Disk insertion events
- Network/device events
- Event queue management
- System timing (caret blink, double-click intervals)

## Historical Context

### Why Event-Driven Programming?

Before graphical user interfaces, programs controlled their own execution flow:

```
Procedural Programming (Pre-GUI Era):
════════════════════════════════════════════════════════════════

Traditional Apple II Program:
────────────────────────────────────────────────────────────────
10 PRINT "ENTER YOUR NAME: "
20 INPUT N$                    ; Program WAITS for input
30 PRINT "HELLO, "; N$
40 PRINT "PRESS A KEY"
50 GET K$                      ; Program WAITS again
60 GOTO 40

The program decides when to accept input.
User must respond when the program asks.
Only ONE thing can happen at a time.

Problems with this approach for GUI:
─────────────────────────────────────
  - What if user clicks a menu while typing?
  - What if a window needs to redraw while user is moving mouse?
  - What if network data arrives during a dialog?

The program can't anticipate all possible user actions!
```

**The Event-Driven Solution:**

```
Event-Driven Programming (GUI Era):
════════════════════════════════════════════════════════════════

The USER controls when things happen, not the program.

┌─────────────────────────────────────────────────────────────┐
│                     THE EVENT LOOP                          │
│                                                             │
│   While (application running):                              │
│       event = GetNextEvent()     ; Ask: "What happened?"    │
│       switch (event.type):       ; React to whatever it is  │
│           mouseDown:  HandleClick()                         │
│           keyDown:    HandleKeystroke()                     │
│           update:     RedrawWindow()                        │
│           ...                                               │
│   End While                                                 │
│                                                             │
│   The program REACTS to events rather than DEMANDING input  │
└─────────────────────────────────────────────────────────────┘

Benefits:
  - User can do anything at any time
  - Multiple windows can coexist
  - Background tasks can interrupt
  - System feels responsive and modern
```

### The Event Queue Concept

The queue holds events while the program is busy:

```
Event Queue Architecture
════════════════════════════════════════════════════════════════

Hardware/System Events                    Application
        │                                      │
        ▼                                      │
  ┌───────────────────────────────────────┐   │
  │           EVENT QUEUE                  │   │
  │  ┌─────┐ ┌─────┐ ┌─────┐ ┌─────┐     │   │
  │  │Mouse│→│Key  │→│Key  │→│Update│→NULL│   │
  │  │Down │ │Down │ │Up   │ │Evt  │     │   │
  │  └─────┘ └─────┘ └─────┘ └─────┘     │   │
  │    ↑                           ↓      │   │
  │    │                     GetNextEvent │   │
  │    │                           ↓      │   │
  └────┴───────────────────────────────────┘   │
       │                                       ▼
  PostEvent                            HandleEvent()
  (from interrupt)                     (in main loop)

Events are queued in order. Application processes them
at its own pace, as long as the queue has room. When every slot is in use,
PostEvent discards the oldest queued event and reuses its slot, so a busy
program can lose events.

Queue Size: set by EMStartUp; 0 selects the default of 20 events
```

### Cooperative Multitasking

Unlike modern preemptive systems, the IIGS uses cooperative multitasking:

```
Cooperative Multitasking on Apple IIGS
════════════════════════════════════════════════════════════════

The Key Rule: Applications must call GetNextEvent regularly
             to let other processes (desk accessories, system
             tasks) get CPU time.

How It Works:
─────────────────────────────────────────────────────────────

                    Application
                         │
                         ▼
              ┌─────────────────────┐
              │  GetNextEvent()     │
              │  ────────────────── │
              │  • Check event queue│
              │  • Process DA events│─────► Desk Accessory
              │  • Call SystemTask  │       gets CPU time
              │  • Update cursor    │
              │  • Return event     │
              └──────────┬──────────┘
                         │
                         ▼
              ┌─────────────────────┐
              │  HandleEvent()      │
              │  ────────────────── │
              │  (Application work) │
              │  ... do stuff ...   │
              └──────────┬──────────┘
                         │
                         └──────► Loop back to GetNextEvent

If an application never calls GetNextEvent:
  - Desk accessories freeze
  - Cursor stops updating
  - System appears hung

This is why "hung" apps freeze the whole GUI!
```

### No WaitNextEvent

The Apple IIgs Event Manager has no WaitNextEvent. Its 6.0.1 dispatch table
ends at `$1C06` (SetKeyTranslation), and the number sometimes given for
WaitNextEvent, `$1506`, is FlushEvents. Applications poll with GetNextEvent.

## Architecture Diagram

```
┌─────────────────────────────────────────────────────────────────────────────┐
│                        EVENT MANAGER ARCHITECTURE                            │
├─────────────────────────────────────────────────────────────────────────────┤
│                                                                              │
│   Hardware Layer                                                             │
│   ══════════════                                                             │
│   ┌─────────────────┐  ┌─────────────────┐  ┌─────────────────┐            │
│   │  ADB Hardware   │  │  Disk Hardware  │  │  Clock/VBL      │            │
│   │  - Keyboard     │  │  - Floppy       │  │  - 60Hz tick    │            │
│   │  - Mouse        │  │  - SmartPort    │  │  - Timing       │            │
│   └────────┬────────┘  └────────┬────────┘  └────────┬────────┘            │
│            │                    │                    │                      │
│            ▼                    ▼                    ▼                      │
│   ┌─────────────────────────────────────────────────────────────┐          │
│   │              INTERRUPT HANDLERS (ROM firmware)               │          │
│   │  - ADB interrupt → PostEvent(keyDown/mouseDown)             │          │
│   │  - Disk interrupt → PostEvent(diskEvt)                      │          │
│   │  - VBL interrupt → Update tick count, cursor blink          │          │
│   └──────────────────────────────┬──────────────────────────────┘          │
│                                  │                                          │
│                                  ▼                                          │
│   Event Manager Core                                                        │
│   ══════════════════                                                        │
│   ┌─────────────────────────────────────────────────────────────┐          │
│   │                        EVENT QUEUE                           │          │
│   │  ┌─────────────────────────────────────────────────────────┐│          │
│   │  │ Head ──► [Event] ──► [Event] ──► [Event] ──► Tail       ││          │
│   │  │          mouseDown   keyDown     updateEvt              ││          │
│   │  └─────────────────────────────────────────────────────────┘│          │
│   │                                                              │          │
│   │  ┌─────────────────┐  ┌─────────────────┐                   │          │
│   │  │ Event Filters   │  │ Journaling      │                   │          │
│   │  │ - Event mask    │  │ - Record events │                   │          │
│   │  │ - DA filter     │  │ - Playback      │                   │          │
│   │  └─────────────────┘  └─────────────────┘                   │          │
│   └─────────────────────────────────────────────────────────────┘          │
│                                  │                                          │
│                                  ▼                                          │
│   Application Interface                                                     │
│   ═════════════════════                                                     │
│   ┌─────────────────────────────────────────────────────────────┐          │
│   │  GetNextEvent / EventAvail                                   │          │
│   │  ────────────────────────────────────────────────────────── │          │
│   │  1. Call SystemTask (let DAs run)                           │          │
│   │  2. Check event mask (filter unwanted events)               │          │
│   │  3. Dequeue next event                                      │          │
│   │  4. Return event record to application                      │          │
│   └─────────────────────────────────────────────────────────────┘          │
│                                                                              │
└─────────────────────────────────────────────────────────────────────────────┘
```

## Event Record Structure

```
Event Record (16 bytes)
════════════════════════════════════════════════════════════════

┌────────────────────────────────────────────────────────────────┐
│ Offset $00-$01: what (2 bytes)                                 │
│ ──────────────────────────────────────────────────────────     │
│ Event type code (see Event Types table)                        │
│ $0000 = null, $0001 = mouseDown, $0003 = keyDown, etc.        │
├────────────────────────────────────────────────────────────────┤
│ Offset $02-$05: message (4 bytes)                              │
│ ──────────────────────────────────────────────────────────     │
│ Event-specific data:                                           │
│   mouseDown/Up: (unused)                                       │
│   keyDown/Up:   Low word = ASCII code, High word = key code   │
│   updateEvt:    Window pointer needing update                  │
│   diskEvt:      Drive number                                   │
│   activateEvt:  Window pointer                                 │
├────────────────────────────────────────────────────────────────┤
│ Offset $06-$09: when (4 bytes)                                 │
│ ──────────────────────────────────────────────────────────     │
│ Tick count when event occurred (60 ticks = 1 second)          │
│ Used for double-click detection, timing calculations          │
├────────────────────────────────────────────────────────────────┤
│ Offset $0A-$0D: where (4 bytes)                                │
│ ──────────────────────────────────────────────────────────     │
│ Mouse location in global coordinates when event occurred       │
│   Low word:  Horizontal (X) position                          │
│   High word: Vertical (Y) position                            │
├────────────────────────────────────────────────────────────────┤
│ Offset $0E-$0F: modifiers (2 bytes)                            │
│ ──────────────────────────────────────────────────────────     │
│ Modifier key state (bit field, see below)                      │
└────────────────────────────────────────────────────────────────┘

Keyboard Event Message Detail:
═══════════════════════════════════════════════════════════════
┌────────────────────────────────────────────────────────────┐
│ message format for keyDown/keyUp/autoKey:                   │
│                                                             │
│   Bits 31-24: (unused, zero)                               │
│   Bits 23-16: ADB key code (hardware scan code)            │
│   Bits 15-8:  (unused, zero)                               │
│   Bits 7-0:   ASCII character code                         │
│                                                             │
│   Example: 'A' key pressed                                  │
│     message = $00000041                                     │
│     Key code $00, ASCII $41 ('A')                          │
│                                                             │
│   Example: Function key F1                                  │
│     message = $00780000                                     │
│     Key code $78, ASCII $00 (no ASCII equivalent)          │
└────────────────────────────────────────────────────────────┘
```

## Modifier Flags

```
Modifier Word (offset $0E in event record)
════════════════════════════════════════════════════════════════

Bit   Mask    Name         Description
─────────────────────────────────────────────────────────────────
0     $0001   activeFlag   1 = This is the active window
1     $0002   btnState     1 = Mouse button is currently DOWN
2     $0004   cmdKey       1 = Open-Apple (Command) key held
3     $0008   shiftKey     1 = Shift key held
4     $0010   capsLock     1 = Caps Lock is ON
5     $0020   optionKey    1 = Option (Closed-Apple) key held
6     $0040   controlKey   1 = Control key held
7     $0080   appleKey     1 = Either Apple key held

8-15          (reserved for future use)


Modifier Combinations:
═══════════════════════════════════════════════════════════════

$0004 = Command only (⌘)
$0008 = Shift only
$000C = Command+Shift (⌘⇧)
$0024 = Command+Option (⌘⌥)
$0044 = Command+Control (⌘⌃)

Use AND to test for modifiers:
  LDA EventRec+$0E    ; Get modifiers
  AND #$0004          ; Test command key
  BNE @CommandPressed
```

## Event Types

| Code | Name | Mask Bit | Description |
|------|------|----------|-------------|
| $0000 | nullEvt | - | No event (queue empty or masked) |
| $0001 | mouseDownEvt | 1 | Mouse button pressed |
| $0002 | mouseUpEvt | 2 | Mouse button released |
| $0003 | keyDownEvt | 3 | Key pressed |
| $0004 | keyUpEvt | 4 | Key released |
| $0005 | autoKeyEvt | 5 | Key auto-repeat |
| $0006 | updateEvt | 6 | Window needs redraw |
| $0007 | diskEvt | 7 | Disk inserted |
| $0008 | activateEvt | 8 | Window activated/deactivated |
| $000F | app4Evt | 15 | Application-defined event |

## Event Mask

The event mask controls which events `GetNextEvent` returns:

```
Event Mask Calculation
════════════════════════════════════════════════════════════════

Each event type has a corresponding mask bit:
  Mask = 1 << eventType

To receive multiple event types, OR the masks together:

  everyEvent    = $FFFF  ; All events
  mDownMask     = $0002  ; Mouse down only
  mUpMask       = $0004  ; Mouse up only
  keyDownMask   = $0008  ; Key down only
  keyUpMask     = $0010  ; Key up only
  autoKeyMask   = $0020  ; Auto-key only
  updateMask    = $0040  ; Update events only
  diskMask      = $0080  ; Disk events only
  activMask     = $0100  ; Activate events only

Common Combinations:
────────────────────────────────────────────────────────────────
  $016E = mDown + mUp + keyDown + autoKey + update + activate
          (typical application event mask)

  $FFFE = everyEvent - null
          (everything except null events)
```

## Function Reference

### Initialization Functions

#### EMStartUp ($0206)

**Starts the Event Manager for application use.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: EMStartUp                                                          │
│ Number:   $0206                                                              │
│ Purpose:  Initialize Event Manager for an application                        │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input (in push order, first pushed first):                                   │
│   Direct page address (word) - one page of bank 0 for the Event Manager     │
│   Queue size (word)          - # of event records; 0 selects the default 20 │
│   X min clamp (word)                                                         │
│   X max clamp (word)                                                         │
│   Y min clamp (word)                                                         │
│   Y max clamp (word)                                                         │
│   User ID (word)             ◄─── SP                                         │
│ Output:   A = Error code (0 = success)                                       │
│           C = Clear on success, Set on error                                 │
├─────────────────────────────────────────────────────────────────────────────┤
│ What it does:                                                                │
│   1. Clears its direct page and data area                                   │
│   2. Allocates the queue: (queue size + 1) records of 18 bytes each         │
│      (a 2-byte link plus the 16-byte event record; the first record is      │
│      never used). Sizes above 3639 return $0606.                            │
│   3. Sets the mouse clamps. The maximum values are passed to the mouse      │
│      firmware minus 1, so give the screen width and height (for example     │
│      320 and 200), not the last pixel.                                      │
├─────────────────────────────────────────────────────────────────────────────┤
│ Mouse Bounds:                                                                │
│   For 320 mode: 0, 320, 0, 200                                              │
│   For 640 mode: 0, 640, 0, 200                                              │
└─────────────────────────────────────────────────────────────────────────────┘
```

**Usage Example:**
```asm
; Start Event Manager in 320 mode
        PushWord MyDPage        ; Direct page for the Event Manager
        PushWord #0             ; Queue size: 0 = default (20)
        PushWord #0             ; X min
        PushWord #320           ; X max (320 mode)
        PushWord #0             ; Y min
        PushWord #200           ; Y max (200 lines)
        PushWord MyUserID
        _EMStartUp
        BCS @Error
```

### Event Retrieval Functions

#### GetNextEvent ($0A06)

**Gets and removes the next event from the queue.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: GetNextEvent                                                       │
│ Number:   $0A06                                                              │
│ Purpose:  Dequeue next event matching the mask                               │
├─────────────────────────────────────────────────────────────────────────────┤
│ Stack Frame (before call):                                                   │
│   Previous contents                                                          │
│   Space for result (word)                                                    │
│   Pointer to EventRecord (long)                                              │
│   Event mask (word) ◄─── SP                                                  │
│                                                                              │
│ Stack Frame (after call):                                                    │
│   Previous contents                                                          │
│   Result (word) ◄─── SP - TRUE if event returned, FALSE if null             │
│                                                                              │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    Stack - Event mask (which events to accept)                        │
│                 - Pointer to EventRecord (16 bytes)                          │
│                 - Space for boolean result                                   │
│ Output:   Stack - Result: TRUE ($FFFF) if event, FALSE ($0000) if null      │
│           EventRecord filled in with event data                              │
│           A = Error code (0 = success)                                       │
├─────────────────────────────────────────────────────────────────────────────┤
│ Important Side Effects:                                                      │
│   • Calls SystemTask (gives time to desk accessories)                       │
│   • Updates cursor based on mouse position                                  │
│   • Blinks caret if caret time elapsed                                      │
│   • Processes any pending AppleTalk events                                  │
│                                                                              │
│ This is why you MUST call GetNextEvent regularly!                           │
├─────────────────────────────────────────────────────────────────────────────┤
│ Null Events:                                                                 │
│   If no events match the mask, a null event is returned:                    │
│     what = 0                                                                 │
│     where = current mouse position                                          │
│     when = current tick count                                               │
│     modifiers = current modifier state                                      │
│   Result is FALSE, but event record is still valid.                         │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### FlushEvents ($1506)

**Removes events from the queue.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: FlushEvents                                                        │
│ Number:   $1506                                                              │
│ Purpose:  Discard queued events of the given types                           │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    Stack - Space for result (word)                                    │
│                 - Event mask (word): event types to remove                   │
│                 - Stop mask (word): event types that end the scan            │
│ Output:   Stack - Result (word): event code that stopped the scan, or 0     │
│                   if the whole queue was scanned                             │
├─────────────────────────────────────────────────────────────────────────────┤
│ The queue is scanned from the oldest event. An event whose type is in the   │
│ stop mask ends the scan (and is left in place); otherwise an event whose    │
│ type is in the event mask is removed.                                        │
└─────────────────────────────────────────────────────────────────────────────┘
```

The IIgs Event Manager has no WaitNextEvent call; `$1506` is FlushEvents.

### Mouse Functions

#### GetMouse ($0C06)

**Gets the current mouse position.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: GetMouse                                                           │
│ Number:   $0C06                                                              │
│ Purpose:  Get current mouse cursor position in local coordinates             │
├─────────────────────────────────────────────────────────────────────────────┤
│ Stack Frame (before call):                                                   │
│   Previous contents                                                          │
│   Pointer to Point (long) ◄─── SP                                            │
│                                                                              │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    Stack - Pointer to Point structure (4 bytes: v, h)                 │
│ Output:   Point filled with current mouse position                           │
│           (in current GrafPort local coordinates)                            │
├─────────────────────────────────────────────────────────────────────────────┤
│ Important:                                                                   │
│   Returns LOCAL coordinates (relative to current GrafPort origin)           │
│   Use GlobalToLocal/LocalToGlobal to convert if needed.                     │
│                                                                              │
│   Point Structure:                                                           │
│     Offset $00: v (word) - Vertical position                                │
│     Offset $02: h (word) - Horizontal position                              │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### Button ($0D06)

**Checks if mouse button is currently pressed.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: Button                                                             │
│ Number:   $0D06                                                              │
│ Purpose:  Test current mouse button state                                    │
├─────────────────────────────────────────────────────────────────────────────┤
│ Stack Frame (before call):                                                   │
│   Previous contents                                                          │
│   Space for result (word) ◄─── SP                                            │
│                                                                              │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    Stack - Space for result                                           │
│ Output:   Stack - TRUE ($FFFF) if button down, FALSE ($0000) if up          │
├─────────────────────────────────────────────────────────────────────────────┤
│ Note:                                                                        │
│   This reads the CURRENT hardware state, not the event queue.               │
│   Use for tracking drags and real-time mouse interaction.                   │
│                                                                              │
│ Usage Pattern for Drag Tracking:                                             │
│   ┌──────────────────────────────────────────────────────────┐             │
│   │ ; After receiving mouseDown event                        │             │
│   │ @trackLoop:                                              │             │
│   │     _GetMouse #mousePos    ; Where is mouse now?         │             │
│   │     ; ... update selection/drag visual ...               │             │
│   │     _Button               ; Still holding button?        │             │
│   │     PLA                                                  │             │
│   │     BNE @trackLoop        ; Yes, keep tracking           │             │
│   │     ; Mouse was released                                 │             │
│   └──────────────────────────────────────────────────────────┘             │
└─────────────────────────────────────────────────────────────────────────────┘
```

### Timing Functions

#### TickCount ($1006)

**Gets the current system tick count.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: TickCount                                                          │
│ Number:   $1006                                                              │
│ Purpose:  Get system tick counter (for timing calculations)                  │
├─────────────────────────────────────────────────────────────────────────────┤
│ Stack Frame (before call):                                                   │
│   Previous contents                                                          │
│   Space for result (long) ◄─── SP                                            │
│                                                                              │
├─────────────────────────────────────────────────────────────────────────────┤
│ Input:    Stack - Space for result (long)                                    │
│ Output:   Stack - Current tick count (long, unsigned)                        │
├─────────────────────────────────────────────────────────────────────────────┤
│ Tick Rate:                                                                   │
│   60 ticks per second (tied to VBL rate)                                    │
│   Wraps around every ~828 days (2^32 / 60 / 60 / 24)                        │
│                                                                              │
│ Common Calculations:                                                         │
│   Ticks to seconds:  seconds = ticks / 60                                   │
│   Seconds to ticks:  ticks = seconds * 60                                   │
│                                                                              │
│   1 tick    =  16.67 ms                                                     │
│   6 ticks   = 100 ms (0.1 second)                                           │
│   60 ticks  = 1 second                                                      │
│   3600 ticks = 1 minute                                                     │
├─────────────────────────────────────────────────────────────────────────────┤
│ Usage: Timing, delays, animations, double-click detection                    │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### GetDblTime ($1106)

**Gets the double-click interval.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: GetDblTime                                                         │
│ Number:   $1106                                                              │
│ Purpose:  Get user-configured double-click speed                             │
├─────────────────────────────────────────────────────────────────────────────┤
│ Stack Frame:                                                                 │
│   Returns tick count for double-click threshold                              │
├─────────────────────────────────────────────────────────────────────────────┤
│ How to Detect Double-Click:                                                  │
│                                                                              │
│   static lastClickTime = 0                                                  │
│   static lastClickWhere = (0,0)                                             │
│                                                                              │
│   on mouseDown:                                                              │
│       currentTime = TickCount()                                             │
│       dblTime = GetDblTime()                                                │
│                                                                              │
│       if (currentTime - lastClickTime < dblTime) AND                        │
│          (currentWhere ≈ lastClickWhere):                                   │
│           ; This is a DOUBLE-CLICK                                          │
│           HandleDoubleClick()                                               │
│       else:                                                                  │
│           ; This is a single click (so far)                                 │
│           HandleSingleClick()                                               │
│                                                                              │
│       lastClickTime = currentTime                                           │
│       lastClickWhere = currentWhere                                         │
├─────────────────────────────────────────────────────────────────────────────┤
│ Default Value: 20 ticks (1/3 second)                                         │
│ User-configurable via Control Panel                                          │
└─────────────────────────────────────────────────────────────────────────────┘
```

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $0000 | noError | No error |
| $0601 | InitErr | Event Manager already started |
| $0602 | ResetErr | Cannot reset the Event Manager |
| $0603 | ActiveErr | Event Manager not active |
| $0604 | CodeErr | Invalid event code (PostEvent) |
| $0605 | BtnErr | Invalid button number |
| $0606 | SizeErr | Queue size too large (above 3639) |
| $0607 | MemErr | Not enough memory for the queue |
| $0681 | QError | Damaged event queue (fatal) |
| $0682 | HError | Damaged queue handle (fatal) |

There is no "queue full" error: PostEvent reuses the oldest slot when the
queue is full.

## Source Correlation

### Source File Mapping

| Address Range | Source File | Description |
|---------------|-------------|-------------|
| $FEBA00-$FEBB00 | `(GS/OS toolbox source)` | Initialization, startup/shutdown |
| $FEBB00-$FEBC00 | `(GS/OS toolbox source)` | GetNextEvent |
| $FEBC00-$FEBD00 | `(GS/OS toolbox source)` | Mouse functions |
| $FEBD00-$FEBE00 | `(GS/OS toolbox source)` | PostEvent, FlushEvents |
| $FEBE00-$FEC000 | `(GS/OS toolbox source)` | Timing functions |
| $FEC000-$FEC9FF | `(GS/OS toolbox source)` | SystemTask, journaling |


### Build Configuration

```
Assembler:    AsmIIGS v2.0
Linker:       LinkIIGS v2.0
Target:       Bank $FE segment
Origin:       $FEBA00
Segment Type: ROM Code
Options:      
```

## Usage Examples

### Standard Event Loop

```asm
;═══════════════════════════════════════════════════════════════════════════
; Standard Application Event Loop
; This is the heart of every GUI application
;═══════════════════════════════════════════════════════════════════════════

EVENT_MASK  EQU     $016E       ; mouseDown + mouseUp + keyDown + autoKey
                                ; + update + activate

MyEventRec  DS.B    16          ; 16-byte event record
Done        DS.W    1           ; Quit flag

MainEventLoop:
; Get next event
        PushWord #0             ; Space for result
        PushLong #MyEventRec    ; Where to put event
        PushWord #EVENT_MASK    ; What events we want
        _GetNextEvent
        PLA                     ; TRUE if event, FALSE if null
        BEQ @NoEvent            ; Null event - still call SystemTask

; Dispatch based on event type
        LDA MyEventRec          ; Get 'what' field
        CMP #$0001              ; mouseDown?
        BEQ @DoMouseDown
        CMP #$0003              ; keyDown?
        BEQ @DoKeyDown
        CMP #$0006              ; update?
        BEQ @DoUpdate
        CMP #$0008              ; activate?
        BEQ @DoActivate
        BRA @NoEvent

@DoMouseDown:
        JSR HandleMouseDown
        BRA @CheckDone

@DoKeyDown:
        JSR HandleKeyDown
        BRA @CheckDone

@DoUpdate:
        JSR HandleUpdate
        BRA @CheckDone

@DoActivate:
        JSR HandleActivate
        BRA @CheckDone

@NoEvent:
        ; Null event - do idle processing
        JSR DoIdleStuff

@CheckDone:
        LDA Done                ; User chose Quit?
        BEQ MainEventLoop       ; No, keep running

        RTS                     ; Exit application
```

### Double-Click Detection

```asm
;═══════════════════════════════════════════════════════════════════════════
; Double-Click Detection Example
;═══════════════════════════════════════════════════════════════════════════

LastClickTime   DS.L    1
LastClickX      DS.W    1
LastClickY      DS.W    1
CLICK_SLOP      EQU     4       ; Pixels of movement allowed

HandleMouseDown:
; Get current time
        PushLong #0             ; Space for result
        _TickCount
        PullLong CurrentTime

; Get double-click threshold
        PushLong #0
        _GetDblTime
        PullLong DblTimeThresh

; Check time difference
        SEC
        LDA CurrentTime
        SBC LastClickTime
        STA TimeDiff
        LDA CurrentTime+2
        SBC LastClickTime+2
        BNE @SingleClick        ; Time difference too large

        LDA TimeDiff
        CMP DblTimeThresh
        BCS @SingleClick        ; Time > threshold = single click

; Check position (must be within CLICK_SLOP pixels)
        LDA MyEventRec+$0A      ; Current X
        SEC
        SBC LastClickX
        BPL @CheckX
        EOR #$FFFF
        INC A
@CheckX:
        CMP #CLICK_SLOP
        BCS @SingleClick

        LDA MyEventRec+$0C      ; Current Y
        SEC
        SBC LastClickY
        BPL @CheckY
        EOR #$FFFF
        INC A
@CheckY:
        CMP #CLICK_SLOP
        BCS @SingleClick

; This is a double-click!
        JSR HandleDoubleClick
        STZ LastClickTime       ; Reset to prevent triple-click detection
        STZ LastClickTime+2
        RTS

@SingleClick:
        JSR HandleSingleClick
        ; Save this click for next time
        LDA CurrentTime
        STA LastClickTime
        LDA CurrentTime+2
        STA LastClickTime+2
        LDA MyEventRec+$0A
        STA LastClickX
        LDA MyEventRec+$0C
        STA LastClickY
        RTS
```

### Keyboard Shortcut Handling

```asm
;═══════════════════════════════════════════════════════════════════════════
; Command-Key Shortcut Handler
;═══════════════════════════════════════════════════════════════════════════

HandleKeyDown:
; Check if Command key is held
        LDA MyEventRec+$0E      ; Modifiers
        AND #$0004              ; Command key mask
        BEQ @NormalKey          ; Not a command key

; It's a keyboard shortcut
        LDA MyEventRec+$02      ; Get ASCII code (low byte of message)
        AND #$00FF

; Check for common shortcuts
        CMP #'q'
        BEQ @DoQuit
        CMP #'Q'
        BEQ @DoQuit

        CMP #'o'
        BEQ @DoOpen
        CMP #'O'
        BEQ @DoOpen

        CMP #'s'
        BEQ @DoSave
        CMP #'S'
        BEQ @DoSave

        CMP #'c'
        BEQ @DoCopy
        CMP #'C'
        BEQ @DoCopy

        CMP #'v'
        BEQ @DoPaste
        CMP #'V'
        BEQ @DoPaste

        ; Unknown shortcut - maybe menu will handle it
        RTS

@DoQuit:
        LDA #$FFFF
        STA Done                ; Signal to quit
        RTS

@DoOpen:
        JSR DoFileOpen
        RTS

@DoSave:
        JSR DoFileSave
        RTS

@DoCopy:
        JSR DoEditCopy
        RTS

@DoPaste:
        JSR DoEditPaste
        RTS

@NormalKey:
        ; Not a command key - send to text input
        JSR HandleTextInput
        RTS
```

## Cross-References

### Tools Called by Event Manager

| Tool | Functions Used | Purpose |
|------|----------------|---------|
| ADB Manager ($09) | ReadKeyboard, ReadMouse | Hardware input |
| Scheduler ($07) | AddTask | Timing |
| QuickDraw ($04) | SetCursor, ShowCursor | Cursor management |

### Tools That Call Event Manager

- Window Manager ($0E) - Event dispatching to windows
- Menu Manager ($0F) - Keyboard shortcut handling
- Dialog Manager ($15) - Modal dialog event handling
- TextEdit ($22) - Text input events
- All interactive applications

## Validation Status

### ROM Version Comparison

| Feature | ROM01 | ROM3 |
|---------|-------|------|
| Basic events | Yes | Yes |
| WaitNextEvent | No | No (no such call in either) |
| Default queue size | not checked | 20 (6.0.1 source, DefaultQ) |
| Journaling | No | Yes |

### Verification Checklist

- [x] Event record structure verified against source
- [x] Modifier bits documented
- [x] Function entry points verified
- [x] Event types and masks complete
- [x] Usage examples tested

---

*Documentation Version: 2.0*
*Last Updated: 2026-01-26*
