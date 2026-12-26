# LineEdit Component Documentation

## Overview

| Property | Value |
|----------|-------|
| Component | LineEdit |
| Tool Number | $14 |
| Location | Bank $FC |
| ROM Versions | ROM01, ROM3 |
## Historical Context: The Evolution of Text Input

### Before GUI Text Fields: Line Editing on Terminals

Early computers had no concept of "text fields" - users typed commands that were echoed to a printer or CRT:

```
Text Input Evolution:
┌─────────────────────────────────────────────────────────────────────────┐
│                      COMMAND LINE ERA (1960s-1970s)                     │
│                                                                         │
│  Teletype/Terminal Input:                                               │
│  ┌─────────────────────────────────────────────────────────────────┐   │
│  │  > LOAD MYPROGRAM█                                               │   │
│  │                   ↑                                              │   │
│  │                   Cursor (or none - just printing head)         │   │
│  │                                                                  │   │
│  │  Editing: Backspace destroyed characters physically             │   │
│  │           No cursor movement - retype entire line               │   │
│  │           CTRL+U to cancel line, start over                     │   │
│  │           Line submitted when RETURN pressed                     │   │
│  └─────────────────────────────────────────────────────────────────┘   │
│                                                                         │
│  "Corrections" Required Retyping:                                      │
│  ┌─────────────────────────────────────────────────────────────────┐   │
│  │  User types:  LAOD MYPROGRAM                                    │   │
│  │  Oops!        ^^^^                                              │   │
│  │  Options:     1. Press RETURN, get error, retype everything     │   │
│  │               2. Cancel (^U), retype "LOAD MYPROGRAM"          │   │
│  │  No way to:   Move cursor back and fix "LAOD" to "LOAD"        │   │
│  └─────────────────────────────────────────────────────────────────┘   │
└─────────────────────────────────────────────────────────────────────────┘
```

### The Screen Editor Revolution

CRT terminals with addressable cursors enabled screen-based editing:

```
Full-Screen Editors (1970s-1980s):
┌─────────────────────────────────────────────────────────────────────────┐
│                        VI / EMACS / WORDSTAR                           │
│                                                                         │
│  ┌─────────────────────────────────────────────────────────────────┐   │
│  │  The quick brown fox jumps over the lazy dog.                   │   │
│  │              ↑                                                   │   │
│  │              Cursor can move anywhere!                          │   │
│  │                                                                  │   │
│  │  New capabilities:                                              │   │
│  │  • Arrow keys to move cursor                                    │   │
│  │  • Insert text at cursor position                               │   │
│  │  • Delete characters without retyping                           │   │
│  │  • Search and replace                                           │   │
│  │                                                                  │   │
│  │  But still: keyboard commands only                              │   │
│  │             No mouse, no selection highlighting                  │   │
│  │             Modal editors (vi insert mode vs command mode)      │   │
│  └─────────────────────────────────────────────────────────────────┘   │
└─────────────────────────────────────────────────────────────────────────┘
```

### The Macintosh Text Field Paradigm (1984)

The Mac introduced direct manipulation text editing that LineEdit implements:

```
GUI Text Field Innovation:
┌─────────────────────────────────────────────────────────────────────────┐
│                    MACINTOSH TEXT EDITING MODEL                         │
│                                                                         │
│  Key Innovations:                                                       │
│  ┌─────────────────────────────────────────────────────────────────┐   │
│  │                                                                  │   │
│  │  1. BLINKING CARET (Insertion Point)                            │   │
│  │     ┌──────────────────────────────────────────────┐            │   │
│  │     │ The quick│brown fox                          │            │   │
│  │     └──────────────────────────────────────────────┘            │   │
│  │               ↑                                                  │   │
│  │               Blinking vertical bar shows where typing goes     │   │
│  │                                                                  │   │
│  │  2. MOUSE-BASED SELECTION                                       │   │
│  │     ┌──────────────────────────────────────────────┐            │   │
│  │     │ The █████ brown fox                          │            │   │
│  │     └──────────────────────────────────────────────┘            │   │
│  │         ↑↑↑↑↑                                                   │   │
│  │         Click-drag to select, highlighted in inverse            │   │
│  │                                                                  │   │
│  │  3. SELECTION ACTIONS                                           │   │
│  │     • Type to replace selection                                 │   │
│  │     • Cut (⌘X) / Copy (⌘C) / Paste (⌘V)                       │   │
│  │     • Delete key removes selection                              │   │
│  │                                                                  │   │
│  │  4. DOUBLE/TRIPLE CLICK                                         │   │
│  │     • Double-click: select word                                 │   │
│  │     • Triple-click: select all (or line in multi-line)         │   │
│  │                                                                  │   │
│  │  5. SHIFT-CLICK: Extend selection                               │   │
│  │     • Click to place caret, shift-click to extend              │   │
│  │                                                                  │   │
│  └─────────────────────────────────────────────────────────────────┘   │
│                                                                         │
│  This model became the universal standard for all GUIs               │
│  (Windows, X11, mobile devices, web browsers - all copied it)        │
└─────────────────────────────────────────────────────────────────────────┘
```

