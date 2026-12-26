# List Manager - Bank $FC Technical Reference

| Property | Value |
|----------|-------|
| Component | List Manager - Bank $FC Technical Reference |
| Tool Number | $1C |
| Address Range | $FCF000 - $FCFEFF |
| Size | 3,840 bytes |
| ROM Versions | ROM 01/03/04 compatible |


ROM Address: $FCB000 - $FCBFFF (4KB)
Tool Number: $1C
Version: ROM 01/03/04 compatible

## Overview

The List Manager provides scrollable list controls for displaying and selecting items from a collection, handling drawing, scrolling, selection, and user interaction.

**Key Capabilities:**
- Single and multiple selection modes
- Automatic scrolling and display
- Custom cell drawing support
- Keyboard navigation
- Integration with scroll bars

## Historical Context: The List Box Control (1984-1986)

### Before List Manager: Text Menus

Early interfaces used numbered text menus:

```
Apple II (1983):                     IIGS List (1986):
┌─────────────────────────┐          ┌───────────────────────────┐
│ SELECT FILE:            │          │ ┌───────────────────┐ ▲ │ │
│                         │          │ │ Document.txt      │ █ │ │
│ 1. DOCUMENT.TXT         │          │ │ Letter.txt        │ █ │ │
│ 2. LETTER.TXT           │          │ │ Notes.txt         │ █ │ │
│ 3. NOTES.TXT            │          │ │ Report.txt        │   │ │
│ 4. REPORT.TXT           │          │ │ Spreadsheet.txt   │ ░ │ │
│                         │          │ └───────────────────┘ ▼ │ │
│ ENTER CHOICE: _         │          └───────────────────────────┘
└─────────────────────────┘             Click to select, scroll to see more
```

### Standard File Dialog Integration

The List Manager powers the file list in Standard File dialogs:

```
┌──────────────────────────────────────────────────────────────┐
│ Open                                                          │
├──────────────────────────────────────────────────────────────┤
│                                                               │
│   ┌─────────────────────────────────┐                        │
│   │ 📄 Chapter 1.txt                │▲│ ◄── List Manager    │
│   │ 📄 Chapter 2.txt                │ │     control          │
│   │ 📁 Graphics                     │█│                      │
│   │ 📄 Index.txt                    │ │                      │
│   │ 📄 README.txt                   │░│                      │
│   └─────────────────────────────────┘▼│                      │
│                                                               │
│   📁 Desktop                    [ Eject ] [ Desktop ]        │
│                                 [ Cancel ] [  Open  ]        │
└──────────────────────────────────────────────────────────────┘
```

## List Record Structure

```
Offset  Size  Name         Description
------  ----  -----------  --------------------------------
$00     8     listBounds   List bounding rectangle
$08     8     cellSize     Cell dimensions (width, height)
$10     4     numCells     Number of cells (rows, columns)
$14     4     firstVisible First visible cell
$18     4     selection    Current selection (row, column)
$1C     2     selType      Selection type flags
$1E     4     scrollBars   Scroll bar handles (H, V)
$26     4     userProc     Custom draw procedure
$2A     4     dataHandle   Handle to cell data
$2E     4     refCon       User-defined value
$32     2     flags        List flags
```

## Selection Types

| Value | Type | Description |
|-------|------|-------------|
| $0000 | Single | One cell at a time |
| $0001 | Multiple | Multiple cells (Shift-click) |
| $0002 | Extended | Extended selection (Mac-style) |
| $0003 | NoSelect | Display only, no selection |

## List Flags

| Bit | Mask | Name | Description |
|-----|------|------|-------------|
| 0 | $0001 | listDrawn | List needs redraw |
| 1 | $0002 | listActive | List has focus |
| 2 | $0004 | listHasVScroll | Has vertical scroll bar |
| 3 | $0008 | listHasHScroll | Has horizontal scroll bar |
| 4 | $0010 | listAutoScroll | Auto-scroll on selection |
| 5 | $0020 | listDrawBorder | Draw 3D border |

## API Reference

### Initialization

#### ListBootInit ($011C) - ROM-only
Initialize List Manager during cold boot.
**Never call from applications.**

#### ListStartUp ($021C)
Initialize List Manager for application use.
```
Input:  None
Output: A = error code
```

#### ListShutDown ($031C)
Release List Manager resources.
```
Input:  None
Output: A = error code
```

### List Creation

#### CreateList ($091C)
Create a new list control.
```
Input:  Stack - Bounds rect pointer (long)
               Cell size (long: width, height)
               Num cells (long: rows, columns)
               Scroll bars (word: flags)
               Draw proc (long, or 0 for default)
               RefCon (long)
               Space for result (long)
Output: Stack - List handle (long)
        A = error code
```

#### DisposeList ($0A1C)
Dispose of a list control.
```
Input:  Stack - List handle (long)
Output: A = error code
```

### Cell Data

#### AddToList ($0B1C)
Add cell to end of list.
```
Input:  Stack - List handle (long)
               Data length (word)
               Data pointer (long)
Output: A = error code
```

