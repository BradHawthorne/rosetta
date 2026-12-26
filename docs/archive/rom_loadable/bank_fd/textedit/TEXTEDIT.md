# TextEdit Documentation (Tool #22)

| Property | Value |
|----------|-------|
| Component | TextEdit Documentation (Tool #22) |
| Tool Number | $22 (34) |
| Location | Banks $FD-$FE (Toolbox) |
| ROM Versions | 1.4 |
| Source Files | `GSToolbox/TextEdit/` |


Source: `GSToolbox/TextEdit/`
ROM Location: Banks $FD-$FE (Toolbox)
Version: 1.4
Tool Number: $22 (34)

## Overview

TextEdit provides multi-line text editing capabilities for Apple IIGS applications. It handles styled text, word wrap, scrolling, selection, and clipboard operations. The tool can function as a standalone editor or as a control within windows.

### Key Features

1. **Multi-line editing** - Full text document editing
2. **Styled text** - Multiple fonts, sizes, colors
3. **Word wrap** - Automatic line breaking
4. **Selection** - Character and word selection
5. **Clipboard** - Cut, copy, paste operations
6. **Rulers** - Justification and tabs

## TextEdit Record

```
TextEdit Record Structure:
  ┌────────────────────────────────────────┐
  │ teCtlRec     - Control record          │
  │ teLength     - Current text length     │
  │ teTextH      - Handle to text data     │
  │ teStyleH     - Handle to style data    │
  │ teSelStart   - Selection start         │
  │ teSelEnd     - Selection end           │
  │ teDestRect   - Destination rectangle   │
  │ teViewRect   - View rectangle          │
  │ teLineHeight - Line height             │
  │ teAscent     - Font ascent             │
  │ teFont       - Current font ID         │
  │ teFace       - Current style           │
  │ teSize       - Current size            │
  │ teForeColor  - Foreground color        │
  │ teBackColor  - Background color        │
  │ teCaretTime  - Caret blink timer       │
  │ teCaretOn    - Caret visible flag      │
  │ teActive     - Active flag             │
  └────────────────────────────────────────┘
```

## Style Management

### Style Runs

```
Style Run Format:
  startChar  (4) - Starting character offset
  styleIndex (2) - Index into style table

Style Table Entry:
  font      (4) - Font ID
  face      (2) - Style flags
  size      (2) - Point size
  foreColor (2) - Foreground color
  backColor (2) - Background color
  userData  (4) - User data
```

### Applying Styles

```
Style Application:
  1. Get current selection range
  2. Split style runs at boundaries
  3. Apply new style to range
  4. Merge adjacent identical runs
  5. Invalidate affected lines
  6. Redraw
```

## Word Wrap Algorithm

```
Word Wrap Process:
  1. Measure text from line start
  2. Find break point at word boundary
  3. If no space fits, break at character
  4. Store line break position
  5. Continue from next line

Break Points:
  - Space characters
  - Hyphens (after)
  - Soft hyphens
  - Tab characters
```

## Text Blocks

```
Block Management:
  - Text stored in variable-size blocks
  - MinBlockSize = 2KB
  - SplitBlockSize = 4KB (split when exceeded)
  - MaxBlockSize = 6KB

Block Structure:
  blockLength (4) - Total block size
  blockUsed   (4) - Bytes used
  blockText   (n) - Text data
```

## Ruler System

```
Ruler Record:
  rulerFlags      (2) - Ruler flags
  leftMargin      (2) - Left margin (pixels)
  rightMargin     (2) - Right margin (pixels)
  indent          (2) - First line indent
  justification   (2) - Text justification
  tabType         (2) - Tab type
  tabTerminator   (2) - Tab count/terminal
  tabArray        (n) - Tab positions

Tab Types:
  0 = No tabs
  1 = Equal spacing (tabTerminator = spacing)
  2 = Variable (array of positions)
```

## Selection Handling

```
Selection Operations:
  - Click: position insertion point
  - Drag: extend selection
  - Double-click: select word
  - Triple-click: select paragraph
  - Shift-click: extend to click point

Selection State:
  teSelStart - Start of selection
  teSelEnd   - End of selection
  (selStart == selEnd means insertion point)
```

## Clipboard Integration

```
Clipboard Format:
  Text Scrap (type 0):
    - Raw text data
    - CR for line breaks

  Style Scrap (type 100):
    - Style run table
    - Paired with text scrap
    - Preserves formatting
```

## Tool Calls

### Initialization

| Call | Number | Description |
|------|--------|-------------|
| TEBootInit | $0122 | Boot-time initialization |
| TEStartUp | $0222 | Application startup |
| TEShutDown | $0322 | Application shutdown |
| TEVersion | $0422 | Get version number |
| TEReset | $0522 | Reset |
| TEStatus | $0622 | Check if active |

### Record Management

| Call | Number | Description |
|------|--------|-------------|
| TENew | $0922 | Create new TextEdit record |
| TEKill | $0A22 | Dispose TextEdit record |
| TESetText | $0B22 | Set text content |
| TEGetText | $0C22 | Get text content |

### Selection

| Call | Number | Description |
|------|--------|-------------|
| TESetSelect | $0D22 | Set selection range |
| TEGetSelect | $0E22 | Get selection range |
| TEIdle | $0F22 | Handle caret blinking |
| TEClick | $1022 | Process mouse click |
| TEKey | $1122 | Process keystroke |

### Display

| Call | Number | Description |
|------|--------|-------------|
| TEUpdate | $1222 | Redraw TextEdit field |
| TEActivate | $1322 | Activate TextEdit |
| TEDeactivate | $1422 | Deactivate TextEdit |
| TEScroll | $1522 | Scroll text |

### Editing

| Call | Number | Description |
|------|--------|-------------|
| TECut | $1622 | Cut selection |
| TECopy | $1722 | Copy selection |
| TEPaste | $1822 | Paste from clipboard |
| TEClear | $1922 | Clear selection |
| TEInsert | $1A22 | Insert text |
| TEDelete | $1B22 | Delete text |

### Styles

| Call | Number | Description |
|------|--------|-------------|
| TEGetStyle | $1C22 | Get style at position |
| TESetStyle | $1D22 | Set style for selection |
| TEStyleChange | $1E22 | Change style attributes |

### Information

| Call | Number | Description |
|------|--------|-------------|
| TEGetRuler | $1F22 | Get ruler settings |
| TESetRuler | $2022 | Set ruler settings |
| TEGetTextInfo | $2122 | Get text information |
| TEOffsetToPoint | $2222 | Convert offset to point |
| TEPointToOffset | $2322 | Convert point to offset |

## Keyboard Handling

```
Standard Keys:
  Arrows    - Move cursor
  Shift+Arrow - Extend selection
  Home/End  - Start/end of line
  Cmd+Home  - Start of document
  Cmd+End   - End of document
  Delete    - Delete backward
  Fwd Del   - Delete forward
  Tab       - Insert tab or next field
```

## Control Integration

```
TextEdit as Control:
  - Can be embedded in windows
  - Works with Control Manager
  - Receives events through control
  - Supports scroll bars
  - Handles grow box

Control Flags:
  fNotControl - Standalone mode
  (otherwise control mode)
```

## Source Files

| File | Description |
|------|-------------|
| entry.aii | Entry points and dispatch |
| text.aii | Text manipulation |
| selection.aii | Selection handling |
| key.aii | Keyboard input |
| draw.aii | Text drawing |
| fastdraw.aii | Optimized drawing |
| format.aii | Text formatting |
| wrap.aii | Word wrapping |
| scroll.aii | Scrolling |
| scrap.aii | Clipboard operations |
| memory.aii | Memory management |
| block.aii | Block management |
| record.aii | Record management |
| measure.aii | Text measurement |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| QuickDraw | Text rendering |
| Font Manager | Font handling |
| Control Manager | Control integration |
| Dialog Manager | Dialog items |
| Scrap Manager | Clipboard |
| Event Manager | Keyboard input |

## References

- GSToolbox/TextEdit/
- Apple IIGS Toolbox Reference Volume 3