### Why LineEdit (Not Full TextEdit)?

```
LineEdit vs TextEdit Comparison:
┌─────────────────────────────────────────────────────────────────────────┐
│                                                                         │
│  LINEEDIT ($14):                    TEXTEDIT ($22):                     │
│  ┌─────────────────────┐           ┌─────────────────────────────────┐ │
│  │ Single line only    │           │ Multi-line, word wrap           │ │
│  │ Max 256 characters  │           │ Unlimited text length            │ │
│  │ Horizontal scroll   │           │ Multiple paragraphs              │ │
│  │ Small memory (60B)  │           │ Styled text (fonts, colors)     │ │
│  │ Fast, simple        │           │ Complex, feature-rich            │ │
│  └─────────────────────┘           └─────────────────────────────────┘ │
│                                                                         │
│  Use Cases:                                                             │
│  ┌─────────────────────────────────────────────────────────────────┐   │
│  │  LineEdit:                    TextEdit:                         │   │
│  │  • Dialog text fields         • Word processor documents        │   │
│  │  • File name entry            • Email composition               │   │
│  │  • Search boxes               • Source code editing             │   │
│  │  • Calculator input           • Multi-line comments             │   │
│  │  • Password fields            • Rich text formatting            │   │
│  └─────────────────────────────────────────────────────────────────┘   │
│                                                                         │
│  LineEdit is the building block for Dialog Manager's EditText items   │
└─────────────────────────────────────────────────────────────────────────┘
```

## Purpose

LineEdit provides single-line text editing capabilities:
- Text input and editing in a single line
- Selection handling (click, double-click, triple-click)
- Cut, copy, paste operations via Scrap Manager
- Caret (insertion point) management with blinking
- Text justification (left, right, center)
- Password character masking (displays bullets/diamonds)
- Horizontal scrolling for text longer than visible area

## Architecture

### LineEdit Record Structure

```
LERecord Layout (60 bytes):
┌─────────────────────────────────────────────────────────────────────────┐
│  Offset  Size  Name          Description                                │
├─────────────────────────────────────────────────────────────────────────┤
│  $00     4     leLineHandle  Handle to text data (relocatable)         │
│  $04     2     leLength      Current text length (0-255)               │
│  $06     2     leMaxLength   Maximum allowed characters (1-256)        │
├─────────────────────────────────────────────────────────────────────────┤
│  $08     8     leDestRect    Destination rectangle for text drawing    │
│                              ┌───────────────────────────────────────┐ │
│                              │ +0: y1 (top)     +2: x1 (left)        │ │
│                              │ +4: y2 (bottom)  +6: x2 (right)       │ │
│                              └───────────────────────────────────────┘ │
│  $10     8     leViewRect    View (clipping) rectangle                 │
│                              Visible area - may be smaller than dest   │
├─────────────────────────────────────────────────────────────────────────┤
│  $18     4     lePort        Associated GrafPort pointer               │
│  $1C     2     leLineHite    Line height in pixels (from font)         │
│  $1E     2     leBaseHite    Baseline offset from top                  │
├─────────────────────────────────────────────────────────────────────────┤
│  $20     2     leSelStart    Selection start character offset          │
│  $22     2     leSelEnd      Selection end character offset            │
│                              (If equal, no selection - just caret)     │
│  $24     2     leActFlg      Active flag (0=inactive, 1=active)        │
│  $26     2     leCarAct      Caret active (field has focus)            │
│  $28     2     leCarOn       Caret currently visible (blink state)     │
│  $2A     4     leCarTime     Tick count for next blink toggle          │
├─────────────────────────────────────────────────────────────────────────┤
│  $2E     4     leHiliteHook  Custom highlight drawing procedure        │
│  $32     4     leCaretHook   Custom caret drawing procedure            │
│  $36     2     leJust        Justification (0=left, 1=right, -1=ctr)  │
│  $38     2     lePWChar      Password character (0=show text, else ◆) │
│  $3A     2     leHScrollPos  Horizontal scroll offset in pixels        │
└─────────────────────────────────────────────────────────────────────────┘

Total: $3C = 60 bytes
```

