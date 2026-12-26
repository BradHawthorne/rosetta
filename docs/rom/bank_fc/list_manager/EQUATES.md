# List Manager Equates

| Property | Value |
|----------|-------|
| Component | List Manager Equates |
| Address Range | $FCF000 - $FCFEFF |
| Size | 3,840 bytes |


ROM Banks: $FC (Tool #1C)
Verified against: Apple IIGS ROM

## Tool Information

| Equate | Value | Description |
|--------|-------|-------------|
| ListTool | $1C | List Manager tool number |
| LIST_DISPATCH | $E11C00 | Toolbox dispatch entry |

## Function Numbers

| Equate | Value | Function |
|--------|-------|----------|
| _ListBootInit | $011C | Boot initialization (ROM only) |
| _ListStartUp | $021C | Initialize for application |
| _ListShutDown | $031C | Release resources |
| _ListVersion | $041C | Get version |
| _ListReset | $051C | Reset List Manager |
| _ListStatus | $061C | Get status |
| _CreateList | $091C | Create new list |
| _DisposeList | $0A1C | Dispose list |
| _AddToList | $0B1C | Add cell to list |
| _SetListEntry | $0C1C | Set cell data |
| _GetListEntry | $0D1C | Get cell data |
| _DeleteFromList | $0E1C | Delete cell |
| _SetListSelect | $0F1C | Set selection |
| _GetListSelect | $101C | Get selection |
| _GetFirstSelect | $111C | Get first selected |
| _GetNextSelect | $121C | Get next selected |
| _DrawList | $131C | Redraw list |
| _DrawListCell | $141C | Redraw cell |
| _ListScroll | $151C | Scroll list |
| _ListAutoScroll | $161C | Auto-scroll to selection |
| _ListClick | $171C | Handle click |
| _ListKey | $181C | Handle key |
| _ListActivate | $191C | Activate/deactivate |
| _ListSetBounds | $1A1C | Set list bounds |
| _ListGetBounds | $1B1C | Get list bounds |

## List Record Offsets

| Equate | Offset | Size | Description |
|--------|--------|------|-------------|
| listBounds | $00 | 8 | Bounding rectangle |
| cellWidth | $08 | 2 | Cell width in pixels |
| cellHeight | $0A | 2 | Cell height in pixels |
| numRows | $0C | 2 | Number of rows |
| numCols | $0E | 2 | Number of columns |
| firstRow | $10 | 2 | First visible row |
| firstCol | $12 | 2 | First visible column |
| selRow | $14 | 2 | Current selection row |
| selCol | $16 | 2 | Current selection column |
| selType | $18 | 2 | Selection type |
| vScrollH | $1A | 4 | Vertical scroll handle |
| hScrollH | $1E | 4 | Horizontal scroll handle |
| drawProc | $22 | 4 | Custom draw procedure |
| dataHandle | $26 | 4 | Cell data handle |
| refCon | $2A | 4 | User-defined value |
| flags | $2E | 2 | List flags |
| listRecSize | $30 | - | Record size (48 bytes) |

## Selection Types

| Equate | Value | Description |
|--------|-------|-------------|
| selSingle | $0000 | Single selection |
| selMultiple | $0001 | Multiple selection |
| selExtended | $0002 | Extended selection |
| selNoSelect | $0003 | No selection (display only) |

## List Flags

| Equate | Value | Bit | Description |
|--------|-------|-----|-------------|
| listDrawn | $0001 | 0 | List needs redraw |
| listActive | $0002 | 1 | List has focus |
| listHasVScroll | $0004 | 2 | Has vertical scroll |
| listHasHScroll | $0008 | 3 | Has horizontal scroll |
| listAutoScroll | $0010 | 4 | Auto-scroll on select |
| listDrawBorder | $0020 | 5 | Draw 3D border |
| listMultiSelect | $0040 | 6 | Multiple selection enabled |
| listDisabled | $0080 | 7 | List is disabled |

## Cell Data Structure

Each cell's data in the data handle:

| Equate | Offset | Size | Description |
|--------|--------|------|-------------|
| cellDataLen | $00 | 2 | Data length |
| cellData | $02 | ... | Actual data |

## Key Codes (for ListKey)

| Equate | Value | Description |
|--------|-------|-------------|
| listKeyUp | $0B | Up arrow |
| listKeyDown | $0A | Down arrow |
| listKeyLeft | $08 | Left arrow |
| listKeyRight | $15 | Right arrow |
| listKeyPageUp | $0B | Page up (with modifier) |
| listKeyPageDown | $0A | Page down (with modifier) |
| listKeyHome | $01 | Home |
| listKeyEnd | $04 | End |
| listKeyReturn | $0D | Return (confirm) |

## Modifier Flags

| Equate | Value | Description |
|--------|-------|-------------|
| listModShift | $0001 | Shift key (extend) |
| listModCommand | $0004 | Command key (toggle) |

## Click Results

| Equate | Value | Description |
|--------|-------|-------------|
| listSingleClick | $0000 | Single click |
| listDoubleClick | $0001 | Double click |

## Error Codes

| Equate | Value | Description |
|--------|-------|-------------|
| listBadList | $1C01 | Invalid list handle |
| listBadCell | $1C02 | Invalid cell index |
| listNoMem | $1C03 | Memory allocation failed |
| listBadData | $1C04 | Invalid cell data |
| listNotStarted | $1C05 | List Manager not started |

## System Globals (Bank $E1)

| Equate | Address | Description |
|--------|---------|-------------|
| ListDoubleTime | $E11D00 | Double-click interval |
| ListActiveList | $E11D04 | Currently active list |

## Default Constants

| Equate | Value | Description |
|--------|-------|-------------|
| defCellWidth | 200 | Default cell width |
| defCellHeight | 16 | Default cell height |
| maxCellData | 255 | Maximum cell data size |
| listScrollAmt | 3 | Scroll amount (cells) |

## Draw Procedure Parameters

Stack frame for custom draw proc:

| Equate | Offset | Size | Description |
|--------|--------|------|-------------|
| dpListHandle | $04 | 4 | List handle |
| dpCellRect | $08 | 4 | Pointer to cell rect |
| dpRow | $0C | 2 | Cell row |
| dpColumn | $0E | 2 | Cell column |
| dpDataPtr | $10 | 4 | Pointer to cell data |
| dpDataLen | $14 | 2 | Cell data length |
| dpSelected | $16 | 2 | Cell is selected |
