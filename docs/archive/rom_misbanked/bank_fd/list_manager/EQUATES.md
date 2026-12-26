# List Manager Equates (Tool #1C)

| Property | Value |
|----------|-------|
| Component | List Manager Equates (Tool #1C) |
| Tool Number | $1C (28) |
| ROM Versions | 1.0 |
| Source Files | `GSToolbox/ListMgr/` |


Source: `GSToolbox/ListMgr/`
Version: 1.0
Tool Number: $1C (28)

## Constants

| Name | Value | Description |
|------|-------|-------------|
| ListToolNum | $1C | Tool set number (28) |
| ListVersion | $0100 | Version 1.0 |

## List Control Record

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | CtlNext | 4 | Next control in chain |
| $04 | CtlOwner | 4 | Owner window pointer |
| $08 | CtlRect | 8 | Control bounding rectangle |
| $10 | CtlFlag | 1 | Control flags |
| $11 | CtlHilite | 1 | Highlight state |
| $12 | CtlValue | 2 | Control value |
| $14 | CtlProc | 4 | Definition procedure |
| $18 | CtlAction | 4 | Action procedure |
| $1C | CtlData | 4 | Control data |
| $20 | CtlRefCon | 4 | Reference constant |
| $24 | CtlColor | 4 | Color table pointer |
| $28 | CtlMemDraw | 4 | Member draw routine |
| $2C | CtlMemHeight | 2 | Member height in pixels |
| $2E | CtlMemSize | 2 | Member record size |
| $30 | CtlList | 4 | Pointer to list record |
| $34 | CtlListBar | 4 | Scroll bar handle |

## List Record Structure

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | ListRect | 8 | Enclosing rectangle |
| $08 | ListSize | 2 | Total members in list |
| $0A | ListView | 2 | Members visible at once |
| $0C | ListType | 2 | List type flags |
| $0E | ListStart | 2 | First visible member |
| $10 | ListCtl | 4 | Handle of list control |
| $14 | ListDraw | 4 | Custom draw routine |
| $18 | ListMemHeight | 2 | Member height (pixels) |
| $1A | ListMemSize | 2 | Member record size |
| $1C | ListPointer | 4 | Pointer to member array |
| $20 | ListRefCon | 4 | List reference constant |
| $24 | ListScrollClr | 4 | Scroll bar color table |

## Member Record

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | memPtr | 4 | Pointer to member data |
| $04 | memFlag | 2 | Member flags |

## Member Flags (memFlag)

| Bit | Value | Name | Description |
|-----|-------|------|-------------|
| 7 | $80 | MEM_SEL | Member is selected |
| 6 | $40 | MEM_DISABLE | Member is disabled |
| 5 | $20 | MEM_NEVER | Can never be selected |

## List Type Flags (ListType)

| Value | Name | Description |
|-------|------|-------------|
| $0000 | singleSelect | Single selection only |
| $0001 | multipleSelect | Multiple selection |
| $0002 | extendSelect | Shift-click extends |
| $0004 | noDisjoint | No disjoint selection |

## DefProc Commands

| Value | Name | Description |
|-------|------|-------------|
| 0 | drawCtl | Draw the list |
| 1 | calcCRect | Calculate content rect |
| 2 | testCtl | Hit test |
| 3 | initCtl | Initialize control |
| 4 | dispCtl | Dispose control |
| 5 | posCtl | Position changed |
| 6 | thumbCtl | Thumb setup |
| 7 | dragCtl | Dragging |
| 8 | autoTrack | Auto-tracking |
| 9 | newValue | New value set |
| 10 | setParams | Set min/max |
| 11 | moveCtl | Move control |
| 12 | recSize | Get record size |

## Internal Commands

| Value | Name | Description |
|-------|------|-------------|
| $8000 | ListFirst | First in list |
| $8001 | ListNew | New list |
| $8002 | ListDrawMem | Draw member |

## Color Table Offsets

| Offset | Name | Description |
|--------|------|-------------|
| $00 | FrameClr | Frame/outline color |
| $02 | NorTextClr | Normal text color |
| $04 | SelTextClr | Selected text color |
| $06 | NorBackClr | Normal background |
| $08 | SelBackClr | Selected background |

## Keyboard Navigation

| Key | Action |
|-----|--------|
| Up Arrow | Select previous item |
| Down Arrow | Select next item |
| Page Up | Scroll up one page |
| Page Down | Scroll down one page |
| Home | Go to first item |
| End | Go to last item |

## Part Codes

| Value | Name | Description |
|-------|------|-------------|
| 0 | noPart | No part hit |
| 1 | inMember | In member area |
| 2 | inScrollBar | In scroll bar |

## Member Draw Callback

```
Member Draw Routine:
  Input:
    - Member data pointer
    - Member rectangle
    - Selection state

  Responsibility:
    - Draw member content
    - Handle highlighting
```

## Resource Types

| Value | Name | Description |
|-------|------|-------------|
| $801C | rListRef | List reference |
| $801D | rCString | C string member |
| $8006 | rPString | Pascal string member |

## Error Codes ($1Cxx)

| Value | Name | Description |
|-------|------|-------------|
| $1C01 | badItemNumber | Invalid member number |
| $1C02 | listRejectEvent | Event rejected |

## Selection Return Values

| Value | Meaning |
|-------|---------|
| $FFFF | No member selected |
| 0-n | Member index (0-based) |

## System Addresses

| Address | Name | Description |
|---------|------|-------------|
| $E10064 | IncBusyFlg | Increment busy flag |
| $E10068 | DecBusyFlg | Decrement busy flag |

## References

- GSToolbox/ListMgr/
- Apple IIGS Toolbox Reference Volume 3