### Caret Blinking Mechanism

```
Caret Blink State Machine:
┌─────────────────────────────────────────────────────────────────────────┐
│                         CARET BLINKING LOGIC                           │
│                                                                         │
│               ┌─────────────────────────────────────┐                  │
│               │         LEIdle() called             │                  │
│               └────────────────┬────────────────────┘                  │
│                                │                                        │
│                                ▼                                        │
│               ┌─────────────────────────────────────┐                  │
│               │   Field active? (leActFlg=1)        │                  │
│               └────────────────┬────────────────────┘                  │
│                     NO │              │ YES                            │
│                        ▼              ▼                                 │
│                    [return]  ┌─────────────────────┐                   │
│                              │ Selection exists?   │                   │
│                              │ (leSelStart≠leSelEnd)                   │
│                              └────────┬────────────┘                   │
│                           YES │              │ NO                       │
│                               ▼              ▼                          │
│                           [return]   ┌─────────────────────┐           │
│                           (no caret  │ TickCount > leCarTime?          │
│                            during    └────────────────────┬─┘          │
│                            selection)              NO │  │ YES         │
│                                                      ▼   ▼              │
│                                                 [return] Toggle carOn  │
│                                                          Draw/Erase    │
│                                                          caret         │
│                                                          leCarTime =   │
│                                                          TickCount+32  │
│                                                                         │
│  Blink rate: ~32 ticks = ~0.5 seconds (60 ticks/second)               │
└─────────────────────────────────────────────────────────────────────────┘
```

### Selection Model

```
Selection and Caret Behavior:
┌─────────────────────────────────────────────────────────────────────────┐
│                                                                         │
│  No Selection (caret only):                                            │
│  leSelStart = leSelEnd = 5                                             │
│  ┌─────────────────────────────────────────────────────────────────┐   │
│  │  H e l l o│  W o r l d                                          │   │
│  │  0 1 2 3 4 5 6 7 8 9 10 11                                      │   │
│  │           ↑                                                      │   │
│  │           Blinking caret between 'o' and ' '                    │   │
│  └─────────────────────────────────────────────────────────────────┘   │
│                                                                         │
│  With Selection:                                                        │
│  leSelStart = 6, leSelEnd = 11                                         │
│  ┌─────────────────────────────────────────────────────────────────┐   │
│  │  H e l l o   █████████████                                      │   │
│  │  0 1 2 3 4 5 6 7 8 9 10 11                                      │   │
│  │              ↑←─────────→↑                                       │   │
│  │              start        end                                    │   │
│  │              "World" is highlighted (inverse video)              │   │
│  │              No blinking caret - selection visible instead       │   │
│  └─────────────────────────────────────────────────────────────────┘   │
│                                                                         │
│  Click Actions:                                                         │
│  ┌──────────────────────────────────────────────────────────────────┐  │
│  │  Action              Result                                      │  │
│  │  ─────────────────   ─────────────────────────────────────────  │  │
│  │  Click               Position caret at click point               │  │
│  │  Click + Drag        Select range of characters                  │  │
│  │  Shift + Click       Extend selection from current caret         │  │
│  │  Double-click        Select word containing click point          │  │
│  │  Triple-click        Select entire line (all text)              │  │
│  └──────────────────────────────────────────────────────────────────┘  │
└─────────────────────────────────────────────────────────────────────────┘
```

## Entry Points

| Address | Name | Purpose |
|---------|------|---------|
| $E11400 | LE_DISPATCH | LineEdit dispatch vector |

## Function Reference

