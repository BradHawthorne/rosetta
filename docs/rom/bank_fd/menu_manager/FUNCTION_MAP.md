# Menu Manager Function Map (Tool #0F)

| Property | Value |
|----------|-------|
| Component | Menu Manager Function Map (Tool #0F) |
| Tool Number | $0F (15) |
| Address Range | $FD4000 - $FD6FFF |
| Size | 12,288 bytes |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/MenuMgr/menumgr.asm` |


Source: `GSToolbox/MenuMgr/menumgr.asm`
Tool Number: $0F (15)
Version: 3.0

## Menu Manager Call Table

### Initialization ($01-$08)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 1 | $010F | MenuBootInit | Boot-time initialization |
| 2 | $020F | MenuStartUp | Application startup |
| 3 | $030F | MenuShutDown | Application shutdown |
| 4 | $040F | MenuVersion | Get version number |
| 5 | $050F | MenuReset | Reset |
| 6 | $060F | MenuStatus | Check if active |
| 7 | $070F | (spare) | Not implemented |
| 8 | $080F | (spare) | Not implemented |

### Menu Bar Creation ($09-$0B)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 9 | $090F | NewMenuBar | Create menu bar from template |
| 10 | $0A0F | (reserved) | Reserved |
| 11 | $0B0F | InsertMItem | Insert item into menu |

### Menu Management ($0C-$12)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 12 | $0C0F | InsertMenu | Insert menu into bar |
| 13 | $0D0F | DeleteMItem | Delete item from menu |
| 14 | $0E0F | DeleteMenu | Delete menu from bar |
| 15 | $0F0F | GetMHandle | Get menu handle by ID |
| 16 | $100F | SetSysBar | Set system menu bar |
| 17 | $110F | GetSysBar | Get system menu bar |
| 18 | $120F | FixMenuBar | Recalculate menu bar layout |

### Menu Creation ($13)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 19 | $130F | NewMenu | Create new menu |

### Selection ($14-$16)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 20 | $140F | MenuSelect | Handle menu selection |
| 21 | $150F | MenuKey | Handle keyboard equivalent |
| 22 | $160F | HiliteMenu | Highlight menu title |

### Menu Properties ($17-$1C)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 23 | $170F | SetMenuFlag | Set menu flags |
| 24 | $180F | GetMenuFlag | Get menu flags |
| 25 | $190F | SetMenuTitle | Set menu title |
| 26 | $1A0F | SetMItem | Set item text |
| 27 | $1B0F | GetMItem | Get item text |
| 28 | $1C0F | GetMenuTitle | Get menu title |

### Item Management ($1D-$20)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 29 | $1D0F | CalcMenuSize | Calculate menu dimensions |
| 30 | $1E0F | PopUpMenuSelect | Handle pop-up selection |
| 31 | $1F0F | SetMTitleStart | Set menu title start position |
| 32 | $200F | GetMTitleStart | Get menu title start position |

### Display ($21-$24)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 33 | $210F | MenuRefresh | Refresh menu display |
| 34 | $220F | SetMTitleWidth | Set menu title width |
| 35 | $230F | DrawPopUp | Draw pop-up control |
| 36 | $240F | GetMTitleWidth | Get menu title width |

### Enable/Disable ($25-$26)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 37 | $250F | DisableMItem | Disable menu item |
| 38 | $260F | EnableMItem | Enable menu item |

### Menu Disposal ($27-$29)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 39 | $270F | DisposeMenu | Dispose menu handle |
| 40 | $280F | CountMItems | Count items in menu |
| 41 | $290F | NewMenuBar1 | Create menu bar (variant) |

### Draw and Check ($2A-$2D)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 42 | $2A0F | DrawMenuBar | Redraw menu bar |
| 43 | $2B0F | CheckMItem | Set/clear check mark |
| 44 | $2C0F | SetMItemMark | Set item mark character |
| 45 | $2D0F | GetMItemMark | Get item mark character |

### Style ($2E-$2F)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 46 | $2E0F | SetMItemStyle | Set item text style |
| 47 | $2F0F | GetMItemStyle | Get item text style |

### Flags ($30-$31)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 48 | $300F | SetMItemFlag | Set item flags |
| 49 | $310F | GetMItemFlag | Get item flags |

### Menu Info ($32-$35)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 50 | $320F | GetMenuMgrPort | Get Menu Manager port |
| 51 | $330F | SetMItemName | Set item name |
| 52 | $340F | GetMItemName | Get item name |
| 53 | $350F | SetMenuID | Set menu ID |

### Extended Creation ($36-$3B)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 54 | $360F | NewMenuBar2 | Extended menu bar creation |
| 55 | $370F | NewMenu2 | Extended menu creation |
| 56 | $380F | InsertMItem2 | Extended item insert |
| 57 | $390F | SetMenuBar | Set menu bar control |
| 58 | $3A0F | GetMenuBar | Get menu bar control |
| 59 | $3B0F | GetMenuInfo | Get menu information |

## Internal Functions

### Menu Drawing

| Label | Description |
|-------|-------------|
| DrawMenu | Draw entire menu |
| DrawItem | Draw single menu item |
| DrawTitle | Draw menu title |
| UnhiliteMenu | Remove title highlight |

### Menu Tracking

| Label | Description |
|-------|-------------|
| TrackMenu | Track mouse in menu |
| TrackPopUp | Track pop-up menu |
| TrackScroll | Handle scrolling menus |
| BlinkItem | Blink selected item |

### Hit Testing

| Label | Description |
|-------|-------------|
| FindMenu | Find menu at point |
| FindItem | Find item at point |
| PointInMenu | Test point in menu |
| PointInItem | Test point in item |

### Menu Calculations

| Label | Description |
|-------|-------------|
| SizeMenu | Calculate menu size |
| SizeItem | Calculate item size |
| CalcItemRect | Calculate item rectangle |
| AdjustMenu | Adjust menu position on screen |

### Cache Management

| Label | Description |
|-------|-------------|
| CacheMenu | Cache menu image |
| InvalidateCache | Mark cache invalid |
| RestoreCache | Restore from cache |

## Call Conventions

### MenuStartUp

```
Input:
  Push ZPToUse (word) - Direct page address
  Push UserID (word) - Memory manager ID
```

### MenuSelect

```
Input:
  Push result space (4 bytes)
  Push StartPoint (4) - Initial mouse position
  Push TaskRecPtr (4) - Extended task record

Output:
  Pop Result (long) - menuID << 16 | itemID
```

### MenuKey

```
Input:
  Push result space (4 bytes)
  Push Key (word) - Key code
  Push Modifiers (word) - Modifier keys

Output:
  Pop Result (long) - menuID << 16 | itemID (or 0)
```

### NewMenu

```
Input:
  Push result space (4 bytes)
  Push TitlePtr (long) - Pointer to title string

Output:
  Pop MenuHandle (long)
```

### InsertMenu

```
Input:
  Push MenuHandle (long)
  Push AfterID (word) - Insert after this menu ID
```

### GetMHandle

```
Input:
  Push result space (4 bytes)
  Push MenuID (word)

Output:
  Pop MenuHandle (long)
```

### InsertMItem

```
Input:
  Push ItemTemplate (long) - Item template pointer
  Push AfterID (word) - Insert after this item ID
  Push MenuHandle (long)
```

### SetMItem

```
Input:
  Push ItemString (long) - Pointer to string
  Push ItemID (word) - Item ID
```

### GetMItem

```
Input:
  Push ItemID (word)
  Push StringPtr (long) - Buffer to receive string
```

### CheckMItem

```
Input:
  Push Check (word) - TRUE to check, FALSE to uncheck
  Push ItemID (word) - Item ID
```

### PopUpMenuSelect

```
Input:
  Push result space (4 bytes)
  Push Selection (word) - Current selection
  Push TopLeft (4) - Menu top-left position
  Push PopUpFlag (word) - Pop-up flags
  Push MenuHandle (long)

Output:
  Pop Result (long) - menuID << 16 | itemID
```

## Notes

1. **Menu IDs** must be unique across all menus in the menu bar.

2. **Item IDs** must be unique within a menu; ID 0 marks end of items.

3. **Keyboard equivalents** use ItemChar (displayed) and ItemAltChar (hidden).

4. **Menu caching** improves performance for frequently used menus.

5. **Scrollable menus** automatically activate when items exceed screen height.

6. **Custom defProcs** allow tear-off menus, icon menus, etc.

7. **Pop-up menus** integrate with Control Manager for in-window menus.

## References

- GSToolbox/MenuMgr/menumgr.asm
- GSToolbox/MenuMgr/popupproc.asm
- Apple IIGS Toolbox Reference Volume 2