# TextEdit Tool ($22)

## Overview

| Property | Value |
|----------|-------|
| Tool Number | $22 (34 decimal) |
| Tool Name | TextEdit |
| Version | $0104 (System 6.0.1) |
| Introduced | System 5.0 |
| Memory | Loadable Tool |
| Source | `GSToolbox/TextEdit/` |

## Purpose

TextEdit provides sophisticated multi-style text editing capabilities for the Apple IIGS. It manages complex text documents with multiple fonts, sizes, colors, and paragraph formatting. TextEdit operates as a control, integrating seamlessly with the Window Manager and handling all aspects of text display, editing, selection, scrolling, and clipboard operations.

## Historical Context

TextEdit was developed by Dave Good at Apple as "GSTextEdit" and released with System 5.0 in 1989. It represented a major advancement over the simple LineEdit tool, providing:

- Multiple fonts and styles within a single document
- Paragraph formatting with rulers
- Word wrap with custom break points
- Smart cut and paste
- International text support

The design goals emphasized performance: 50ms maximum per character insertion, 200ms for selection changes, 100ms per line of scrolling, and 500ms for clipboard operations.

## Architecture

```
┌─────────────────────────────────────────────────────────────────┐
│                      Application                                 │
│              TENew() / TEKey() / TEClick()                       │
├─────────────────────────────────────────────────────────────────┤
│                    TextEdit Tool ($22)                           │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │                  High Level API                           │   │
│  │  TESetText • TEGetText • TECut/Copy/Paste • TEUndo       │   │
│  │  TESetSelection • TEStyleChange • TEScroll               │   │
│  └──────────────────────────────────────────────────────────┘   │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │                 Text Management                           │   │
│  │  Block List     - Linked text blocks (2-6KB each)        │   │
│  │  Style Super    - Style run array (32/256/1024 items)    │   │
│  │  Line Super     - Line start array                       │   │
│  │  Ruler List     - Paragraph formatting                   │   │
│  └──────────────────────────────────────────────────────────┘   │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │                Display Engine                             │   │
│  │  FastDraw • Word Wrap • Selection Hilite • Caret Blink   │   │
│  └──────────────────────────────────────────────────────────┘   │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │                  Input Handling                           │   │
│  │  Key Filter • Click Detection • Arrow Keys • Modifiers   │   │
│  └──────────────────────────────────────────────────────────┘   │
├─────────────────────────────────────────────────────────────────┤
│     Control Manager    Font Manager    QuickDraw    Scrap       │
└─────────────────────────────────────────────────────────────────┘
```

## Data Structures

### TERecord (Main Control Record)