### Standard Tool Functions

| Function | Number | Description |
|----------|--------|-------------|
| LEBootInit | $0114 | Boot-time initialization |
| LEStartUp | $0214 | Start LineEdit |
| LEShutDown | $0314 | Shut down LineEdit |
| LEVersion | $0414 | Get version number |
| LEReset | $0514 | Reset LineEdit |
| LEStatus | $0614 | Get LineEdit status |

### LEStartUp ($0214) - Initialize LineEdit

```
Stack Frame (LEStartUp $0214):
┌─────────────────────────────────────────────────────────────────────────┐
│  Previous Contents                                                      │
├─────────────────────────────────────────────────────────────────────────┤
│  Direct Page Address (Word) │ SP+08  │ DP workspace for LineEdit       │
├─────────────────────────────────────────────────────────────────────────┤
│  User ID (Word)             │ SP+06  │ Memory Manager user ID          │
├─────────────────────────────────────────────────────────────────────────┤
│  Return Address (3 bytes)   │ SP+03  │                                  │
├─────────────────────────────────────────────────────────────────────────┤
│  ► SP points here                                                       │
└─────────────────────────────────────────────────────────────────────────┘

Prerequisites: Memory Manager, QuickDraw must be started
```

### Field Creation and Disposal

#### LENew ($0914) - Create LineEdit Field

```
Stack Frame (LENew $0914):
┌─────────────────────────────────────────────────────────────────────────┐
│  Previous Contents                                                      │
├─────────────────────────────────────────────────────────────────────────┤
│  Result: LEHandle (Long)    │ SP+18  │ ◄ OUTPUT: handle to LERecord    │
├─────────────────────────────────────────────────────────────────────────┤
│  GrafPort Pointer (Long)    │ SP+14  │ Port for drawing                │
├─────────────────────────────────────────────────────────────────────────┤
│  Max Length (Word)          │ SP+12  │ Maximum characters (1-256)      │
├─────────────────────────────────────────────────────────────────────────┤
│  View Rect Pointer (Long)   │ SP+0E  │ Clipping rectangle              │
├─────────────────────────────────────────────────────────────────────────┤
│  Dest Rect Pointer (Long)   │ SP+0A  │ Text drawing area               │
├─────────────────────────────────────────────────────────────────────────┤
│  Return Address (3 bytes)   │ SP+03  │                                  │
├─────────────────────────────────────────────────────────────────────────┤
│  ► SP points here                                                       │
└─────────────────────────────────────────────────────────────────────────┘

Rectangles:
  DestRect = where text is drawn (can be wider than visible)
  ViewRect = visible/clipping area (usually same as or inside DestRect)
```

#### LEDispose ($0A14) - Destroy LineEdit Field

```
Stack Frame (LEDispose $0A14):
┌─────────────────────────────────────────────────────────────────────────┐
│  Previous Contents                                                      │
├─────────────────────────────────────────────────────────────────────────┤
│  LEHandle (Long)            │ SP+06  │ Handle from LENew                │
├─────────────────────────────────────────────────────────────────────────┤
│  Return Address (3 bytes)   │ SP+03  │                                  │
├─────────────────────────────────────────────────────────────────────────┤
│  ► SP points here                                                       │
└─────────────────────────────────────────────────────────────────────────┘

Disposes LERecord and its text handle
```

### Text Manipulation

#### LESetText ($0B14) - Set Field Contents

```
Stack Frame (LESetText $0B14):
┌─────────────────────────────────────────────────────────────────────────┐
│  Previous Contents                                                      │
├─────────────────────────────────────────────────────────────────────────┤
│  Text Length (Word)         │ SP+10  │ Number of characters            │
├─────────────────────────────────────────────────────────────────────────┤
│  Text Pointer (Long)        │ SP+0C  │ Pointer to text data            │
├─────────────────────────────────────────────────────────────────────────┤
│  LEHandle (Long)            │ SP+06  │ Target field                    │
├─────────────────────────────────────────────────────────────────────────┤
│  Return Address (3 bytes)   │ SP+03  │                                  │
├─────────────────────────────────────────────────────────────────────────┤
│  ► SP points here                                                       │
└─────────────────────────────────────────────────────────────────────────┘

Replaces entire field contents, resets selection to end
```

