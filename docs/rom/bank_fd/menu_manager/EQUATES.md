# Menu Manager Equates (Tool #0F)

| Property | Value |
|----------|-------|
| Component | Menu Manager Equates (Tool #0F) |
| Tool Number | $0F (15) |
| Address Range | $FD4000 - $FD6FFF |
| Size | 12,288 bytes |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/MenuMgr/MenuEquates.asm` |


Source: `GSToolbox/MenuMgr/MenuEquates.asm`
Version: 3.0
Tool Number: $0F (15)

## Constants

| Name | Value | Description |
|------|-------|-------------|
| MenuToolNum | $0F | Tool set number (15) |
| BARSIZE | $28 | Menu bar record header size |
| MENUSIZE | $18 | Menu record size (without items) |
| ITEMSIZE | $0C | Item record size (12 bytes) |
| ITEMSIZE2 | $0A | Extended item structure size |
| T_LEADING | 2 | Top leading pixels |
| B_LEADING | 2 | Bottom leading pixels |
| MinMenuBlinkTime | $0030 | Minimum blink time (2 ticks) |
| AppleLogo | $FF | Apple logo character |
| ScreenWidth | 200 | Screen width in pixels |

## Menu Bar Record

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | CtlNext | 4 | Next control pointer |
| $04 | CtlOwner | 4 | Owning port |
| $08 | CtlRect | 8 | Menu bar rectangle |
| $10 | CtlFlag | 1 | Control flags |
| $11 | CtlHilite | 1 | Highlight state |
| $12 | CtlValue | 2 | Control value |
| $14 | CtlProc | 4 | Control defProc |
| $18 | CtlData | 4 | Control data |
| $1C | CtlAction | 4 | Action procedure |
| $20 | CtlRefCon | 4 | Reference value |
| $24 | CtlColor | 4 | Color table pointer |
| $28 | MenuList | var | Array of menu handles (0=end) |

## Menu Record Structure ($18 bytes)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | MenuID | 2 | Menu's ID number |
| $02 | MenuWidth | 2 | Width of menu |
| $04 | MenuHeight | 2 | Height of menu |
| $06 | MenuProc | 4 | Menu definition procedure |
| $0A | MenuFlag | 1 | Menu flags |
| $0B | MenuRes | 1 | Title reference type |
| $0C | NumOfItems | 2 | Number of items in menu |
| $0E | TitleWidth | 2 | Width of menu title |
| $10 | TitleName | 4 | Pointer to title text |
| $14 | MenuCache | 4 | Handle to menu cache |
| $18 | ItemList | var | Array of menu items |

## Menu Item Record ($0C bytes)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | ItemID | 2 | Item's ID number (0=last) |
| $02 | ItemChar | 1 | Keyboard equivalent (displayed) |
| $03 | ItemAltChar | 1 | Alternate key equivalent (not shown) |
| $04 | ItemCheck | 2 | Check mark character |
| $06 | ItemFlag | 2 | Item flags |
| $08 | ItemName | 4 | Pointer to item text |

## Extended Item Structure (I_NEWSTRUCTURE)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | ItemFlag2 | 2 | Additional flags |
| $02 | ItemName2 | 4 | Reference to name |
| $06 | ItemIcon | 4 | Reference to icon |

## Menu Flags (MenuFlag byte)

| Bit | Value | Name | Description |
|-----|-------|------|-------------|
| 7 | $80 | M_ENABLED | 0=enabled, 1=disabled |
| 5 | $20 | M_NO_XOR | 0=XOR highlight, 1=don't XOR |
| 4 | $10 | M_STANDARD | 0=standard, 1=custom |
| 3 | $08 | M_CACHE | 0=no cache, 1=use cache |
| 2 | $04 | M_INVIS | 0=visible, 1=invisible |
| 1 | $02 | M_SCROLL | 0=not scrollable, 1=scrollable |
| 0 | $01 | M_POPUP | 0=regular menu, 1=pop-up |

## Menu Reference Flags (MenuRes byte)

| Value | Name | Description |
|-------|------|-------------|
| $8000 | M_RESOURCEID | Title is resource ID |
| $4000 | M_HANDLE | Title is handle |
| $0100 | ALWAYSCALLMCHOOSE | Always call mChoose for custom menus |
| $3FFF | CLEAR_TWO_BITS | Mask for clearing reference bits |

## Item Flags (ItemFlag word)

| Bit | Value | Name | Description |
|-----|-------|------|-------------|
| 15 | $8000 | I_RESOURCEID | Name is resource ID |
| 14 | $4000 | I_HANDLE | Name is handle |
| 12 | $1000 | I_NOSHADOW | Apply shadow style |
| 11 | $0800 | I_NOOUTLINE | Apply outline style |
| 10 | $0400 | I_NEWSTRUCTURE | Extended structure present |
| 9 | $0200 | I_STRUCTisRESOURCE | Structure is resource |
| 8 | $0100 | I_STRUCTisHANDLE | Structure is handle |
| 7 | $0080 | I_ENABLED | 0=enabled, 1=disabled |
| 6 | $0040 | I_NOUNDER | Apply underline |
| 5 | $0020 | I_NO_XOR | Don't XOR highlight |
| 4 | $0010 | I_RESERVED | Reserved |
| 3 | $0008 | I_INVIS | Item invisible |
| 2 | $0004 | I_NOSCORE | Strike-through text |
| 1 | $0002 | I_NOITALIC | Apply italic |
| 0 | $0001 | I_NOBOLD | Apply bold |

## Extended Item Flags (ItemFlag2)

| Value | Name | Description |
|-------|------|-------------|
| $8000 | I_NOICON | 0=no icon, 1=has icon |
| $0002 | I_ICONisRESOURCE | Icon reference is resource ID |
| $0001 | I_ICONisHANDLE | Icon reference is handle |

## DefProc Messages

| Value | Name | Description |
|-------|------|-------------|
| 0 | mDrawMenu | Draw entire menu |
| 1 | mChoose | Handle item selection |
| 2 | mSize | Calculate menu size |
| 3 | mDrawTitle | Draw menu title |
| 4 | mDrawItem | Draw single item |
| 5 | mGetItemID | Get item by point |

## Global Menu Flags

| Value | Name | Description |
|-------|------|-------------|
| $0001 | G_HELP | Enable selecting inactive menu items |
| $0002 | G_INITCURSOR | Force MenuSelect to call InitCursor |

## Pop-Up Control Flags

| Value | Name | Description |
|-------|------|-------------|
| $40 | FType2PopUp | Type 2 popup (white space) |
| $20 | FDontHiliteTitle | Don't highlight title |
| $10 | FDontDrawTitle | Don't draw title |
| $08 | FDontDrawResult | Don't draw selection |
| $04 | FInWindowOnly | Use current port |
| $02 | FRightJustifyTitle | Right-justify title |
| $01 | FRightJustifyResult | Right-justify result |

## Menu Cache Structure

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | cacheFlag | 2 | TRUE if image valid |
| $02 | cachey1x1 | 2 | Address of upper-left |
| $04 | cacheWidth | 2 | Words per line (0=one) |
| $06 | cacheHeight | 2 | Lines in menu (1=one) |
| $08 | cacheCache | var | Pixel data (right to left) |

## Error Codes ($0Fxx)

| Value | Name | Description |
|-------|------|-------------|
| $0F01 | MENU_STARTED | Menu Manager already started |
| $0F02 | ITEM_NOT_FOUND | Item not found for ID |
| $0F03 | NoStruct | Invalid item structure access |
| $0F04 | dupMenuID | Duplicate menu ID |

## Zero Page Layout (256 bytes)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | data | 4 | Data area pointer |
| $04 | globalFlag | 2 | Global menu flag |
| $06 | MyID | 2 | Memory ID |
| $08 | sysmenu | 4 | System menu bar pointer |
| $0C | rect | 8 | General rectangle |
| $14 | barptr | 4 | Current menu bar pointer |
| $18 | barhand | 4 | Menu bar handle |
| $1C | menuptr | 4 | Current menu pointer |
| $20 | menuhand | 4 | Current menu handle |
| $24 | itemptr | 4 | Current item pointer |
| $28 | temptr | 4 | Work pointer |
| $2C | temptr2 | 4 | Work pointer 2 |
| $30 | norcolor | 2 | Normal text/background |
| $32 | hiliteclr | 2 | Selected colors |
| $34 | outlineclr | 2 | Outline color |
| $36 | menu_cnt | 2 | Menu counter |
| $38 | blink | 2 | Blink rate |
| $3A | yrat | 2 | Cursor Y position |
| $3C | xrat | 2 | Cursor X position |
| $3E | creamed | 4 | Redraw routine address |
| $42 | sav_buff | 4 | Save buffer handle |
| $46 | screenmode | 2 | 0=320, 1=640 |
| $48 | menurect | 8 | Current menu rect |
| $50 | count | 2 | Counter |
| $52 | titlenum | 2 | Selected menu ID |
| $54 | curselect | 2 | Current item index |
| $56 | param | 2 | DefProc parameter |
| $58 | temp | 2 | Temporary |
| $5A | vert_pen | 2 | Vertical line width |
| $5C | Titlex1 | 2 | Title left edge |
| $5E | Titlex2 | 2 | Title right edge |
| $60 | startbutt | 2 | Button state (0=down, 2=up) |
| $62 | text_width | 2 | Widest character width |
| $64 | strg_ptr | 4 | String pointer |
| $68 | old_port | 4 | Caller's port |
| $6C | port_nest | 2 | Port nesting count |
| $6E | inactItem | 2 | Inactive item selected |
| $70 | tomemory | 22 | PaintPixels block |
| $86 | toscreen | 22 | PaintPixels block |
| $9C | scInfo1 | 16 | Screen info |
| $AC | event | 16 | Event record |
| $BC | des_y | 4 | Destination Y |
| $C0 | des_0 | 4 | Destination origin |
| $C4 | scrnRect | 8 | Screen rectangle |
| $CC | lineTable | 4 | Line table |
| $D0 | firstVisItem | 2 | First visible item |
| $D2 | lastVisItem | 2 | Last visible item |
| $D4 | currentSel | 2 | Current selection |
| $D6 | uparrow | 2 | Up arrow flag |
| $D8 | dwnarrow | 2 | Down arrow flag |
| $DA | inUpArrow | 2 | Mouse in up arrow |
| $DC | inDwnArrow | 2 | Mouse in down arrow |
| $DE | specialFlag | 2 | Special flag |
| $E0 | scrollCount | 2 | Scroll counter |
| $E2 | saveY1 | 2 | Saved Y1 |
| $E4 | saveY2 | 2 | Saved Y2 |
| $E6 | font_h | 2 | Font height |
| $E8 | descent | 2 | Font descent |
| $EA | work | 22 | Work area |

## RAM Data Area Offsets

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | mark | 3 | Mark character |
| $03 | com_key | 4 | Command key character |
| $07 | scrnInfo | 16 | Screen info |
| $17 | memInfo | 16 | Memory info |
| $27 | des_y1 | 2 | Destination Y1 |
| $29 | des_x1 | 2 | Destination X1 |
| $2B | clip100 | 8 | Clip size |
| $33 | imageInfo | 16 | Image info |
| $43 | defmenu | 44 | Menu bar template |
| $6F | menuColor | 6 | Default menu colors |
| $75 | port | 262 | Menu Manager port |
| $17B | ColorTable | 32 | Color table |
| $19B | image | 64 | Image buffer |

## Icon Structure

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | IconType | 2 | Icon type |
| $02 | IconImage | 4 | Icon image pointer |
| $06 | IconWidth | 2 | Icon width |
| $08 | IconRect | 8 | Icon rectangle |

## System Addresses

| Address | Name | Description |
|---------|------|-------------|
| $E10064 | IncBusyFlg | Increment busy flag |
| $E10068 | DecBusyFlg | Decrement busy flag |

## References

- GSToolbox/MenuMgr/MenuEquates.asm
- Apple IIGS Toolbox Reference Volume 2