```
TERecord ($120+ bytes):
┌─────────────────────────────────────────────────────────────────┐
│ Generic Control Record Section                                   │
├────────┬──────┬─────────────────┬───────────────────────────────┤
│ +$00   │  4   │ CtrlNext        │ Reserved (linked list)        │
│ +$04   │  4   │ inPort          │ Window containing control     │
│ +$08   │  8   │ BoundsRect      │ Bounding rect (inc. scrolls)  │
│ +$10   │  1   │ CtrlFlag        │ Reserved                      │
│ +$11   │  1   │ CtrlHilite      │ Reserved                      │
│ +$12   │  2   │ LastErrorCode   │ Last error generated          │
│ +$14   │  4   │ CtrlProc        │ Always $85000000              │
│ +$18   │  4   │ CtrlAction      │ Reserved                      │
│ +$1C   │  4   │ FilterProc      │ Generic filter routine        │
│ +$20   │  4   │ CtrlRefCon      │ Reserved                      │
│ +$24   │  4   │ ColorRef        │ Reference to color table      │
│ +$28   │  4   │ TextFlags       │ Initial flags                 │
│ +$2C   │  4   │ TextLength      │ Total characters              │
│ +$30   │  8   │ BlockList       │ Text block linked list        │
│ +$38   │  4   │ CtrlID          │ Control ID                    │
│ +$3C   │  2   │ CtrlMoreFlags   │ More flags                    │
│ +$3E   │  2   │ CtrlVersion     │ Reserved                      │
├────────┴──────┴─────────────────┴───────────────────────────────┤
│ Extended TextEdit Section                                        │
├────────┬──────┬─────────────────┬───────────────────────────────┤
│ +$40   │  8   │ ViewRect        │ Text display rectangle        │
│ +$48   │  4   │ TotalHeight     │ Total text height in pixels   │
│ +$4C   │ 12   │ LineSuper       │ Line start super array        │
│ +$58   │ 12   │ StyleSuper      │ Style run super array         │
│ +$64   │  4   │ StyleList       │ Handle to unique styles       │
│ +$68   │  4   │ RulerList       │ Handle to rulers              │
│ +$6C   │  2   │ LineAtEndFlag   │ $FFFF if last char is CR      │
├────────┼──────┼─────────────────┼───────────────────────────────┤
│ +$6E   │  4   │ SelectionStart  │ Selection start offset        │
│ +$72   │  4   │ SelectionEnd    │ Selection end offset          │
│ +$76   │  2   │ SelectionActive │ $0000=active, $FFFF=inactive  │
│ +$78   │  2   │ SelectionState  │ $0000=off, $FFFF=onscreen     │
│ +$7A   │  4   │ CaretTime       │ Next caret blink time         │
│ +$7E   │  2   │ NullStyleActive │ Use null style flag           │
│ +$80   │ 12   │ NullStyle       │ Style for empty selection     │
├────────┼──────┼─────────────────┼───────────────────────────────┤
│ +$8C   │  4   │ TopTextOffset   │ Top visible line offset       │
│ +$90   │  2   │ TopTextVPos     │ Vertical offset adjustment    │
│ +$92   │  4   │ VertScrollBar   │ Vertical scroll bar handle    │
│ +$96   │  4   │ VertScrollPos   │ Current scroll position       │
│ +$9A   │  4   │ VertScrollMax   │ Maximum scroll position       │
│ +$9E   │  2   │ VertScrollAmount│ Pixels per arrow click        │
│ +$A0   │  4   │ HorzScrollBar   │ Horizontal scroll handle      │
│ +$A4   │  4   │ HorzScrollPos   │ Horizontal scroll position    │
│ +$A8   │  4   │ HorzScrollMax   │ Maximum horizontal scroll     │
│ +$AC   │  2   │ HorzScrollAmount│ Pixels per horizontal click   │
│ +$AE   │  4   │ GrowBoxHandle   │ Grow box control handle       │
├────────┼──────┼─────────────────┼───────────────────────────────┤
│ +$B2   │  4   │ MaximumChars    │ Maximum characters allowed    │
│ +$B6   │  4   │ MaximumLines    │ Maximum lines allowed         │
│ +$BA   │  2   │ MaxCharsPerLine │ Maximum chars per line        │
│ +$BC   │  2   │ MaximumHeight   │ Maximum height in pixels      │
│ +$BE   │  2   │ TextDrawMode    │ QuickDraw drawing mode        │
├────────┼──────┼─────────────────┼───────────────────────────────┤
│ +$C0   │  4   │ WordBreakHook   │ Word break routine            │
│ +$C4   │  4   │ WordWrapHook    │ Word wrap routine             │
│ +$C8   │  4   │ KeyFilter       │ Key filter routine            │
└────────┴──────┴─────────────────┴───────────────────────────────┘
```

### TEStyle (Character Style)

```
TEStyle (12 bytes):
┌─────────────────────────────────────────────────────────────────┐
│ +$00   │  4   │ fontID          │ Font identifier               │
│        │      │   +0: fontFamily│   Font family number          │
│        │      │   +2: fontAttr  │   Font attributes (byte)      │
│        │      │   +3: fontSize  │   Font size (byte)            │
│ +$04   │  2   │ foreColor       │ Foreground color              │
│ +$06   │  2   │ backColor       │ Background color              │
│ +$08   │  4   │ userData        │ User data (0=none)            │
└─────────────────────────────────────────────────────────────────┘
```

### TERuler (Paragraph Formatting)