#### LEInsert ($1614) - Insert Text at Caret

```
Stack Frame (LEInsert $1614):
┌─────────────────────────────────────────────────────────────────────────┐
│  Previous Contents                                                      │
├─────────────────────────────────────────────────────────────────────────┤
│  Text Length (Word)         │ SP+10  │ Characters to insert            │
├─────────────────────────────────────────────────────────────────────────┤
│  Text Pointer (Long)        │ SP+0C  │ Text to insert                  │
├─────────────────────────────────────────────────────────────────────────┤
│  LEHandle (Long)            │ SP+06  │ Target field                    │
├─────────────────────────────────────────────────────────────────────────┤
│  Return Address (3 bytes)   │ SP+03  │                                  │
├─────────────────────────────────────────────────────────────────────────┤
│  ► SP points here                                                       │
└─────────────────────────────────────────────────────────────────────────┘

If selection exists, replaces selection
If no selection, inserts at caret position
```

### Event Handling

#### LEClick ($0D14) - Handle Mouse Click

```
Stack Frame (LEClick $0D14):
┌─────────────────────────────────────────────────────────────────────────┐
│  Previous Contents                                                      │
├─────────────────────────────────────────────────────────────────────────┤
│  Event Record Ptr (Long)    │ SP+12  │ For multi-click detection       │
├─────────────────────────────────────────────────────────────────────────┤
│  Modifiers (Word)           │ SP+10  │ Shift/Option/Command keys       │
├─────────────────────────────────────────────────────────────────────────┤
│  Point (Long)               │ SP+0C  │ Mouse location (local coords)   │
├─────────────────────────────────────────────────────────────────────────┤
│  LEHandle (Long)            │ SP+06  │ Target field                    │
├─────────────────────────────────────────────────────────────────────────┤
│  Return Address (3 bytes)   │ SP+03  │                                  │
├─────────────────────────────────────────────────────────────────────────┤
│  ► SP points here                                                       │
└─────────────────────────────────────────────────────────────────────────┘

Handles:
  • Single click - position caret
  • Double click - select word
  • Triple click - select all
  • Shift+click - extend selection
  • Click+drag - select range (tracks mouse until release)
```

#### LEKey ($1114) - Handle Keystroke

```
Stack Frame (LEKey $1114):
┌─────────────────────────────────────────────────────────────────────────┐
│  Previous Contents                                                      │
├─────────────────────────────────────────────────────────────────────────┤
│  Event Record Ptr (Long)    │ SP+10  │ Full event info                 │
├─────────────────────────────────────────────────────────────────────────┤
│  Modifiers (Word)           │ SP+0E  │ Modifier keys                   │
├─────────────────────────────────────────────────────────────────────────┤
│  Character (Word)           │ SP+0C  │ Character code (low byte)       │
├─────────────────────────────────────────────────────────────────────────┤
│  LEHandle (Long)            │ SP+06  │ Target field                    │
├─────────────────────────────────────────────────────────────────────────┤
│  Return Address (3 bytes)   │ SP+03  │                                  │
├─────────────────────────────────────────────────────────────────────────┤
│  ► SP points here                                                       │
└─────────────────────────────────────────────────────────────────────────┘

Key handling:
  • Printable char: insert (replace selection if any)
  • Backspace ($08): delete before caret
  • Delete ($7F): delete after caret (or selection)
  • Left arrow ($1C): move caret left
  • Right arrow ($1D): move caret right
  • Home: move to start
  • End: move to end
```

### Clipboard Operations

```
Edit Menu Functions:
┌─────────────────────────────────────────────────────────────────────────┐
│  Function        Number   Description                                   │
├─────────────────────────────────────────────────────────────────────────┤
│  LECut           $1214    Cut selection to LineEdit scrap              │
│  LECopy          $1314    Copy selection to LineEdit scrap             │
│  LEPaste         $1414    Paste from LineEdit scrap                    │
│  LEDelete        $1514    Delete selection (no clipboard)              │
│  LEFromScrap     $1E14    Load LE scrap from Desk Scrap                │
│  LEToScrap       $1F14    Save LE scrap to Desk Scrap                  │
│  LEGetScrapLen   $1D14    Get LineEdit scrap length                    │
└─────────────────────────────────────────────────────────────────────────┘

LineEdit maintains its own internal scrap, separate from the
system-wide Desk Scrap. Use LEFromScrap/LEToScrap to sync.

Typical Edit Menu Implementation:
  Cut:   LECut, then LEToScrap
  Copy:  LECopy, then LEToScrap
  Paste: LEFromScrap, then LEPaste
```

