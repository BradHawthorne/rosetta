# LineEdit Function Map (Tool #14)

| Property | Value |
|----------|-------|
| Component | LineEdit Function Map (Tool #14) |
| Tool Number | $14 (20) |
| Address Range | $FC5000 - $FC5FFF |
| Size | 4,096 bytes |
| ROM Versions | 3.04 |
| Source Files | `GSToolbox/LineEdit/` |


Source: `GSToolbox/LineEdit/`
Tool Number: $14 (20)
Version: 3.04

## LineEdit Call Table

### Initialization ($01-$08)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 1 | $0114 | LEBootInit | Boot-time initialization |
| 2 | $0214 | LEStartUp | Application startup |
| 3 | $0314 | LEShutDown | Application shutdown |
| 4 | $0414 | LEVersion | Get version ($0304) |
| 5 | $0514 | LEReset | Reset |
| 6 | $0614 | LEStatus | Check if active |
| 7 | $0714 | (spare) | Not implemented |
| 8 | $0814 | (spare) | Not implemented |

### Record Management ($09-$0C)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 9 | $0914 | LENew | Create new LineEdit |
| 10 | $0A14 | LEDispose | Dispose LineEdit record |
| 11 | $0B14 | LEGetInfo | Get LineEdit info |
| 12 | $0C14 | LESetInfo | Set LineEdit info |

### Text Operations ($0D-$11)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 13 | $0D14 | LEInsert | Insert text at cursor |
| 14 | $0E14 | LEDelete | Delete selected text |
| 15 | $0F14 | LESetText | Replace all text |
| 16 | $1014 | LEGetText | Get text content |
| 17 | $1114 | LEGetTextHand | Get text handle |

### Selection and Input ($12-$15)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 18 | $1214 | LESetSelect | Set selection range |
| 19 | $1314 | LEIdle | Handle caret blinking |
| 20 | $1414 | LEClick | Process mouse click |
| 21 | $1514 | LEKey | Process keystroke |

### Display ($16-$19)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 22 | $1614 | LEUpdate | Redraw LineEdit |
| 23 | $1714 | LEActivate | Activate LineEdit |
| 24 | $1814 | LEDeactivate | Deactivate LineEdit |
| 25 | $1914 | LESetJust | Set text justification |

### Clipboard ($1A-$1C)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 26 | $1A14 | LECut | Cut selection to scrap |
| 27 | $1B14 | LECopy | Copy selection to scrap |
| 28 | $1C14 | LEPaste | Paste from scrap |

### Extended Calls ($1D+)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 29 | $1D14 | LEFromScrap | Convert from scrap |
| 30 | $1E14 | LEToScrap | Convert to scrap |
| 31 | $1F14 | LEScrapHandle | Get scrap handle |
| 32 | $2014 | LEGetScrapLen | Get scrap length |
| 33 | $2114 | LESetCaret | Set caret position |
| 34 | $2214 | LEGetCaret | Get caret position |
| 35 | $2314 | LETextBox | Draw text box |
| 36 | $2414 | LETextBox2 | Extended text box |

## Internal Functions

### Text Management

| Label | Description |
|-------|-------------|
| InsertChars | Insert characters at position |
| DeleteChars | Delete character range |
| GetTextPtr | Get pointer to text |
| ResizeText | Resize text buffer |

### Selection

| Label | Description |
|-------|-------------|
| SetSelection | Set selection range |
| ExtendSelection | Extend selection to point |
| SelectWord | Select word at position |
| NormalizeSelection | Ensure start < end |

### Display

| Label | Description |
|-------|-------------|
| DrawText | Draw text string |
| DrawCaret | Draw/hide caret |
| DrawSelection | Draw selection highlight |
| ScrollToShow | Scroll to show cursor |

### Clipboard

| Label | Description |
|-------|-------------|
| CutSelection | Cut to scrap |
| CopySelection | Copy to scrap |
| PasteScrap | Paste from scrap |
| GetScrap | Get text scrap |

## Call Conventions

### LEStartUp

```
Input:
  Push UserID (word) - Memory manager ID
  Push DirectPage (word) - Direct page address
```

### LENew

```
Input:
  Push result space (4 bytes)
  Push DestRectPtr (long) - Destination rectangle
  Push ViewRectPtr (long) - View rectangle
  Push MaxChars (word) - Maximum characters

Output:
  Pop LEHandle (long) - LineEdit record handle
```

### LEDispose

```
Input:
  Push LEHandle (long) - LineEdit handle
```

### LESetText

```
Input:
  Push TextPtr (long) - Pointer to text
  Push Length (word) - Text length
  Push LEHandle (long)
```

### LEGetText

```
Input:
  Push TextPtr (long) - Buffer for text
  Push MaxLen (word) - Buffer size
  Push LEHandle (long)

Output:
  Actual length returned in result
```

### LEGetTextHand

```
Input:
  Push result space (4 bytes)
  Push LEHandle (long)

Output:
  Pop TextHandle (long) - Handle to text data
```

### LEInsert

```
Input:
  Push TextPtr (long) - Text to insert
  Push Length (word) - Text length
  Push LEHandle (long)
```

### LEDelete

```
Input:
  Push LEHandle (long)

Output:
  Selected text deleted
```

### LESetSelect

```
Input:
  Push SelStart (word) - Selection start
  Push SelEnd (word) - Selection end
  Push LEHandle (long)
```

### LEIdle

```
Input:
  Push LEHandle (long)

Output:
  Caret blink state updated
```

### LEClick

```
Input:
  Push EventPtr (long) - Pointer to event record
  Push LEHandle (long)
```

### LEKey

```
Input:
  Push Key (word) - Key code
  Push Modifiers (word) - Modifier keys
  Push LEHandle (long)
```

### LEUpdate

```
Input:
  Push LEHandle (long)

Output:
  LineEdit field redrawn
```

### LEActivate

```
Input:
  Push LEHandle (long)

Output:
  LineEdit becomes active, shows caret
```

### LEDeactivate

```
Input:
  Push LEHandle (long)

Output:
  LineEdit becomes inactive, hides caret
```

### LESetJust

```
Input:
  Push Justification (word) - 0=left, 1=center, -1=right
  Push LEHandle (long)
```

### LECut

```
Input:
  Push LEHandle (long)

Output:
  Selection copied to scrap and deleted
```

### LECopy

```
Input:
  Push LEHandle (long)

Output:
  Selection copied to scrap
```

### LEPaste

```
Input:
  Push LEHandle (long)

Output:
  Scrap inserted at cursor, selection deleted
```

### LEGetInfo

```
Input:
  Push InfoPtr (long) - Buffer for LERecord copy
  Push LEHandle (long)

Output:
  Buffer filled with record data
```

### LESetInfo

```
Input:
  Push InfoPtr (long) - Pointer to LERecord data
  Push LEHandle (long)

Output:
  Record updated from buffer
```

## Notes

1. **LENew** creates record and allocates text buffer.

2. **LEIdle** must be called regularly for caret blinking.

3. **LEClick** handles all mouse interaction.

4. **LEKey** handles all keyboard input.

5. **Password mode** set by modifying lePWChar field.

6. **Clipboard operations** use text scrap (type 0).

7. **Selection** is zero-indexed character positions.

8. **Horizontal scrolling** automatic for long text.

## References

- GSToolbox/LineEdit/
- Apple IIGS Toolbox Reference Volume 2