```
TERuler (16+ bytes base):
┌─────────────────────────────────────────────────────────────────┐
│ +$00   │  2   │ leftMargin      │ Left margin in pixels         │
│ +$02   │  2   │ leftIndent      │ First line indent             │
│ +$04   │  2   │ rightMargin     │ Right margin in pixels        │
│ +$06   │  2   │ just            │ Justification (0-3)           │
│ +$08   │  2   │ extraLS         │ Extra line spacing            │
│ +$0A   │  2   │ flags           │ Ruler flags                   │
│ +$0C   │  4   │ userData        │ User data                     │
│ +$10   │  2   │ tabType         │ Tab type                      │
│ +$12   │  2   │ numberOfTabs    │ Number of tab stops           │
│ +$14   │ var  │ tabs[]          │ Tab stop definitions          │
└─────────────────────────────────────────────────────────────────┘

Ruler Flags:
  Bit 15 ($8000): fEqualLineSpacing - Equal line spacing
  Bit 14 ($4000): fShowInvisibles  - Show invisible characters
```

### TEColorTable

```
TEColorTable (24 bytes):
┌─────────────────────────────────────────────────────────────────┐
│ +$00   │  2   │ content         │ Text content color            │
│ +$02   │  2   │ outline         │ Outline color                 │
│ +$04   │  2   │ hilight         │ Selection highlight color     │
│ +$06   │  2   │ caret           │ Caret (insertion point) color │
│ +$08   │  2   │ vertBarVerb     │ Vertical scroll bar verb      │
│ +$0A   │  4   │ vertBarRef      │ Vertical scroll bar ref       │
│ +$0E   │  2   │ horzBarVerb     │ Horizontal scroll bar verb    │
│ +$10   │  4   │ horzBarRef      │ Horizontal scroll bar ref     │
│ +$14   │  2   │ growVerb        │ Grow box verb                 │
│ +$16   │  4   │ growRef         │ Grow box ref                  │
└─────────────────────────────────────────────────────────────────┘
```

### TEInfoRecord

```
TEInfoRecord (24 bytes):
┌─────────────────────────────────────────────────────────────────┐
│ +$00   │  4   │ charCount       │ Total characters              │
│ +$04   │  4   │ lineCount       │ Total lines                   │
│ +$08   │  4   │ formatMemory    │ Memory for format info        │
│ +$0C   │  4   │ totalMemory     │ Total memory used             │
│ +$10   │  4   │ styleCount      │ Unique styles count           │
│ +$14   │  4   │ rulerCount      │ Number of rulers              │
└─────────────────────────────────────────────────────────────────┘
```

### TEParam (Creation Parameters)

```
TEParam (variable size):
┌─────────────────────────────────────────────────────────────────┐
│ +$00   │  2   │ count           │ Parameter count               │
│ +$02   │  4   │ id              │ Control ID                    │
│ +$06   │  8   │ boundsRect      │ Bounding rectangle            │
│ +$0E   │  4   │ defProc         │ DefProc (NULL for default)    │
│ +$12   │  2   │ ctlFlags        │ Control flags                 │
│ +$14   │  2   │ ctlMoreFlags    │ More flags                    │
│ +$16   │  4   │ refCon          │ Reference constant            │
│ +$1A   │  4   │ textFlags       │ TextEdit flags                │
│ +$1E   │  8   │ indentRect      │ Indent from bounds            │
│ +$26   │  4   │ vertBar         │ Vertical scroll ref           │
│ +$2A   │  2   │ vertAmount      │ Vertical scroll amount        │
│ +$2C   │  4   │ horzBar         │ Horizontal scroll ref         │
│ +$30   │  2   │ horzAmount      │ Horizontal scroll amount      │
│ +$32   │  4   │ styleRef        │ Initial style reference       │
│ +$36   │  2   │ textVerb        │ Initial text verb             │
│ +$38   │  4   │ textRef         │ Initial text reference        │
│ +$3C   │  4   │ textLength      │ Initial text length           │
│ +$40   │  4   │ maxChars        │ Maximum characters            │
│ +$44   │  4   │ maxLines        │ Maximum lines                 │
│ +$48   │  2   │ maxCharsPerLine │ Maximum chars per line        │
│ +$4A   │  2   │ maxHeight       │ Maximum height                │
│ +$4C   │  4   │ colorRef        │ Color table reference         │
│ +$50   │  2   │ textDrawMode    │ Drawing mode                  │
│ +$52   │  4   │ filterProc      │ Filter procedure              │
└─────────────────────────────────────────────────────────────────┘
```