### Display Functions

| Function | Number | Description |
|----------|--------|-------------|
| LEUpdate | $1714 | Redraw field contents |
| LETextBox | $1814 | Draw static text in rectangle |
| LETextBox2 | $1914 | Enhanced text box with justification |
| LEIdle | $0C14 | Handle caret blinking |
| LEActivate | $1114 | Show caret, enable editing |
| LEDeactivate | $1214 | Hide caret, disable editing |

### Justification Constants

| Value | Constant | Description |
|-------|----------|-------------|
| 0 | leftJust | Left-aligned (default) |
| 1 | rightJust | Right-aligned |
| -1 | centerJust | Center-aligned |

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $0000 | noError | Success |
| $1401 | InitErr | Duplicate initialization |
| $1402 | ResetErr | Cannot reset LineEdit |
| $1403 | ActiveErr | LineEdit not active |
| $1404 | DSErr | Desk scrap too large |

## Source Correlation

### Source Files

| File | Content |
|------|---------|
| `(GS/OS toolbox source)` | Main LineEdit code (114KB) |
| `(GS/OS toolbox source)` | Edit procedures (26KB) |
| `(GS/OS toolbox source)` | Common strip routines |
| `(GS/OS toolbox source)` | Equates and data structures |

### Version History

```
From source comments:
- V1.0 August 1986 - Cheryl Ewy (initial implementation)
- V2.1 May 1988 - Bug fixes
- V2.3 (ROM3) - Performance improvements
- V3.04 (1 Apr 93) - Final ROM version
```

## Usage Examples

### Creating and Initializing a Text Field

```asm
;=============================================================================
; Create a LineEdit field for user text input
;=============================================================================
CreateTextField:
        ; Create the LineEdit record
        pha                             ; Space for result handle
        pha
        PushLong MyWindowPort           ; GrafPort for drawing
        PushWord #80                    ; Max 80 characters
        PushLong #ViewRect              ; Visible clipping area
        PushLong #DestRect              ; Full text drawing area
        _LENew
        pla                             ; Handle low
        sta MyLEHandle
        pla                             ; Handle high
        sta MyLEHandle+2
        bcs @error

        ; Set initial text
        PushWord #InitTextLen
        PushLong #InitText
        PushLong MyLEHandle
        _LESetText

        ; Activate the field (show caret)
        PushLong MyLEHandle
        _LEActivate

        ; Draw initial state
        PushLong MyLEHandle
        _LEUpdate

        rts

@error: rts

DestRect:   dw 100, 50, 114, 250        ; y1, x1, y2, x2
ViewRect:   dw 100, 50, 114, 250        ; Same for no scrolling
InitText:   dc c'Hello World'
InitTextLen: equ *-InitText
MyLEHandle: ds 4
```

### Event Loop Integration

