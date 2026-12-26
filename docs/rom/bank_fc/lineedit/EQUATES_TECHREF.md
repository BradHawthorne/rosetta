# LineEdit Equates

| Property | Value |
|----------|-------|
| Component | LineEdit Equates |
| Address Range | $FC5000 - $FC5FFF |
| Size | 4,096 bytes |


ROM Banks: $FC (Tool #14)
Verified against: Apple IIGS ROM

## Tool Information

| Equate | Value | Description |
|--------|-------|-------------|
| LineEditTool | $14 | LineEdit tool number |
| LE_DISPATCH | $E11400 | Toolbox dispatch entry |

## Function Numbers

| Equate | Value | Function |
|--------|-------|----------|
| _LEBootInit | $0114 | Boot initialization (ROM only) |
| _LEStartUp | $0214 | Initialize for application |
| _LEShutDown | $0314 | Release resources |
| _LEVersion | $0414 | Get version |
| _LEReset | $0514 | Reset LineEdit |
| _LEStatus | $0614 | Get status |
| _LENew | $0914 | Create new LE field |
| _LEDispose | $0A14 | Dispose LE field |
| _LEGetText | $0B14 | Get text handle |
| _LESetText | $0C14 | Set text content |
| _LEGetTextLen | $0D14 | Get text length |
| _LEKey | $0E14 | Process keystroke |
| _LEClick | $0F14 | Process mouse click |
| _LECut | $1014 | Cut to scrap |
| _LECopy | $1114 | Copy to scrap |
| _LEPaste | $1214 | Paste from scrap |
| _LEDelete | $1314 | Delete selection |
| _LESetSelect | $1414 | Set selection range |
| _LEGetSelect | $1514 | Get selection range |
| _LEActivate | $1614 | Activate field |
| _LEDeactivate | $1714 | Deactivate field |
| _LEUpdate | $1814 | Redraw field |
| _LEIdle | $1914 | Blink cursor |
| _LEScroll | $1A14 | Scroll text |
| _LEFromScrap | $1B14 | Get text from scrap |
| _LEToScrap | $1C14 | Put text to scrap |

## LE Record Offsets

| Equate | Offset | Size | Description |
|--------|--------|------|-------------|
| leNext | $00 | 4 | Next LE record pointer |
| leHandle | $04 | 4 | Text data handle |
| leMaxChars | $08 | 4 | Maximum characters |
| leRect | $0C | 8 | Bounding rectangle |
| leSelStart | $14 | 2 | Selection start |
| leSelEnd | $16 | 2 | Selection end |
| leLineHite | $18 | 2 | Line height |
| leFlags | $1A | 2 | LE flags |
| lePort | $1C | 4 | GrafPort pointer |
| leRecSize | $20 | - | Record size (32 bytes) |

## LE Flags

| Equate | Value | Bit | Description |
|--------|-------|-----|-------------|
| leActive | $0001 | 0 | Field has focus |
| lePassword | $0002 | 1 | Password mode (bullets) |
| leReadOnly | $0004 | 2 | Read-only field |
| leNoBorder | $0008 | 3 | Don't draw border |
| leLeftJust | $0010 | 4 | Left-justify text |
| leCenter | $0020 | 5 | Center text |
| leRightJust | $0040 | 6 | Right-justify text |
| leAutoScroll | $0080 | 7 | Auto-scroll when full |
| leDirty | $0100 | 8 | Text has changed |
| leSelected | $0200 | 9 | Has selection |

## Justification Masks

| Equate | Value | Description |
|--------|-------|-------------|
| leJustMask | $0070 | Justification bits mask |
| leJustLeft | $0010 | Left justification |
| leJustCenter | $0020 | Center justification |
| leJustRight | $0040 | Right justification |

## Key Codes (for LEKey)

| Equate | Value | Description |
|--------|-------|-------------|
| leLeftArrow | $08 | Left arrow key |
| leRightArrow | $15 | Right arrow key |
| leBackspace | $7F | Delete backward |
| leDelete | $08 | Delete forward |
| leReturn | $0D | Return (end edit) |
| leTab | $09 | Tab (next field) |

## Modifier Flags

| Equate | Value | Description |
|--------|-------|-------------|
| leModShift | $0001 | Shift key |
| leModOption | $0002 | Option key |
| leModCommand | $0004 | Command key |
| leModControl | $0008 | Control key |

## Selection Constants

| Equate | Value | Description |
|--------|-------|-------------|
| leSelNone | $0000 | No selection |
| leSelAll | $FFFF | Select all (use with start=0) |

## Cursor Blink Rate

| Equate | Value | Description |
|--------|-------|-------------|
| leCursorRate | 30 | Heartbeats between blinks (~0.5 sec) |

## Error Codes

| Equate | Value | Description |
|--------|-------|-------------|
| leBadRec | $1401 | Invalid LE record |
| leNotActive | $1402 | Field not active |
| leTextFull | $1403 | Max length reached |
| leNoSelection | $1404 | No text selected |
| leNotStarted | $1405 | LineEdit not started |
| leBadParam | $1406 | Invalid parameter |

## System Globals (Bank $E1)

| Equate | Address | Description |
|--------|---------|-------------|
| LEActiveField | $E11900 | Currently active LE field |
| LECursorState | $E11904 | Cursor visibility flag |
| LEBlinkCount | $E11906 | Blink countdown |

## Text Limits

| Equate | Value | Description |
|--------|-------|-------------|
| leMinLength | 1 | Minimum max length |
| leMaxLength | 255 | Maximum max length (Pascal string) |
| leDefaultMax | 32 | Default max length |

## Scrap Type

| Equate | Value | Description |
|--------|-------|-------------|
| textScrap | $54455854 | 'TEXT' scrap type |