### Verbs and Flags

#### Data Verbs

| Value | Name | Description |
|-------|------|-------------|
| 0 | dataIsPString | Pascal string |
| 1 | dataIsCString | C string (null-terminated) |
| 2 | dataIsC1Input | Class 1 GS/OS input string |
| 3 | dataIsC1Output | Class 1 GS/OS output string |
| 4 | dataIsTextBox2 | TextBox2 data |
| 5 | dataIsTextBlock | Text block |
| $20 | onlyGetSelection | Get only selected text |

#### Text Reference Verbs

| Value | Name | Description |
|-------|------|-------------|
| $00 | textIsPointer | Direct pointer to text |
| $08 | textIsHandle | Handle to text |
| $10 | textIsResource | Resource ID for text |
| $18 | textIsNewHandle | Allocate new handle |

#### TextFlags (Initial Flags)

| Bit | Mask | Name | Description |
|-----|------|------|-------------|
| 15 | $8000 | fNotControl | Not a control (standalone) |
| 14 | $4000 | fSingleFormat | Single paragraph format |
| 13 | $2000 | fSingleStyle | Single character style |
| 12 | $1000 | fNoWordWrap | Disable word wrap |
| 11 | $0800 | fNoScroll | Disable scrolling |
| 10 | $0400 | fReadOnly | Read-only text |
| 9 | $0200 | fSmartCutPaste | Smart cut and paste |
| 8 | $0100 | fTabSwitch | Tab switches controls |
| 7 | $0080 | fDrawBounds | Draw boundary rectangle |
| 6 | $0040 | fColorHilight | Color highlight |
| 5 | $0020 | fGrowRuler | Grow with ruler |
| 4 | $0010 | fDisableSelection | Disable selection |
| 3 | $0008 | fDrawInactiveSelc | Draw inactive selection |

#### Style Change Flags

| Bit | Mask | Name | Description |
|-----|------|------|-------------|
| 6 | $0040 | fReplaceFont | Replace font family |
| 5 | $0020 | fReplaceSize | Replace font size |
| 4 | $0010 | fReplaceForeColor | Replace foreground color |
| 3 | $0008 | fReplaceBackColor | Replace background color |
| 2 | $0004 | fReplaceUserData | Replace user data |
| 1 | $0002 | fReplaceAttributes | Replace attributes |
| 0 | $0001 | fSwitchAttributes | Toggle attributes |

## Entry Points

### Tool Call Table

| Number | Function | Description |
|--------|----------|-------------|
| $0122 | TEBootInit | Initialize at boot |
| $0222 | TEStartUp | Start TextEdit |
| $0322 | TEShutDown | Shut down TextEdit |
| $0422 | TEVersion | Return version number |
| $0522 | TEReset | Reset TextEdit |
| $0622 | TEStatus | Return status |
| $0722 | Reserved | - |
| $0822 | Reserved | - |
| $0922 | TENew | Create new TextEdit record |
| $0A22 | TEKill | Dispose TextEdit record |
| $0B22 | TESetText | Set text content |
| $0C22 | TEGetText | Get text content |
| $0D22 | TEGetTextInfo | Get text information |
| $0E22 | TEIdle | Handle idle time |
| $0F22 | TEActivate | Activate TextEdit |
| $1022 | TEDeactivate | Deactivate TextEdit |
| $1122 | TEClick | Handle mouse click |
| $1222 | TEUpdate | Update display |
| $1322 | TEPaintText | Paint text region |
| $1422 | TEKey | Handle keystroke |
| $1522 | TEUndo | Undo last operation |
| $1622 | TECut | Cut selection to scrap |
| $1722 | TECopy | Copy selection to scrap |
| $1822 | TEPaste | Paste from scrap |
| $1922 | TEClear | Clear selection |
| $1A22 | TEInsert | Insert text |
| $1B22 | TEReplace | Replace selection |
| $1C22 | TEGetSelection | Get selection range |
| $1D22 | TESetSelection | Set selection range |
| $1E22 | TEGetSelectionStyle | Get selection style |
| $1F22 | TEStyleChange | Change selection style |
| $2022 | TEOffsetToPoint | Convert offset to point |
| $2122 | TEPointToOffset | Convert point to offset |
| $2222 | TEGetDefProc | Get default procedure |
| $2322 | TEGetRuler | Get ruler settings |
| $2422 | TESetRuler | Set ruler settings |
| $2522 | TEScroll | Scroll text |
| $2622 | TEGetInternalProc | Get internal procedure |
| $2722 | TEGetLastError | Get last error code |
| $2822 | TECompactRecord | Compact memory |

