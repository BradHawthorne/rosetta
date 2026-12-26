# List Manager Function Address Map

| Property | Value |
|----------|-------|
| Component | List Manager Function Address Map |
| Tool Number | $1C |
| Address Range | $FCF000 - $FCFEFF |
| Size | 3,840 bytes |


ROM: Apple IIGS ROM
Tool Number: $1C

## Dispatch Entry

| Address | Label | Description |
|---------|-------|-------------|
| $E11C00 | LIST_DISPATCH | List Manager toolbox dispatch |

## Boot/Startup Functions ($FCB000-$FCB1FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FCB000 | ListBootInit | $011C | Cold boot initialization |
| $FCB040 | ListStartUp | $021C | Initialize for application |
| $FCB080 | ListShutDown | $031C | Release resources |
| $FCB0C0 | ListVersion | $041C | Return version |
| $FCB100 | ListReset | $051C | Reset List Manager |
| $FCB140 | ListStatus | $061C | Return status |

## List Creation ($FCB200-$FCB4FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FCB200 | CreateList | $091C | Create new list |
| $FCB220 | AllocListRec | - | Allocate list record |
| $FCB260 | InitListRec | - | Initialize record fields |
| $FCB2A0 | AllocDataHandle | - | Allocate cell data storage |
| $FCB2E0 | CreateScrollBars | - | Create scroll bar controls |
| $FCB320 | DisposeList | $0A1C | Dispose list |
| $FCB360 | DisposeScrollBars | - | Dispose scroll bars |
| $FCB3A0 | FreeDataHandle | - | Free cell data |
| $FCB3E0 | FreeListRec | - | Free list record |

## Cell Data Management ($FCB500-$FCB7FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FCB500 | AddToList | $0B1C | Add cell to end |
| $FCB540 | GrowDataHandle | - | Expand data storage |
| $FCB580 | AppendCellData | - | Append new cell |
| $FCB5C0 | SetListEntry | $0C1C | Set cell data |
| $FCB600 | FindCellOffset | - | Calculate cell offset |
| $FCB640 | WriteCellData | - | Write to cell |
| $FCB680 | GetListEntry | $0D1C | Get cell data |
| $FCB6C0 | ReadCellData | - | Read from cell |
| $FCB700 | DeleteFromList | $0E1C | Delete cell |
| $FCB740 | ShiftCellsUp | - | Move cells after delete |
| $FCB780 | ShrinkDataHandle | - | Compact data storage |

## Selection Management ($FCB800-$FCBAFF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FCB800 | SetListSelect | $0F1C | Set cell selection |
| $FCB840 | MarkCellSelect | - | Mark cell selected |
| $FCB880 | GetListSelect | $101C | Get cell selection |
| $FCB8C0 | TestCellSelect | - | Test selection state |
| $FCB900 | GetFirstSelect | $111C | Get first selected |
| $FCB940 | ScanForSelected | - | Search selection bitmap |
| $FCB980 | GetNextSelect | $121C | Get next selected |
| $FCB9C0 | ContinueScan | - | Continue selection scan |
| $FCBA00 | ClearSelection | - | Clear all selection |
| $FCBA40 | SelectAll | - | Select all cells |

## Display ($FCBB00-$FCBDFF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FCBB00 | DrawList | $131C | Redraw entire list |
| $FCBB40 | DrawVisibleCells | - | Draw visible cells only |
| $FCBB80 | DrawListBorder | - | Draw 3D border |
| $FCBBC0 | DrawListCell | $141C | Redraw single cell |
| $FCBC00 | CalcCellRect | - | Calculate cell rectangle |
| $FCBC40 | DrawCellContent | - | Draw cell (default or proc) |
| $FCBC80 | DrawDefaultCell | - | Default text drawing |
| $FCBCC0 | DrawSelection | - | Draw selection highlight |
| $FCBD00 | InvertCell | - | Invert cell for selection |

## Scrolling ($FCBE00-$FCBFFF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FCBE00 | ListScroll | $151C | Scroll by cells |
| $FCBE40 | UpdateFirstVisible | - | Update first visible |
| $FCBE80 | UpdateScrollBars | - | Sync scroll bar values |
| $FCBEC0 | ListAutoScroll | $161C | Scroll to selection |
| $FCBF00 | CalcScrollToCell | - | Calculate scroll amount |
| $FCBF40 | SmoothScroll | - | Animated scroll |

## Event Handling ($FCC000-$FCC2FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FCC000 | ListClick | $171C | Handle mouse click |
| $FCC040 | PointToCell | - | Convert point to cell |
| $FCC080 | HandleSingleClick | - | Process single click |
| $FCC0C0 | HandleShiftClick | - | Extend selection |
| $FCC100 | HandleCommandClick | - | Toggle selection |
| $FCC140 | CheckDoubleClick | - | Test for double-click |
| $FCC180 | TrackMouse | - | Track drag selection |
| $FCC1C0 | ListKey | $181C | Handle keyboard |
| $FCC200 | KeyToCell | - | Map key to cell change |
| $FCC240 | HandleArrowKey | - | Process arrow keys |
| $FCC280 | HandlePageKey | - | Process page up/down |
| $FCC2C0 | ListActivate | $191C | Activate/deactivate |

## List Bounds ($FCC300-$FCC3FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FCC300 | ListSetBounds | $1A1C | Set list bounds |
| $FCC340 | RecalcVisible | - | Recalculate visible cells |
| $FCC380 | ListGetBounds | $1B1C | Get list bounds |

## Default Cell Drawing

```asm
; DrawDefaultCell: Standard text cell
; Input: Cell rect, data pointer, length, selected
DrawDefaultCell PROC
                ; Set up port
                LDA dpSelected
                BEQ @notSelected
                ; Draw selection background
                PushLong CellRect
                _PaintRect

@notSelected    ; Draw text
                LDA dpDataLen
                BEQ @empty

                ; Move to text baseline
                LDA CellRect
                CLC
                ADC #2              ; Left margin
                PHA
                LDA CellRect+2      ; Top
                CLC
                ADC CellHeight
                SEC
                SBC #3              ; Descent
                PHA
                _MoveTo

                ; Draw string
                PushLong dpDataPtr
                _DrawString

@empty          RTS
                ENDP
```

## Calling Convention

Standard toolbox calling convention:

**Example - Create and populate list:**
```asm
        ; Create list
        PushLong #ListRect
        PushWord #200           ; Cell width
        PushWord #16            ; Cell height
        PushWord #0             ; 0 rows initially
        PushWord #1             ; 1 column
        PushWord #listHasVScroll+listDrawBorder
        PushLong #0             ; Default draw
        PushLong #0             ; RefCon
        PushLong #0             ; Space for handle
        LDX #$091C              ; _CreateList
        JSL $E10000
        PullLong ListHandle

        ; Add items
        PushLong ListHandle
        PushWord ItemLen
        PushLong #ItemText
        LDX #$0B1C              ; _AddToList
        JSL $E10000
```
