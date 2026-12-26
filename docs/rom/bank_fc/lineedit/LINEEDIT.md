# LineEdit Documentation (Tool #20/$14)

| Property | Value |
|----------|-------|
| Component | LineEdit Documentation (Tool #20/$14) |
| Tool Number | $14 (20) |
| Location | Bank $FC |
| Address Range | $FC5000 - $FC5FFF |
| Size | 4,096 bytes |
| ROM Versions | 3.04 |
| Source Files | `GSToolbox/LineEdit/` |


> **Note:** This file contains ROM-level details. For the complete unified documentation, see [docs/api/toolbox/LINEEDIT.md](../../../api/toolbox/LINEEDIT.md).

Source: `GSToolbox/LineEdit/`
ROM Location: Banks $FD-$FE (Toolbox)
Version: 3.04
Tool Number: $14 (20)

## Overview

LineEdit provides single-line text editing capabilities for Apple IIGS applications. It handles text input, cursor positioning, selection, and clipboard operations for simple text fields. LineEdit is commonly used in dialog boxes for name entry, file names, and other single-line input.

### Key Features

1. **Single-line editing** - Limited to one line of text
2. **Selection** - Character and word selection
3. **Clipboard** - Cut, copy, paste via Scrap Manager
4. **Password mode** - Character masking for secure input
5. **Justification** - Left, center, right alignment
6. **Horizontal scrolling** - For text longer than view area

## LineEdit Record

```
LineEdit Record ($3C bytes):
  ┌────────────────────────────────────────┐
  │ leLineHandle  (4) - Text data handle   │
  │ leLength      (2) - Current length     │
  │ leMaxLength   (2) - Maximum length     │
  │ leDestRect    (8) - Destination rect   │
  │ leViewRect    (8) - View rectangle     │
  │ lePort        (4) - GrafPort pointer   │
  │ leLineHite    (2) - Line height        │
  │ leBaseHite    (2) - Baseline height    │
  │ leSelStart    (2) - Selection start    │
  │ leSelEnd      (2) - Selection end      │
  │ leActFlg      (2) - Active flag        │
  │ leCarAct      (2) - Caret active       │
  │ leCarOn       (2) - Caret visible      │
  │ leCarTime     (4) - Blink timer        │
  │ leHiliteHook  (4) - Highlight hook     │
  │ leCaretHook   (4) - Caret hook         │
  │ leJust        (2) - Justification      │
  │ lePWChar      (2) - Password char      │
  │ leHScrollPos  (2) - Scroll position    │
  └────────────────────────────────────────┘
```

## Text Storage

```
Text Handle:
  - Relocatable handle to text data
  - Null-terminated string
  - Maximum 256 characters
  - Resized as needed
```

## Selection Model

```
Selection States:
  leSelStart == leSelEnd:
    Insertion point (caret position)

  leSelStart < leSelEnd:
    Selected range (highlighted text)

Selection Operations:
  - Click: Position insertion point
  - Drag: Create/extend selection
  - Double-click: Select word
  - Shift-click: Extend selection
```

## Caret Blinking

```
Caret Management:
  - LEIdle must be called regularly
  - leCarTime tracks blink timing
  - 32 ticks (0.5 sec) blink rate
  - leCarOn tracks visibility state
  - leCarAct indicates caret enabled
```

## Password Mode

```
Password Entry:
  lePWChar field:
    0     = Normal display
    $D7   = Diamond character
    other = Custom mask character

  Behavior:
    - All typed characters display as lePWChar
    - Actual text stored normally
    - Selection still works
    - Copy may be disabled
```

## Justification

```
Text Alignment:
  0      = Left justified (default)
  1      = Center justified
  $FFFF  = Right justified

  Affects:
    - Text drawing position
    - Cursor placement
    - Selection display
```

## Horizontal Scrolling

```
Auto-Scroll:
  - Text wider than view scrolls
  - leHScrollPos tracks offset
  - Scrolls to keep cursor visible
  - Scrolls during selection
```

## Tool Calls

### Initialization

| Call | Number | Description |
|------|--------|-------------|
| LEBootInit | $0114 | Boot-time initialization |
| LEStartUp | $0214 | Application startup |
| LEShutDown | $0314 | Application shutdown |
| LEVersion | $0414 | Get version ($0304) |
| LEReset | $0514 | Reset |
| LEStatus | $0614 | Check if active |

### Record Management

| Call | Number | Description |
|------|--------|-------------|
| LENew | $0914 | Create new LineEdit |
| LEDispose | $0A14 | Dispose LineEdit |
| LEGetInfo | $0B14 | Get record info |
| LESetInfo | $0C14 | Set record info |

### Text Operations

| Call | Number | Description |
|------|--------|-------------|
| LEInsert | $0D14 | Insert text |
| LEDelete | $0E14 | Delete selected text |
| LESetText | $0F14 | Replace all text |
| LEGetText | $1014 | Get text content |
| LEGetTextHand | $1114 | Get text handle |

### Selection

| Call | Number | Description |
|------|--------|-------------|
| LESetSelect | $1214 | Set selection range |
| LEIdle | $1314 | Handle caret blinking |
| LEClick | $1414 | Process mouse click |
| LEKey | $1514 | Process keystroke |

### Display

| Call | Number | Description |
|------|--------|-------------|
| LEUpdate | $1614 | Redraw LineEdit |
| LEActivate | $1714 | Activate LineEdit |
| LEDeactivate | $1814 | Deactivate LineEdit |
| LESetJust | $1914 | Set justification |

### Clipboard

| Call | Number | Description |
|------|--------|-------------|
| LECut | $1A14 | Cut to clipboard |
| LECopy | $1B14 | Copy to clipboard |
| LEPaste | $1C14 | Paste from clipboard |

## Keyboard Handling

```
Standard Keys:
  Left Arrow    - Move cursor left
  Right Arrow   - Move cursor right
  Cmd+Left      - Start of line
  Cmd+Right     - End of line
  Delete        - Delete character before cursor
  Forward Del   - Delete character after cursor
  Cmd+X         - Cut
  Cmd+C         - Copy
  Cmd+V         - Paste
  Cmd+A         - Select All

Shift Modifiers:
  Shift+Arrow   - Extend selection
  Shift+Click   - Extend to click point
```

## Clipboard Integration

```
Text Scrap (type 0):
  LECut:
    1. Copy selection to scrap
    2. Delete selected text
    3. Update display

  LECopy:
    1. Copy selection to scrap
    2. Text unchanged

  LEPaste:
    1. Get text from scrap
    2. Delete current selection
    3. Insert scrap text
    4. Position cursor after
```

## Hook Procedures

### Highlight Hook

```
Custom Highlight:
  - Called instead of default XOR
  - Receives rectangle and state
  - Can use custom colors
  - Set leHiliteHook to procedure address
```

### Caret Hook

```
Custom Caret:
  - Called for caret draw/erase
  - Receives position and show flag
  - Can draw custom cursor
  - Set leCaretHook to procedure address
```

## Control Integration

```
LineEdit as Control:
  - Dialog Manager uses LineEdit
  - Embedded in edit text items
  - Receives events through control
  - Handles Tab key navigation
```

## Source Files

| File | Description |
|------|-------------|
| le.asm | LineEdit implementation |
| LineEditEquates.asm | Equates and structures |
| lineeditproc.asm | LineEdit defProc |
| common.asm | Common routines |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| Dialog Manager | Edit fields in dialogs |
| Control Manager | LineEdit as control |
| Scrap Manager | Clipboard operations |
| Event Manager | Keyboard/mouse input |
| QuickDraw | Text rendering |

## References

- GSToolbox/LineEdit/
- Apple IIGS Toolbox Reference Volume 2