## Function Reference

### Lifecycle Functions

#### TEBootInit ($0122)
```
TEBootInit()

Inputs:  None
Outputs: A = 0 (no error)
         Carry clear

Initializes TextEdit at boot time.
```

#### TEStartUp ($0222)
```
TEStartUp(userID, directPage)

Inputs:  userID     - Word: Memory Manager user ID
         directPage - Word: Direct page address
Outputs: A = error code
         Carry set if error

Starts TextEdit tool. Requires Font Manager to be active.
Allocates internal buffers and drawing port.
```

#### TEShutDown ($0322)
```
TEShutDown()

Inputs:  None
Outputs: A = 0 (no error)
         Carry clear

Shuts down TextEdit and releases all resources.
```

#### TEVersion ($0422)
```
TEVersion(): version

Inputs:  None
Outputs: A = version number ($0104)

Returns the TextEdit version number.
```

### Record Management

#### TENew ($0922)
```
TENew(paramPtr): recordHandle

Inputs:  paramPtr - Long: Pointer to TEParam structure
Outputs: A/X = record handle
         Carry set if error

Creates a new TextEdit record as a control. The record
is automatically added to the window's control list.
```

#### TEKill ($0A22)
```
TEKill(recordHandle)

Inputs:  recordHandle - Long: TextEdit record handle (or NULL)
Outputs: A = error code
         Carry set if error

Disposes a TextEdit record and frees all memory.
Pass NULL to kill the current target control.
```

### Text Content

#### TESetText ($0B22)
```
TESetText(verb, textRef, textLength, styleRef, recordHandle)

Inputs:  verb         - Word: Text data verb
         textRef      - Long: Text reference
         textLength   - Long: Length of text
         styleRef     - Long: Style reference (or NULL)
         recordHandle - Long: Record handle (or NULL)
Outputs: A = error code
         Carry set if error

Replaces all text in the record. Style information can be
provided via a TEStyleRecord structure.
```

#### TEGetText ($0C22)
```
TEGetText(verb, textRef, bufferLength, styleRef, recordHandle): length

Inputs:  verb         - Word: Data verb
         textRef      - Long: Output buffer/handle reference
         bufferLength - Long: Buffer size
         styleRef     - Long: Style output ref (or NULL)
         recordHandle - Long: Record handle (or NULL)
Outputs: A/X = actual text length
         Carry set if error

Retrieves text from the record. Use onlyGetSelection flag
to get only selected text.
```

#### TEGetTextInfo ($0D22)
```
TEGetTextInfo(infoPtr, recordHandle)

Inputs:  infoPtr      - Long: Pointer to TEInfoRecord
         recordHandle - Long: Record handle (or NULL)
Outputs: TEInfoRecord filled in
         Carry set if error

Returns information about the text including character count,
line count, and memory usage.
```

### Display and Input

#### TEIdle ($0E22)
```
TEIdle(recordHandle)

Inputs:  recordHandle - Long: Record handle (or NULL)
Outputs: Carry set if error

Must be called regularly to handle caret blinking.
Typically called from the application's event loop.
```

