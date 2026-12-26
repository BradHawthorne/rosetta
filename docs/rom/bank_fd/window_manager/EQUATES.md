# Window Manager Equates (Tool #0E)

| Property | Value |
|----------|-------|
| Component | Window Manager Equates (Tool #0E) |
| Tool Number | $0E (14) |
| Address Range | $FD0000 - $FD3FFF |
| Size | 16,384 bytes |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/WindMgr/WindMgrEquates.asm` |


Source: `GSToolbox/WindMgr/WindMgrEquates.asm`
Version: 3.0
Tool Number: $0E (14)

## Constants

| Name | Value | Description |
|------|-------|-------------|
| WindToolNum | $0E | Tool set number (14) |
| TRUE | $FFFF | Boolean true |
| FALSE | $0000 | Boolean false |
| WHEADERSIZE | $D4 | Window record header size (212 bytes) |
| RECTSIZE | $08 | Rectangle size (8 bytes) |
| LOCINFO | $10 | LocInfo record size (16 bytes) |
| exTaskRecSize | $2E | Extended task record size |

## Window Record Structure (212 bytes)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | wNext | 4 | Pointer to next window (0=bottom) |
| $04 | wPort | 170 | Window's GrafPort |
| $AE | wDefProc | 4 | Window definition procedure address |
| $B2 | wRefCon | 4 | Application reference value |
| $B6 | wContDraw | 4 | Content draw routine address |
| $BA | wReserved | 4 | Reserved |
| $BE | wStrucRgn | 4 | Handle to structure region |
| $C2 | wContRgn | 4 | Handle to content region |
| $C6 | wUpdateRgn | 4 | Handle to update region |
| $CA | wControls | 4 | Pointer to content controls |
| $CE | wFrameCtls | 4 | Pointer to frame controls |
| $D2 | wFrame | 2 | Window frame flags |

## Window Frame Flags (wFrame)

| Bit | Value | Name | Description |
|-----|-------|------|-------------|
| 15 | $8000 | F_TITLE | Has title bar |
| 14 | $4000 | F_CLOSE | Has close box |
| 13 | $2000 | F_ALERT | Alert window style |
| 12 | $1000 | F_RSCRL | Has right scroll bar |
| 11 | $0800 | F_BSCRL | Has bottom scroll bar |
| 10 | $0400 | F_GROW | Has grow box |
| 9 | $0200 | F_FLEX | Don't change origin on resize |
| 8 | $0100 | F_ZOOM | Has zoom box |
| 7 | $0080 | F_MOVE | Allow drag by title bar |
| 6 | $0040 | F_QCONTENT | Reuse button in content |
| 5 | $0020 | F_VIS | Window is visible |
| 4 | $0010 | F_INFO | Has information bar |
| 3 | $0008 | F_CTL_TIE | Controls tied to window state |
| 2 | $0004 | F_ALLOCATE | Record allocated by WM |
| 1 | $0002 | F_ZOOMED | Window is zoomed |
| 0 | $0001 | F_HILITED | Frame is highlighted |

### Window Kind Flags

| Name | Value | Description |
|------|-------|-------------|
| W_SYSTEM | $8000 | System window |

## Event Codes

| Name | Value | Description |
|------|-------|-------------|
| inNull | $00 | No event |
| inButtDwn | $01 | Button down event |
| inButtUp | $02 | Button up event |
| inKey | $03 | Key event |
| inAutoKey | $05 | Auto-key event |
| inUpdate | $06 | Update event |
| inActWind | $08 | Activate window event |
| inSwitch | $09 | Switch event |
| inAccess | $0A | Desk accessory event |
| inDevice | $0B | Device driver event |

## Modifier Key Flags

| Name | Value | Description |
|------|-------|-------------|
| K_KEYPAD | $2000 | Keypad key |
| K_CTL | $1000 | Control key |
| K_OPTION | $0800 | Option key |
| K_CAPSLOCK | $0400 | Caps Lock |
| K_SHIFT | $0200 | Shift key |
| K_COMMAND | $0100 | Command (Apple) key |
| K_BUTT0 | $0080 | Button 0 |
| K_BUTT1 | $0040 | Button 1 |
| K_CHANGE | $0002 | Change flag |
| K_ACTIVE | $0001 | Active flag |

## TaskMaster Feature Masks

### Low Word (Basic Features)

| Bit | Value | Name | Description |
|-----|-------|------|-------------|
| 0 | $0001 | TM_MENUKEY | Handle menu key equivalents |
| 1 | $0002 | TM_UPDATE | Handle update events |
| 2 | $0004 | TM_FINDW | Find window for clicks |
| 3 | $0008 | TM_MENUSLT | Handle menu selection |
| 4 | $0010 | TM_OPENNDA | Open NDAs |
| 5 | $0020 | TM_SYSCLK | System click handling |
| 6 | $0040 | TM_DRAGW | Drag windows |
| 7 | $0080 | TM_CONTENT | Content clicks |
| 8 | $0100 | TM_CLOSE | Close box handling |
| 9 | $0200 | TM_ZOOM | Zoom box handling |
| 10 | $0400 | TM_GROW | Grow box handling |
| 11 | $0800 | TM_SCROLL | Scroll bar handling |
| 12 | $1000 | TM_SPECIAL | Special menu items |
| 13 | $2000 | TM_CREDRAW | Content redraw |
| 14 | $4000 | TM_INACTIVE | Inactive window clicks |
| 15 | $8000 | TM_INFO | Info bar handling |

### High Word (Extended Features)

| Bit | Value | Name | Description |
|-----|-------|------|-------------|
| 16 | $0001 | tmContentControls | Content controls |
| 17 | $0002 | tmControlKey | Control key handling |
| 18 | $0004 | tmControlMenu | Control menu handling |
| 19 | $0008 | tmMultiClick | Multi-click tracking |
| 20 | $0010 | tmIdleEvents | Idle events |
| 21 | $0020 | tmNoGetNextEvent | Skip GetNextEvent |
| 22 | $0040 | tmModalWindow | Modal window mode |

## TaskMaster Return Codes

| Name | Value | Description |
|------|-------|-------------|
| Null | $0000 | No action needed |
| wInDesk | $0010 | Click on desktop |
| wInMenuBar | $0011 | Click on menu bar |
| wClickCalled | $0012 | SystemClick called |
| winContent | $0013 | Click in content |
| wInDrag | $0014 | Click in drag region |
| wInGrow | $0015 | Click in grow box |
| wInGoAway | $0016 | Click in close box |
| wInZoom | $0017 | Click in zoom box |
| wInInfo | $0018 | Click in info bar |
| wInSpecial | $0019 | Special menu item (250-255) |
| wInDeskItem | $001A | Desk item (1-249) |
| wInFrame | $001B | Click in frame |
| wInactMenu | $001C | Inactive menu item |
| wClosedNDA | $001D | NDA closed |
| wCalledSysEdit | $001E | SystemEdit called |
| wTrackZoom | $001F | Zoom box tracked |
| wHitFrame | $0020 | Frame activated window |
| wInControl | $0021 | Click in control |
| wInControlMenu | $0022 | Control menu item |
| wNotInModal | $0023 | Click outside modal |

## DefProc Commands

| Name | Value | Description |
|------|-------|-------------|
| wDraw | 0 | Draw window frame |
| wHit | 1 | Hit test point |
| wCalcRgns | 2 | Calculate structure/content regions |
| wNew | 3 | Additional initialization |
| wDispose | 4 | Additional disposal |
| wGetDrag | 5 | Get drag routine |
| wGrowFrame | 6 | Draw grow image |
| wRecSize | 7 | Return additional record size |
| wPosition | 8 | Return new portRect |
| wBehind | 9 | Return insertion position |
| wCallDefProc | 10 | Generic defProc call |

## wCallDefProc Request Numbers

### Set Operations (0-11)

| Name | Value | Description |
|------|-------|-------------|
| wSetOrgMask | 0 | Set origin mask |
| wSetMaxGrow | 1 | Set max grow size |
| wSetScroll | 2 | Set scroll values |
| wSetPage | 3 | Set page size |
| wSetInfoRefCon | 4 | Set info bar refcon |
| wSetInfoDraw | 5 | Set info draw routine |
| wSetOrigin | 6 | Set origin |
| wSetDataSize | 7 | Set data size |
| wSetZoomRect | 8 | Set zoom rectangle |
| wSetTitle | 9 | Set title |
| wSetColorTable | 10 | Set color table |
| wSetFrameFlag | 11 | Set frame flag |

### Get Operations (12-24)

| Name | Value | Description |
|------|-------|-------------|
| wGetOrgMask | 12 | Get origin mask |
| wGetMaxGrow | 13 | Get max grow size |
| wGetScroll | 14 | Get scroll values |
| wGetPage | 15 | Get page size |
| wGetInfoRefCon | 16 | Get info bar refcon |
| wGetInfoDraw | 17 | Get info draw routine |
| wGetOrigin | 18 | Get origin |
| wGetDataSize | 19 | Get data size |
| wGetZoomRect | 20 | Get zoom rectangle |
| wGetTitle | 21 | Get title |
| wGetColorTable | 22 | Get color table |
| wGetFrameFlag | 23 | Get frame flag |
| wGetInfoRect | 24 | Get info rectangle |

### Action Operations (25-33)

| Name | Value | Description |
|------|-------|-------------|
| wDrawInfo | 25 | Draw info bar |
| wStartInfoDraw | 26 | Begin info drawing |
| wEndInfoDraw | 27 | End info drawing |
| wZoomWindow | 28 | Zoom window |
| wStartDrawing | 29 | Begin drawing |
| wStartMove | 30 | Begin move |
| wStartGrow | 31 | Begin grow |
| wNewSize | 32 | New size notification |
| wTask | 33 | Task handling |

## Error Codes ($0Exx)

| Name | Value | Description |
|------|-------|-------------|
| paramLenErr | $0E01 | Invalid parameter length |
| allocateErr | $0E02 | Memory allocation failed |
| taskMaskErr | $0E03 | Invalid task mask |
| compileTooLarge | $0E04 | Compiled data too large |
| cantUpdateErr | $0E05 | Cannot update window |

## Zero Page Layout

### Shared with Event Manager (base = $80)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $80 | FlgActive | 2 | Activate event pending |
| $82 | FlgDeActive | 2 | Deactivate event pending |
| $84 | CurActive | 4 | Current active window |
| $88 | CurDeActive | 4 | Deactivated window |
| $8C | CurKind | 2 | Current window kind |

### Window Manager Only

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $8E | topwind | 4 | Top window pointer |
| $92 | deskpatt | 4 | Desktop pattern/color |
| $96 | rect | 8 | Work rectangle |
| $9E | wrect | 8 | Window coordinates |
| $A6 | wind | 4 | Window pointer |
| $AA | wind_color | 4 | Window color table ptr |
| $AE | workptr | 4 | Work pointer |
| $B2 | uncovered | 2 | Redraw whole content flag |
| $B4 | yrat | 2 | Cursor Y position |
| $B6 | xrat | 2 | Cursor X position |
| $B8 | rgnptr | 4 | Region pointer |
| $BC | rgnptr2 | 4 | Region pointer 2 |
| $C0 | GrayRgn | 4 | Desktop region handle |
| $C4 | param | 4 | DefProc parameter |
| $C8 | top_vis | 4 | Top visible window |
| $CC | boxflag | 2 | Close/zoom flag |
| $CE | old_port | 4 | Original port |
| $D2 | save_cnt | 2 | Save port counter |
| $D4 | FloorRgn | 4 | Desktop - windows above |
| $D8 | data | 4 | Data area pointer |
| $DC | MyID | 2 | Memory ID |
| $DE | work | 12 | Work area |
| $EA | AuxInfoHandle | 4 | Auxiliary info handle |

## Extended Task Record

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | taskWhat | 2 | Event code |
| $02 | taskMessage | 4 | Event message |
| $06 | taskWhen | 4 | Event time |
| $0A | taskWhere | 4 | Mouse location (Y, X) |
| $0E | taskModifiers | 2 | Modifier keys |
| $10 | taskData | 4 | TaskMaster return value |
| $14 | taskMask | 4 | Feature mask |
| $18 | lastClickWhen | 4 | Time of last click |
| $1C | clickCount | 2 | Click count |
| $1E | taskData2 | 4 | Additional data |
| $22 | taskData3 | 4 | Additional data |
| $26 | taskData4 | 4 | Additional data |
| $2A | lastClicky | 2 | Y of last button down |
| $2C | lastClickx | 2 | X of last button down |

## Control Record Offsets

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | CtlNext | 4 | Next control pointer |
| $04 | CtlOwner | 4 | Owner window pointer |
| $08 | CtlRect | 8 | Control rectangle |
| $10 | CtlFlag | 1 | Control flags |
| $11 | CtlHilite | 1 | Hilite state |
| $12 | CtlValue | 2 | Current value |
| $14 | CtlProc | 4 | Control defProc |
| $18 | CtlAction | 4 | Action procedure |
| $1C | CtlData | 4 | Control data |
| $20 | CtlrefCon | 4 | Reference constant |
| $24 | CtlColor | 4 | Color table pointer |

## Control Part Codes

| Name | Value | Description |
|------|-------|-------------|
| BUTT_PART | 2 | Button part |
| CHECK_PART | 3 | Checkbox part |
| UP_PART | 5 | Up arrow |
| DOWN_PART | 6 | Down arrow |
| UPP_PART | 7 | Page up |
| DOWNP_PART | 8 | Page down |
| GROW_PART | 10 | Grow region |
| THUMB_PART | 129 | Thumb |

## System Addresses

| Address | Name | Description |
|---------|------|-------------|
| $E10064 | IncBusyFlg | Increment busy flag |
| $E10068 | DecBusyFlg | Decrement busy flag |

## References

- GSToolbox/WindMgr/WindMgrEquates.asm
- Apple IIGS Toolbox Reference Volume 1