#### SetListEntry ($0C1C)
Set cell data at index.
```
Input:  Stack - List handle (long)
               Row (word)
               Column (word)
               Data length (word)
               Data pointer (long)
Output: A = error code
```

#### GetListEntry ($0D1C)
Get cell data at index.
```
Input:  Stack - List handle (long)
               Row (word)
               Column (word)
               Buffer pointer (long)
               Space for length (word)
Output: Stack - Data length (word)
        Buffer filled with data
```

#### DeleteFromList ($0E1C)
Delete cell from list.
```
Input:  Stack - List handle (long)
               Row (word)
               Column (word)
Output: A = error code
```

### Selection

#### SetListSelect ($0F1C)
Set selection state of a cell.
```
Input:  Stack - List handle (long)
               Row (word)
               Column (word)
               Selected (word: 0 or 1)
Output: A = error code
```

#### GetListSelect ($101C)
Get selection state of a cell.
```
Input:  Stack - List handle (long)
               Row (word)
               Column (word)
               Space for result (word)
Output: Stack - Selected (word)
```

#### GetFirstSelect ($111C)
Get first selected cell.
```
Input:  Stack - List handle (long)
               Space for row (word)
               Space for column (word)
Output: Stack - Row, Column (or -1 if none)
```

#### GetNextSelect ($121C)
Get next selected cell after given position.
```
Input:  Stack - List handle (long)
               Previous row (word)
               Previous column (word)
               Space for row (word)
               Space for column (word)
Output: Stack - Row, Column (or -1 if none)
```

### Display

#### DrawList ($131C)
Redraw entire list.
```
Input:  Stack - List handle (long)
Output: A = error code
```

#### DrawListCell ($141C)
Redraw single cell.
```
Input:  Stack - List handle (long)
               Row (word)
               Column (word)
Output: A = error code
```

#### ListScroll ($151C)
Scroll list by cells.
```
Input:  Stack - List handle (long)
               Delta rows (word)
               Delta columns (word)
Output: A = error code
```

#### ListAutoScroll ($161C)
Scroll to make selection visible.
```
Input:  Stack - List handle (long)
Output: A = error code
```

### Event Handling

#### ListClick ($171C)
Handle mouse click in list.
```
Input:  Stack - List handle (long)
               Point (long)
               Modifiers (word)
Output: A = 0 if single-click, non-zero if double-click
```

#### ListKey ($181C)
Handle keyboard input.
```
Input:  Stack - List handle (long)
               Key code (word)
               Modifiers (word)
Output: A = error code
```

#### ListActivate ($191C)
Activate list (show selection).
```
Input:  Stack - List handle (long)
               Active (word)
Output: A = error code
```

## Custom Draw Procedure

For custom cell rendering:

```asm
; Custom draw procedure
; Input: Stack - List handle (long)
;               Cell rect pointer (long)
;               Row (word)
;               Column (word)
;               Data pointer (long)
;               Data length (word)
; Output: None

MyDrawProc      PROC
                ; Get parameters
                PHB
                PHD
                TSC
                TCD

                ; Draw cell content
                LDA DataLen
                BEQ @empty

                ; Draw icon based on file type
                ; Draw text
                ; etc.

@empty          PLD
                PLB
                RTL
                ENDP
```

## Keyboard Navigation

The List Manager responds to these keys:

| Key | Action |
|-----|--------|
| Up Arrow | Select previous row |
| Down Arrow | Select next row |
| Page Up | Scroll up one page |
| Page Down | Scroll down one page |
| Home | Select first cell |
| End | Select last cell |
| Return | Confirm selection (double-click) |

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $1C01 | listBadList | Invalid list handle |
| $1C02 | listBadCell | Invalid cell index |
| $1C03 | listNoMem | Memory allocation failed |
| $1C04 | listBadData | Invalid cell data |

## Common Usage Pattern

### File List Example

```asm
; Create a file list
        PushLong #ListRect      ; Bounds
        PushWord #200           ; Cell width
        PushWord #16            ; Cell height
        PushWord #0             ; Start with 0 rows
        PushWord #1             ; 1 column
        PushWord #listHasVScroll+listDrawBorder
        PushLong #FileDrawProc  ; Custom draw
        PushLong #0             ; RefCon
        PushLong #0             ; Space for handle
        _CreateList
        PullLong FileListHandle

; Add files to list
@loop   ; For each file...
        PushLong FileListHandle
        PushWord FileNameLen
        PushLong #FileName
        _AddToList
        ; ... next file

; Handle click
        PushLong FileListHandle
        PushLong ClickPoint
        PushWord Modifiers
        _ListClick
        CMP #0
        BNE @doubleClick
        BRA @done

@doubleClick
        ; Open selected file
        ; ...
```

## Historical Notes

The List Manager established patterns still used today:

1. **Virtualization**: Only visible cells are drawn
2. **Lazy Loading**: Cell data can be loaded on demand
3. **Custom Renderers**: Draw procedure allows icons, colors
4. **Multiple Selection**: Shift/Cmd-click patterns
5. **Keyboard Access**: Full keyboard navigation