#### TEActivate ($0F22)
```
TEActivate(recordHandle)

Inputs:  recordHandle - Long: Record handle (or NULL)
Outputs: Carry set if error

Activates the TextEdit record, showing the selection
or caret.
```

#### TEDeactivate ($1022)
```
TEDeactivate(recordHandle)

Inputs:  recordHandle - Long: Record handle (or NULL)
Outputs: Carry set if error

Deactivates the TextEdit record, hiding the caret and
optionally showing inactive selection.
```

#### TEClick ($1122)
```
TEClick(eventPtr, recordHandle)

Inputs:  eventPtr     - Long: Pointer to EventRecord
         recordHandle - Long: Record handle (or NULL)
Outputs: Carry set if error

Handles a mouse click in the TextEdit control. Manages
selection, double-click word selection, and triple-click
line selection.
```

#### TEUpdate ($1222)
```
TEUpdate(recordHandle)

Inputs:  recordHandle - Long: Record handle (or NULL)
Outputs: Carry set if error

Redraws the visible portion of the text. Called in
response to update events.
```

#### TEPaintText ($1322)
```
TEPaintText(flags, startLine, endLine, recordHandle)

Inputs:  flags        - Word: Paint flags
         startLine    - Long: Starting line number
         endLine      - Long: Ending line number
         recordHandle - Long: Record handle (or NULL)
Outputs: Carry set if error

Paints a range of lines. Flags control partial line
drawing and whether to actually draw or just calculate.
```

#### TEKey ($1422)
```
TEKey(eventPtr, recordHandle)

Inputs:  eventPtr     - Long: Pointer to EventRecord
         recordHandle - Long: Record handle (or NULL)
Outputs: Carry set if error

Handles a keystroke. Processes arrow keys, delete, and
text insertion. Control keys provide Cut (Ctrl-X),
Copy (Ctrl-C), and Paste (Ctrl-V).
```

### Clipboard Operations

#### TEUndo ($1522)
```
TEUndo(recordHandle)

Inputs:  recordHandle - Long: Record handle (or NULL)
Outputs: Carry set if error

Reverses the last editing operation.
```

#### TECut ($1622)
```
TECut(recordHandle)

Inputs:  recordHandle - Long: Record handle (or NULL)
Outputs: Carry set if error

Cuts selected text to the clipboard and removes it
from the document.
```

#### TECopy ($1722)
```
TECopy(recordHandle)

Inputs:  recordHandle - Long: Record handle (or NULL)
Outputs: Carry set if error

Copies selected text to the clipboard without
removing it from the document.
```

#### TEPaste ($1822)
```
TEPaste(recordHandle)

Inputs:  recordHandle - Long: Record handle (or NULL)
Outputs: Carry set if error

Inserts clipboard contents at the selection point,
replacing any selected text.
```

#### TEClear ($1922)
```
TEClear(recordHandle)

Inputs:  recordHandle - Long: Record handle (or NULL)
Outputs: Carry set if error

Deletes selected text without affecting the clipboard.
```

### Text Manipulation

#### TEInsert ($1A22)
```
TEInsert(verb, textRef, textLength, styleRef, recordHandle)

Inputs:  verb         - Word: Text data verb
         textRef      - Long: Text to insert
         textLength   - Long: Length of text
         styleRef     - Long: Style reference (or NULL)
         recordHandle - Long: Record handle (or NULL)
Outputs: Carry set if error

Inserts text at the current selection point without
replacing selected text.
```

#### TEReplace ($1B22)
```
TEReplace(verb, textRef, textLength, styleRef, recordHandle)

Inputs:  verb         - Word: Text data verb
         textRef      - Long: Replacement text
         textLength   - Long: Length of text
         styleRef     - Long: Style reference (or NULL)
         recordHandle - Long: Record handle (or NULL)
Outputs: Carry set if error

Replaces selected text with new text.
```

### Selection

#### TEGetSelection ($1C22)
```
TEGetSelection(selStartPtr, selEndPtr, recordHandle)

Inputs:  selStartPtr  - Long: Pointer to receive start
         selEndPtr    - Long: Pointer to receive end
         recordHandle - Long: Record handle (or NULL)
Outputs: Selection range stored to pointers
         Carry set if error

Returns the current selection range as text offsets.
```

