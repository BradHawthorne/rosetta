# Control Manager Equates (Tool #10)

| Property | Value |
|----------|-------|
| Component | Control Manager Equates (Tool #10) |
| Tool Number | $10 (16) |
| Address Range | $FD7000 - $FDAFFF |
| Size | 16,384 bytes |
| ROM Versions | 3.2 |
| Source Files | `GSToolbox/ControlMgr/equates.asm` |


Source: `GSToolbox/ControlMgr/equates.asm`
Version: 3.2
Tool Number: $10 (16)

## Constants

| Name | Value | Description |
|------|-------|-------------|
| CtlToolNum | $10 | Tool set number (16) |
| NormalCtlSize | $28 | Standard control record size (40 bytes) |
| minScrollDelay | $40 | Minimum scroll delay (4×16 ticks) |
| TITLE_SPACE | 4 | Pixels added to checkbox/radio width |

## Control Record Structure ($28 bytes)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | CtlNext | 4 | Next control in list (0=end) |
| $04 | CtlOwner | 4 | Owning window port |
| $08 | CtlRect | 8 | Control's bounding rectangle |
| $10 | CtlFlag | 1 | Control flags |
| $11 | CtlHilite | 1 | Highlight state (255=inactive) |
| $12 | CtlValue | 2 | Current value |
| $14 | CtlProc | 4 | Definition procedure address |
| $18 | CtlAction | 4 | Action procedure address |
| $1C | CtlData | 4 | Control-specific data |
| $20 | CtlRefCon | 4 | Application reference value |
| $24 | CtlColor | 4 | Pointer to color table |

## Extended Control Record (Scroll Bars)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $28 | Thumb | 8 | Thumb rectangle |
| $30 | PageRegion | 8 | Page region bounds |

## Control Flags (CtlFlag byte)

### General Flags

| Bit | Value | Name | Description |
|-----|-------|------|-------------|
| 7 | $80 | CTL_INVIS | Control is invisible |

### Scroll Bar Flags

| Bit | Value | Name | Description |
|-----|-------|------|-------------|
| 0 | $01 | UP_FLAG | Up arrow |
| 1 | $02 | DOWN_FLAG | Down arrow |
| 2 | $04 | LEFT_FLAG | Left arrow |
| 3 | $08 | RIGHT_FLAG | Right arrow |
| 4 | $10 | DIR_SCROLL | 0=vertical, 1=horizontal |

### Simple Button Flags

| Bit | Value | Name | Description |
|-----|-------|------|-------------|
| 0 | $01 | SB_BOLD | Bold text |

## Highlight States (CtlHilite byte)

| Value | Description |
|-------|-------------|
| 0-253 | Active (value = part code for highlight) |
| 254 | Reserved |
| 255 | Inactive (dimmed) |

## Part Codes

| Value | Name | Description |
|-------|------|-------------|
| 0 | - | No part |
| 2 | BUTT_PART | Button |
| 3 | CHECK_PART | Checkbox |
| 4 | RADIO_PART | Radio button |
| 5 | UP_PART | Up arrow |
| 6 | DOWN_PART | Down arrow |
| 7 | UPP_PART | Page up |
| 8 | DOWNP_PART | Page down |
| 10 | GROW_PART | Grow box |
| 129 | THUMB_PART | Scroll thumb |

## DefProc Messages

| Value | Name | Description |
|-------|------|-------------|
| 0 | drawCntl | Draw the control |
| 1 | calcCRect | Compute drag rectangle |
| 2 | testCntl | Hit test control |
| 3 | initCntl | Additional initialization |
| 4 | dispCntl | Additional disposal |
| 5 | posCntl | Drag completed, apply delta |
| 6 | thumbCntl | Setup for thumb dragging |
| 7 | dragCntl | Perform dragging |
| 8 | autoTrack | Called during tracking |
| 9 | newValue | New value set |
| 10 | setParams | Min/max changed |
| 11 | moveCntl | Move entire control |
| 12 | recSize | Return record size |

## Simple Button Color Table

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | simpOutline | 2 | Outline color |
| $02 | simpNorBack | 2 | Normal background |
| $04 | simpSelBack | 2 | Selected background |
| $06 | simpNorText | 2 | Normal text color |
| $08 | simpSelText | 2 | Selected text color |

## Scroll Bar Color Table

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | scrollOutline | 2 | Outline color |
| $02 | ArrowNorColor | 2 | Normal arrow color |
| $04 | ArrowSelColor | 2 | Selected arrow color |
| $06 | ArrowBackColor | 2 | Arrow background |
| $08 | ThumbNorColor | 4 | Normal thumb color |
| $0C | PageRgnColor | 2 | Page region color |
| $0E | InactiveColor | 2 | Inactive state color |

## Control Icon Numbers

| Value | Name | Description |
|-------|------|-------------|
| 8 | UP_ARROW | Up arrow icon |
| 10 | DOWN_ARROW | Down arrow icon |
| 12 | LEFT_ARROW | Left arrow icon |
| 14 | RITE_ARROW | Right arrow icon |
| 16 | GROW_ICON | Grow box icon |

## Error Codes ($10xx)

| Value | Name | Description |
|-------|------|-------------|
| $1002 | OFF_ERR | Control Manager not initialized |
| $1003 | NOT_IN_LIST | Control not in window's list |

## Zero Page Layout

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $01 | Ctlhand | 4 | Control handle |
| $05 | Ctlptr | 4 | Control pointer (dereferenced) |
| $09 | windptr | 4 | Window pointer |
| $0D | workptr | 4 | Work pointer |
| $11 | colorptr | 4 | Color table pointer |
| $15 | rect | 8 | Work rectangle |
| $1D | rect2 | 8 | Second rectangle |
| $25 | yrat | 2 | Y ratio/position |
| $27 | xrat | 2 | X ratio/position |
| $29 | param | 4 | DefProc parameter |
| $2D | work | 16 | Work area |

## Stack-Based Variables

| Name | Description |
|------|-------------|
| savePort | Caller's port |
| data | Data area pointer |
| saveDataB | Data bank |
| saveDirect | Direct page |
| bigReturn | Return addresses |
| inputs | Caller inputs |

## RAM Data Area

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | pattern | 32 | Pattern buffer |
| $20 | myevent | 16 | Event record |
| $30 | fontHandle | 6 | Fake font handle |
| $36 | MyID | 2 | Memory manager ID |
| $38 | MyDPage | 2 | Direct page address |
| $3A | visRect | 8 | Visible rectangle |
| $42 | eraseFlag | 2 | Erase control flag |
| $44 | Ctl_font | 4 | Icon font handle |
| $48 | vert_pen | 2 | Vertical line width |
| $4A | GraphicsMode | 2 | 0=320, $80=640 |
| $4C | min_thumb | 2 | Minimum thumb size |
| $4E | active | 2 | Active state |
| $50 | state | 2 | Drawing state |
| $52 | uArrowH | 2 | Up arrow height |
| $54 | uArrowW | 2 | Up arrow width |
| $56 | dArrowH | 2 | Down arrow height |
| $58 | dArrowW | 2 | Down arrow width |
| $5A | lArrowH | 2 | Left arrow height |
| $5C | lArrowW | 2 | Left arrow width |
| $5E | rArrowH | 2 | Right arrow height |
| $60 | rArrowW | 2 | Right arrow width |
| $62 | limit_blk | 24 | DragControl parameters |
| $7A | fontInfo | 8 | Font information |
| $82 | SavedRescID | 4 | Saved resource ID |
| $86 | SavedHandle | 4 | Saved handle |
| $8A | ErrorCode | 2 | Error code |
| $8C | ParamTextPtr | 4 | Parameter text pointer |

## Drag Control Parameter Block

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | action_proc | 4 | Action procedure |
| $04 | bound_rect | 8 | Limit rectangle |
| $0C | slop_rect | 8 | Slop rectangle |
| $14 | axis_param | 2 | Axis constraint |
| $16 | drag_patt | 4 | Drag pattern pointer |
| $1A | drag_rect | 8 | Rectangle to drag |

## Font Information Record

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | ascent | 2 | Font ascent |
| $02 | descent | 2 | Font descent |
| $04 | widMax | 2 | Maximum width |
| $06 | leading | 2 | Line leading |

## Window Frame Flags (from Window Manager)

| Value | Name | Description |
|-------|------|-------------|
| $8000 | F_TITLE | Has title bar |
| $4000 | F_CLOSE | Has close box |
| $1000 | F_RSCRL | Has right scroll bar |
| $0800 | F_BSCRL | Has bottom scroll bar |
| $0400 | F_SIZE | Has sizer box |
| $0100 | F_ZOOM | Has full box |
| $0080 | F_MOVTIT | Allow move on title bar |
| $0020 | F_VIS | Window is visible |
| $0010 | F_INFO | Content inset from left |
| $0008 | F_Ctl_TIE | Controls tied to window state |
| $0004 | F_ALLOCATE | Record allocated by WM |
| $0002 | F_FULL | Window is full |
| $0001 | F_HIGHLT | Frame is highlighted |

## Color Constants

| Value | Name | Description |
|-------|------|-------------|
| $0000 | BLACK | Black color |
| $1111 | RED | Red color |
| $2222 | GREEN | Green color |
| $FFFF | WHITE | White color |

## Pattern Constants

| Value | Name | Description |
|-------|------|-------------|
| $0000 | P_SOLID | Solid pattern |
| $0100 | P_DITHER | Dithered pattern |
| $0200 | P_DOTTED | Dotted pattern |
| $0300 | P_LINED | Lined pattern |

## References

- GSToolbox/ControlMgr/equates.asm
- Apple IIGS Toolbox Reference Volume 2