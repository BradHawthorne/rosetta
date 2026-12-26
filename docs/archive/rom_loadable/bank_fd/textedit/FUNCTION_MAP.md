# TextEdit Function Map (Tool #22)

| Property | Value |
|----------|-------|
| Component | TextEdit Function Map (Tool #22) |
| Tool Number | $22 (34) |
| ROM Versions | 1.4 |
| Source Files | `GSToolbox/TextEdit/` |


Source: `GSToolbox/TextEdit/`
Tool Number: $22 (34)
Version: 1.4

## TextEdit Call Table

### Initialization ($01-$08)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 1 | $0122 | TEBootInit | Boot-time initialization |
| 2 | $0222 | TEStartUp | Application startup |
| 3 | $0322 | TEShutDown | Application shutdown |
| 4 | $0422 | TEVersion | Get version ($0104) |
| 5 | $0522 | TEReset | Reset |
| 6 | $0622 | TEStatus | Check if active |
| 7 | $0722 | (spare) | Not implemented |
| 8 | $0822 | (spare) | Not implemented |

### Record Management ($09-$0C)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 9 | $0922 | TENew | Create new TextEdit record |
| 10 | $0A22 | TEKill | Dispose TextEdit record |
| 11 | $0B22 | TESetText | Set text content |
| 12 | $0C22 | TEGetText | Get text content |

### Selection ($0D-$11)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 13 | $0D22 | TESetSelect | Set selection range |
| 14 | $0E22 | TEGetSelect | Get selection range |
| 15 | $0F22 | TEIdle | Handle caret blinking |
| 16 | $1022 | TEClick | Process mouse click |
| 17 | $1122 | TEKey | Process keystroke |

### Display ($12-$15)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 18 | $1222 | TEUpdate | Redraw TextEdit field |
| 19 | $1322 | TEActivate | Activate TextEdit |
| 20 | $1422 | TEDeactivate | Deactivate TextEdit |
| 21 | $1522 | TEScroll | Scroll text |

### Clipboard ($16-$19)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 22 | $1622 | TECut | Cut selection |
| 23 | $1722 | TECopy | Copy selection |
| 24 | $1822 | TEPaste | Paste from clipboard |
| 25 | $1922 | TEClear | Clear selection |

### Text Manipulation ($1A-$1B)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 26 | $1A22 | TEInsert | Insert text at cursor |
| 27 | $1B22 | TEDelete | Delete text |

### Styles ($1C-$1E)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 28 | $1C22 | TEGetStyle | Get style at position |
| 29 | $1D22 | TESetStyle | Set style for selection |
| 30 | $1E22 | TEStyleChange | Change style attributes |

### Ruler ($1F-$20)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 31 | $1F22 | TEGetRuler | Get ruler settings |
| 32 | $2022 | TESetRuler | Set ruler settings |

### Information ($21-$24)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 33 | $2122 | TEGetTextInfo | Get text information |
| 34 | $2222 | TEOffsetToPoint | Convert offset to point |
| 35 | $2322 | TEPointToOffset | Convert point to offset |
| 36 | $2422 | TEGetDefProc | Get definition procedure |

### Extended Calls ($25+)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 37 | $2522 | TEGetRulerParm | Get ruler parameter |
| 38 | $2622 | TESetRulerParm | Set ruler parameter |
| 39 | $2722 | TEGetParamInfo | Get parameter info |
| 40 | $2822 | TEReplace | Replace text |
| 41 | $2922 | TEGetTextRecord | Get text record |
| 42 | $2A22 | TECompact | Compact memory |

## Internal Functions

### Text Management

| Label | Description |
|-------|-------------|
| InsertText | Insert text at position |
| DeleteRange | Delete character range |
| GetChar | Get character at offset |
| SetChar | Set character at offset |

### Line Management

| Label | Description |
|-------|-------------|
| CalcLines | Calculate line breaks |
| GetLineStart | Get line start offset |
| GetLineEnd | Get line end offset |
| CountLines | Count total lines |

### Drawing

| Label | Description |
|-------|-------------|
| DrawLines | Draw text lines |
| DrawCaret | Draw insertion caret |
| DrawSelection | Draw selection highlight |
| InvalidateLines | Mark lines for redraw |

### Scrolling

| Label | Description |
|-------|-------------|
| ScrollUp | Scroll text up |
| ScrollDown | Scroll text down |
| ScrollToSelection | Scroll to make selection visible |
| UpdateScrollBar | Update scroll bar position |

### Style Management

| Label | Description |
|-------|-------------|
| GetStyleRun | Get style at offset |
| SplitStyleRun | Split style run |
| MergeStyleRuns | Merge adjacent runs |
| ApplyStyle | Apply style to range |

## Call Conventions

### TEStartUp

```
Input:
  Push UserID (word) - Memory manager ID
  Push DirectPage (word) - Direct page address
```

### TENew

```
Input:
  Push result space (4 bytes)
  Push ParamBlock (long) - Pointer to parameters:
    - destRect (8) - Destination rectangle
    - viewRect (8) - View rectangle
    - textRef (4) - Text reference
    - textRefVerb (2) - Reference verb
    - styleRef (4) - Style reference
    - styleRefVerb (2) - Style verb
    - flags (2) - TextEdit flags

Output:
  Pop TEHandle (long) - Handle to TextEdit record
```

### TESetText

```
Input:
  Push TextRef (long) - Text reference
  Push TextRefVerb (word) - Reference verb
  Push TEHandle (long) - TextEdit handle
```

### TEGetText

```
Input:
  Push result space (4 bytes)
  Push ResultVerb (word) - Output verb
  Push SelectOnly (word) - TRUE=selection only
  Push TEHandle (long)

Output:
  Pop TextRef (long) - Text reference
```

### TESetSelect

```
Input:
  Push SelStart (long) - Selection start
  Push SelEnd (long) - Selection end
  Push TEHandle (long)
```

### TEClick

```
Input:
  Push EventPtr (long) - Pointer to event record
  Push TEHandle (long)
```

### TEKey

```
Input:
  Push EventPtr (long) - Pointer to event record
  Push TEHandle (long)
```

### TESetStyle

```
Input:
  Push StyleFlags (word) - Which attributes to set
  Push StyleRef (long) - Style reference
  Push StyleVerb (word) - Reference verb
  Push TEHandle (long)
```

### TEStyleChange

```
Input:
  Push ChangeFlags (word) - What to change
  Push StyleRef (long) - New style values
  Push StyleVerb (word) - Reference verb
  Push TEHandle (long)
```

### TEGetRuler

```
Input:
  Push result space (4 bytes)
  Push RulerVerb (word) - Output verb
  Push TEHandle (long)

Output:
  Pop RulerRef (long) - Ruler reference
```

### TEOffsetToPoint

```
Input:
  Push result space (4 bytes)
  Push Offset (long) - Character offset
  Push TEHandle (long)

Output:
  Pop Point (long) - Y << 16 | X
```

### TEPointToOffset

```
Input:
  Push result space (4 bytes)
  Push Point (long) - Y << 16 | X
  Push TEHandle (long)

Output:
  Pop Offset (long) - Character offset
```

## Notes

1. **TextEdit handles** must be valid for all calls.

2. **Reference verbs** determine how text/style refs are interpreted.

3. **TEIdle** must be called regularly for caret blinking.

4. **TEClick** handles all mouse interaction including selection.

5. **TEKey** handles all keyboard input.

6. **Clipboard operations** use Scrap Manager.

7. **Style changes** affect current selection only.

8. **Control mode** integrates with Control Manager.

## References

- GSToolbox/TextEdit/
- Apple IIGS Toolbox Reference Volume 3