#### TESetSelection ($1D22)
```
TESetSelection(selStart, selEnd, recordHandle)

Inputs:  selStart     - Long: Selection start offset
         selEnd       - Long: Selection end offset
         recordHandle - Long: Record handle (or NULL)
Outputs: Carry set if error

Sets the selection range. If start equals end, places
the caret at that position.
```

#### TEGetSelectionStyle ($1E22)
```
TEGetSelectionStyle(stylePtr, flagsPtr, recordHandle)

Inputs:  stylePtr     - Long: Pointer to TEStyle
         flagsPtr     - Long: Pointer to flags word
         recordHandle - Long: Record handle (or NULL)
Outputs: Style and flags filled in
         Carry set if error

Returns the style of the current selection. Flags indicate
which style attributes are consistent across the selection.
```

### Style and Formatting

#### TEStyleChange ($1F22)
```
TEStyleChange(flags, stylePtr, recordHandle)

Inputs:  flags        - Word: Change flags
         stylePtr     - Long: Pointer to new style
         recordHandle - Long: Record handle (or NULL)
Outputs: Carry set if error

Changes the style of selected text. Flags specify which
attributes to change and whether to replace or toggle.
```

#### TEGetRuler ($2322)
```
TEGetRuler(rulerNum, rulerPtr, recordHandle)

Inputs:  rulerNum     - Word: Ruler number
         rulerPtr     - Long: Pointer to TERuler buffer
         recordHandle - Long: Record handle (or NULL)
Outputs: Ruler data copied to buffer
         Carry set if error

Retrieves paragraph formatting settings.
```

#### TESetRuler ($2422)
```
TESetRuler(rulerNum, rulerPtr, recordHandle)

Inputs:  rulerNum     - Word: Ruler number
         rulerPtr     - Long: Pointer to TERuler
         recordHandle - Long: Record handle (or NULL)
Outputs: Carry set if error

Sets paragraph formatting for the specified ruler.
```

### Position Conversion

#### TEOffsetToPoint ($2022)
```
TEOffsetToPoint(offset, posVPtr, posHPtr, recordHandle)

Inputs:  offset       - Long: Text offset
         posVPtr      - Long: Pointer to receive V position
         posHPtr      - Long: Pointer to receive H position
         recordHandle - Long: Record handle (or NULL)
Outputs: Position stored to pointers
         Carry set if error

Converts a text offset to screen coordinates.
```

#### TEPointToOffset ($2122)
```
TEPointToOffset(posV, posH, recordHandle): offset

Inputs:  posV         - Word: Vertical position
         posH         - Word: Horizontal position
         recordHandle - Long: Record handle (or NULL)
Outputs: A/X = text offset
         Carry set if error

Converts screen coordinates to a text offset.
```

### Scrolling

#### TEScroll ($2522)
```
TEScroll(verb, amount, recordHandle)

Inputs:  verb         - Word: Scroll verb
         amount       - Long: Scroll amount
         recordHandle - Long: Record handle (or NULL)
Outputs: Carry set if error

Scrolls text by the specified amount. Verb controls
the scroll direction and units (pixels, lines, etc.).
```

### Utilities

#### TEGetDefProc ($2222)
```
TEGetDefProc(): defProcPtr

Inputs:  None
Outputs: A/X = pointer to TextEditControl

Returns the address of the default TextEdit control
definition procedure.
```

#### TEGetInternalProc ($2622)
```
TEGetInternalProc(selector): procPtr

Inputs:  selector - Word: Procedure selector
Outputs: A/X = procedure pointer
         Carry set if error

Returns internal procedure addresses for advanced use.
```

#### TEGetLastError ($2722)
```
TEGetLastError(recordHandle): errorCode

Inputs:  recordHandle - Long: Record handle (or NULL)
Outputs: A = last error code
         Carry set if current error

Returns the last error code stored in the record.
```

