# Menu Manager Documentation (Tool #0F)

| Property | Value |
|----------|-------|
| Component | Menu Manager Documentation (Tool #0F) |
| Tool Number | $0F (15) |
| Location | Bank $FD |
| Address Range | $FD4000 - $FD6FFF |
| Size | 12,288 bytes |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/MenuMgr/` |


Source: `GSToolbox/MenuMgr/`
ROM Location: Banks $FD-$FE (Toolbox)
Version: 3.0
Tool Number: $0F (15)

## Overview

The Menu Manager provides the Apple IIGS menu system. Originally written by Dan Oliver, it handles menu bars, pull-down menus, pop-up menus, hierarchical menus, keyboard equivalents, and scrollable menus.

### Key Features

1. **Pull-down menus** - Standard menu bar interface
2. **Pop-up menus** - In-window menu selection
3. **Hierarchical menus** - Nested submenus
4. **Keyboard equivalents** - Command-key shortcuts
5. **Custom defProcs** - Extensible menu types
6. **Scrollable menus** - Long menu support
7. **Menu caching** - Fast redraw for repeated selections

## Menu Architecture

### Menu Bar Structure

```
Menu Bar:
  ┌────────────────────────────────────────────────────────────────┐
  │ Apple │ File │ Edit │ View │ Special │                        │
  └───┬───┴──┬───┴──┬───┴──┬───┴────┬────┴────────────────────────┘
      │      │      │      │        │
      ▼      ▼      ▼      ▼        ▼
   Menu 0  Menu 1  Menu 2  Menu 3  Menu 4
```

### Menu Bar Record

The menu bar is implemented as a control with a list of menu handles:

```
Menu Bar Control Record:
  ┌────────────────────────────────────────┐
  │ Standard Control Fields ($00-$27)      │
  │   CtlNext, CtlOwner, CtlRect, etc.     │
  ├────────────────────────────────────────┤
  │ MenuList ($28)                         │
  │   Handle to Menu 0 (Apple)             │
  │   Handle to Menu 1 (File)              │
  │   Handle to Menu 2 (Edit)              │
  │   ...                                  │
  │   $00000000 (end marker)               │
  └────────────────────────────────────────┘
```

### Menu Record

```
Menu Record ($18 bytes):
  ┌────────────────────────────────────────┐
  │ MenuID (2)      - Unique identifier    │
  │ MenuWidth (2)   - Calculated width     │
  │ MenuHeight (2)  - Calculated height    │
  │ MenuProc (4)    - DefProc address      │
  │ MenuFlag (1)    - State flags          │
  │ MenuRes (1)     - Title reference      │
  │ NumOfItems (2)  - Item count           │
  │ TitleWidth (2)  - Title pixel width    │
  │ TitleName (4)   - Title string ptr     │
  │ MenuCache (4)   - Cache handle         │
  ├────────────────────────────────────────┤
  │ Item 0 ($0C bytes)                     │
  │ Item 1 ($0C bytes)                     │
  │ ...                                    │
  │ Item N (ItemID = 0 marks end)          │
  └────────────────────────────────────────┘
```

### Item Record

```
Item Record ($0C bytes):
  ┌────────────────────────────────────────┐
  │ ItemID (2)      - Unique ID (0=end)    │
  │ ItemChar (1)    - Key equivalent       │
  │ ItemAltChar (1) - Alternate key        │
  │ ItemCheck (2)   - Check mark char      │
  │ ItemFlag (2)    - Style/state flags    │
  │ ItemName (4)    - Item text pointer    │
  └────────────────────────────────────────┘
```

## Menu Selection Flow

### MenuSelect

```
MenuSelect Flow:
  1. Highlight menu title
  2. Pull down menu
  3. Track mouse in menu
     - Highlight items as mouse moves
     - Handle scrolling for long menus
     - Handle submenus
  4. On release:
     - Blink selected item
     - Unhighlight title
     - Return (menuID << 16) | itemID
```

### MenuKey

```
MenuKey Flow:
  1. Receive key code + modifiers
  2. Search all menus for matching equivalent
  3. Check both ItemChar and ItemAltChar
  4. If found and enabled:
     - Blink item
     - Return (menuID << 16) | itemID
  5. If not found: return 0
```

## Pop-Up Menus

Pop-up menus use a special control that integrates with the Menu Manager.

### Pop-Up Control Record

```
Pop-Up Control Record:
  Standard control fields
  + MenuRef (4)      - Menu handle
  + MenuEnd (4)      - End marker (0)
  + PopUpRect (8)    - Hot spot rectangle
  + ctlID (4)        - Control ID
  + ctlMoreFlags (2) - Additional flags
  + ctlVersion (2)   - Version
  + TitleWidth (2)   - Title width
```

### Pop-Up Types

| Type | Description |
|------|-------------|
| Type 1 | Menu appears at fixed position |
| Type 2 | Menu with white space (FType2PopUp) |

## Scrollable Menus

When a menu has more items than fit on screen:

```
Scrollable Menu:
  ┌─────────────────────┐
  │       ▲             │  ← Up arrow (visible when scrolled)
  ├─────────────────────┤
  │ Item 5              │
  │ Item 6 ●            │  ← Selected
  │ Item 7              │
  │ Item 8              │
  │ Item 9              │
  ├─────────────────────┤
  │       ▼             │  ← Down arrow
  └─────────────────────┘
```

## Menu Caching

The Menu Manager caches rendered menu images for faster redraw:

```
Cache Structure:
  cacheFlag   - TRUE if image is valid
  cachey1x1   - Address of upper-left pixel
  cacheWidth  - Words per line
  cacheHeight - Lines in menu
  cacheCache  - Pixel data (stored right to left)
```

Cache is invalidated when:
- Menu items change
- Menu is resized
- Color table changes

## Definition Procedure

Custom menus implement a defProc that responds to messages:

### DefProc Messages

| Message | Input | Output | Description |
|---------|-------|--------|-------------|
| mDrawMenu (0) | menu rect | - | Draw entire menu |
| mChoose (1) | point | item ID | Track and return selection |
| mSize (2) | - | width, height | Calculate menu dimensions |
| mDrawTitle (3) | hilite flag | - | Draw menu title |
| mDrawItem (4) | item index | - | Draw single item |
| mGetItemID (5) | point | item ID | Hit test point |

### Custom Menu Flag

When M_STANDARD ($10) is set, the Menu Manager uses a custom defProc. When ALWAYSCALLMCHOOSE ($0100) is set in MenuRes, mChoose is called even when the mouse is outside the menu rectangle (for tear-off menus).

## Tool Calls

### Initialization

| Call | Number | Description |
|------|--------|-------------|
| MenuBootInit | $010F | Boot initialization |
| MenuStartUp | $020F | Application startup |
| MenuShutDown | $030F | Application shutdown |
| MenuVersion | $040F | Get version number |
| MenuReset | $050F | Reset |
| MenuStatus | $060F | Check if active |

### Menu Bar Management

| Call | Number | Description |
|------|--------|-------------|
| NewMenuBar | $090F | Create menu bar from template |
| NewMenuBar2 | $360F | Extended menu bar creation |
| SetSysBar | $100F | Set system menu bar |
| GetSysBar | $110F | Get system menu bar handle |
| FixMenuBar | $120F | Recalculate menu bar |
| DrawMenuBar | $2A0F | Redraw menu bar |
| DisposeMenu | $270F | Dispose menu handle |

### Menu Creation

| Call | Number | Description |
|------|--------|-------------|
| NewMenu | $130F | Create new empty menu |
| NewMenu2 | $370F | Extended menu creation |
| InsertMenu | $0C0F | Insert menu into bar |
| DeleteMenu | $0E0F | Remove menu from bar |
| GetMHandle | $0F0F | Get menu by ID |

### Menu Items

| Call | Number | Description |
|------|--------|-------------|
| AppendMenu | $090F | Add item to menu end |
| InsertMItem | $0B0F | Insert item at position |
| InsertMItem2 | $380F | Extended item insert |
| DeleteMItem | $0D0F | Remove item from menu |
| SetMItem | $1A0F | Set item text |
| GetMItem | $1B0F | Get item text |
| SetMItemName | $330F | Set item name |
| GetMItemName | $340F | Get item name |

### Item State

| Call | Number | Description |
|------|--------|-------------|
| CheckMItem | $2B0F | Set/clear check mark |
| DisableMItem | $250F | Disable menu item |
| EnableMItem | $260F | Enable menu item |
| SetMItemMark | $2C0F | Set item mark character |
| GetMItemMark | $2D0F | Get item mark |
| SetMItemStyle | $2E0F | Set item text style |
| GetMItemStyle | $2F0F | Get item text style |

### Menu Properties

| Call | Number | Description |
|------|--------|-------------|
| SetMenuFlag | $170F | Set menu flags |
| GetMenuFlag | $180F | Get menu flags |
| SetMenuTitle | $190F | Set menu title |
| GetMenuTitle | $1C0F | Get menu title |

### Selection

| Call | Number | Description |
|------|--------|-------------|
| MenuSelect | $140F | Handle menu selection |
| MenuKey | $150F | Handle keyboard equivalent |
| MenuRefresh | $210F | Refresh menu display |
| HiliteMenu | $160F | Highlight menu title |

### Pop-Up Menus

| Call | Number | Description |
|------|--------|-------------|
| PopUpMenuSelect | $1E0F | Pop-up menu selection |
| DrawPopUp | $230F | Draw pop-up control |

### Global Flags

| Call | Number | Description |
|------|--------|-------------|
| SetMItemFlag | $300F | Set item flags |
| GetMItemFlag | $310F | Get item flags |
| SetMenuBar | $390F | Set menu bar control |
| GetMenuBar | $3A0F | Get menu bar control |

## Startup Sequence

```
MenuStartUp(userID, zpAddress):
  1. Allocate direct page
  2. Allocate data area
  3. Initialize menu bar control template
  4. Set default colors
  5. Initialize port for menu drawing
  6. Register with Tool Locator
```

## Source Files

| File | Description |
|------|-------------|
| menumgr.asm | Main Menu Manager source |
| MenuEquates.asm | Equates and structures |
| popupproc.asm | Pop-up menu procedures |
| wcm.asm | Window/control/menu integration |
| menu.loader.asm | Loader segment |

## Version History

| Date | Author | Change |
|------|--------|--------|
| 1986 | Dan Oliver | Original implementation |
| Oct 17, 1988 | Harry Yee | Scrollable menus |
| Sep 19, 1990 | Dave Lyons | G_INITCURSOR flag |
| May 15, 1991 | Dave Lyons | dupMenuID error code |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| Window Manager | TaskMaster integration |
| Control Manager | Pop-up controls |
| Event Manager | Keyboard events |
| QuickDraw | Menu drawing |
| Resource Manager | Menu resources |

## References

- GSToolbox/MenuMgr/*.asm
- Apple IIGS Toolbox Reference Volume 2