```asm
;=============================================================================
; Handle events for a LineEdit field
;=============================================================================
EventLoop:
        ; Blink caret during idle time
        PushLong MyLEHandle
        _LEIdle

        ; Get next event
        pha                             ; Space for result
        PushWord #$FFFF                 ; All event types
        PushLong #EventRecord
        _GetNextEvent
        pla
        beq EventLoop                   ; No event

        ; Dispatch on event type
        lda EventWhat
        cmp #mouseDown
        beq @handleClick
        cmp #keyDown
        beq @handleKey
        cmp #updateEvt
        beq @handleUpdate
        cmp #activateEvt
        beq @handleActivate
        bra EventLoop

@handleClick:
        ; Is click in our field? (check against ViewRect)
        ; ... point-in-rect test ...

        PushLong #EventRecord           ; Full event record
        PushWord EventModifiers         ; Shift, etc.
        PushLong EventWhere             ; Mouse point
        PushLong MyLEHandle
        _LEClick
        bra EventLoop

@handleKey:
        ; Check for Command-key shortcuts first
        lda EventModifiers
        and #$0100                      ; Command key?
        beq @normalKey

        ; Command-X/C/V for Cut/Copy/Paste
        lda EventMessage
        and #$FF
        cmp #'x'
        beq @doCut
        cmp #'c'
        beq @doCopy
        cmp #'v'
        beq @doPaste
        bra EventLoop

@normalKey:
        PushLong #EventRecord
        PushWord EventModifiers
        PushWord EventMessage           ; Character in low byte
        PushLong MyLEHandle
        _LEKey
        bra EventLoop

@handleUpdate:
        ; Redraw field during update event
        ; ... BeginUpdate, drawing, EndUpdate ...
        PushLong MyLEHandle
        _LEUpdate
        bra EventLoop

@handleActivate:
        ; Field gained/lost focus
        lda EventModifiers
        and #1                          ; Bit 0 = activate
        beq @deactivate

        PushLong MyLEHandle
        _LEActivate
        bra EventLoop

@deactivate:
        PushLong MyLEHandle
        _LEDeactivate
        bra EventLoop

@doCut:
        PushLong MyLEHandle
        _LECut
        PushLong MyLEHandle
        _LEToScrap                      ; Copy to system clipboard
        bra EventLoop

@doCopy:
        PushLong MyLEHandle
        _LECopy
        PushLong MyLEHandle
        _LEToScrap
        bra EventLoop

@doPaste:
        PushLong MyLEHandle
        _LEFromScrap                    ; Load from system clipboard
        PushLong MyLEHandle
        _LEPaste
        bra EventLoop
```

### Getting Field Contents

```asm
;=============================================================================
; Retrieve text from LineEdit field
;=============================================================================
GetFieldText:
        ; Get text handle
        pha                             ; Space for handle
        pha
        PushLong MyLEHandle
        _LEGetTextHand
        pla
        sta TextHandle
        pla
        sta TextHandle+2

        ; Get text length
        pha                             ; Space for length
        PushLong MyLEHandle
        _LEGetTextLen
        pla
        sta TextLength

        ; Lock handle and copy text
        lda TextHandle+2
        pha
        lda TextHandle
        pha
        _HLock                          ; Lock handle for access

        ; Dereference handle to get pointer
        ldy #2
        lda [TextHandle]
        sta TextPtr
        lda [TextHandle],y
        sta TextPtr+2

        ; Copy TextLength bytes from TextPtr to our buffer
        ; ... copy loop ...

        ; Unlock handle
        PushLong TextHandle
        _HUnlock

        rts

TextHandle:     ds 4
TextLength:     ds 2
TextPtr:        ds 4
```

### Password Field (Masked Input)

```asm
;=============================================================================
; Create a password field showing diamonds instead of text
;=============================================================================
CreatePasswordField:
        ; Create field normally
        pha
        pha
        PushLong MyPort
        PushWord #32                    ; Max 32 char password
        PushLong #PasswordViewRect
        PushLong #PasswordDestRect
        _LENew
        pla
        sta PasswordLEHandle
        pla
        sta PasswordLEHandle+2
        bcs @error

        ; Get pointer to LERecord
        ldy #2
        lda [PasswordLEHandle]
        sta RecPtr
        lda [PasswordLEHandle],y
        sta RecPtr+2

        ; Set password character (offset $38 = lePWChar)
        ; $D7 = ◆ diamond character
        lda #$00D7
        ldy #$38
        sta [RecPtr],y

        rts

@error: rts

PasswordLEHandle:   ds 4
RecPtr:             ds 4
PasswordViewRect:   dw 120, 50, 134, 200
PasswordDestRect:   dw 120, 50, 134, 200
```

## Cross-References

### Calls Made (External)

| Target | Purpose |
|--------|---------|
| Memory Manager ($02) | Text handle allocation and management |
| QuickDraw ($04) | Text drawing, selection highlighting |
| Scrap Manager ($16) | Clipboard sync (LEFromScrap/LEToScrap) |
| Event Manager ($06) | Multi-click detection timing |

### Tools That Use LineEdit

- **Dialog Manager ($15)** - EditText items use LineEdit internally
- **Control Manager ($10)** - EditText controls
- **Finder** - File naming, search boxes
- **All applications** - Any single-line text input

---
*Documentation Version: 2.0*
*Last Updated: 2026-01-26*