#### TECompactRecord ($2822)
```
TECompactRecord(recordHandle)

Inputs:  recordHandle - Long: Record handle (or NULL)
Outputs: Carry set if error

Compacts memory used by the record, releasing unused
space in text blocks and style arrays.
```

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $2201 | teAlreadyStarted | TextEdit already started |
| $2202 | teNotStarted | TextEdit not started |
| $2203 | teInvalidHandle | Invalid record handle |
| $2204 | teInvalidVerb | Invalid verb parameter |
| $2205 | teInvalidFlag | Invalid flag value |
| $2206 | teInvalidPCount | Invalid parameter count |
| $2207 | teInvalidRect | Invalid rectangle |
| $2208 | teBufferOverflow | Buffer too small |
| $2209 | teInvalidLine | Invalid line number |
| $220A | teInvalidCall | Invalid call |
| $220B | teInvalidParameter | Invalid parameter |
| $220C | teInvalidTextBox2 | Invalid TextBox2 data |
| $220D | teNeedsTools | Required tools not started |

## Key Handling

TextEdit handles these keys automatically:

| Key | Action |
|-----|--------|
| Left Arrow | Move caret left one character |
| Right Arrow | Move caret right one character |
| Up Arrow | Move caret up one line |
| Down Arrow | Move caret down one line |
| Delete | Delete character before caret |
| Ctrl-F | Delete character after caret |
| Ctrl-D | Delete character before caret |
| Ctrl-Y | Delete to end of line |
| Ctrl-X | Cut |
| Ctrl-C | Copy |
| Ctrl-V | Paste |
| Clear | Clear selection |
| Return | Insert line break |
| Tab | Insert tab or switch controls |

## Implementation Notes

### Memory Architecture

TextEdit uses a sophisticated memory system:

- **Text Blocks**: Text is stored in linked 2-6KB blocks, allowing efficient insertion without moving all text
- **Super Arrays**: Style runs and line starts use "super arrays" - arrays of handles to arrays - supporting up to 8192² items
- **Caching**: Block and style lookups are cached for sequential access patterns

### Performance Targets

Original design targets:
- 50ms maximum per character insertion
- 200ms at beginning of selection
- 100ms per line of scrolling
- 500ms per cut, copy, paste
- 25ms per idle call (40 Hz)

### Word Wrap

Word wrap is performed incrementally. When text changes, only affected lines are recalculated. Custom word break and word wrap hooks allow applications to define language-specific breaking rules.

### Style Runs

Styles are stored as runs (offset, length, style index). The style list maintains unique styles, so text with the same formatting shares style entries.

### Smart Cut and Paste

When fSmartCutPaste is enabled, TextEdit intelligently handles whitespace around cut/paste operations, adding or removing spaces as appropriate.

## Version History

| Version | Date | Changes |
|---------|------|---------|
| $0100 | 1989 | Initial System 5.0 release |
| $0101 | 1989 | Bug fixes |
| $0102 | 1990 | Style record fixes |
| $0103 | 1990 | TEScroll fixes, version roll |
| $0104 | 1992 | Memory fixes, FM status check |

## See Also

- LineEdit ($14) - Simple single-line text editing
- Font Manager ($1B) - Font rendering
- Control Manager ($10) - Control framework
- Scrap Manager ($16) - Clipboard support

## Source Files

| File | Description |
|------|-------------|
| `entry.aii` | Entry points, stack management |
| `highlevel.aii` | Tool call table, lifecycle |
| `key.aii` | Keyboard handling |
| `selection.aii` | Selection management |
| `text.aii` | Text manipulation |
| `draw.aii` | Drawing routines |
| `fastdraw.aii` | Optimized drawing |
| `scroll.aii` | Scrolling |
| `format.aii` | Formatting |
| `measure.aii` | Text measurement |
| `wrap.aii` | Word wrap |
| `memory.aii` | Memory management |
| `block.aii` | Text block handling |
| `super.aii` | Super array management |
| `scrap.aii` | Clipboard operations |
| `GlobalRecords` | Data structure definitions |
| `GlobalEquates` | Constants and flags |

---
*Last Updated: 2026-02-01*
*TextEdit Tool Documentation*
