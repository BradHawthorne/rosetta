# Menu Manager ($0F) - Complete Technical Reference

## Overview

| Property | Value |
|----------|-------|
| Component | Menu Manager |
| Tool Number | $0F |
| Location | Bank $FD, Offset $4000 |
| Address Range | $FD4000 - $FD6FFF |
| Size | 12,288 bytes (12KB) |
| ROM Versions | ROM01, ROM3 |
## Historical Context: The Pull-Down Menu Revolution

### Why Menus Instead of Commands?

Before GUIs, users had to memorize commands:

```
The Problem with Command Lines
═══════════════════════════════════════════════════════════════════════════

    User wants to save:
    ┌────────────────────────────────────────────────────────────────────┐
    │                                                                    │
    │  What command do I type?                                           │
    │                                                                    │
    │  SAVE? WRITE? PUT? STORE? W? :W? CTRL+S? F2?                       │
    │                                                                    │
    │  Different programs = different commands to memorize               │
    │  No way to discover what's possible                                │
    │                                                                    │
    └────────────────────────────────────────────────────────────────────┘

    The Menu Solution:
    ┌────────────────────────────────────────────────────────────────────┐
    │  File  Edit  View  Help                                            │
    ├────────────────────────────────────────────────────────────────────┤
    │  ┌─────────────┐                                                   │
    │  │ New      ⌘N │  ← All available actions are listed               │
    │  │ Open...  ⌘O │  ← Keyboard shortcuts shown                       │
    │  │ Close    ⌘W │  ← Disabled items are grayed out                  │
    │  │─────────────│  ← Dividers group related items                   │
    │  │ Save     ⌘S │  ← "Save" - clear, discoverable!                  │
    │  │ Save As...  │                                                   │
    │  │─────────────│                                                   │
    │  │ Quit     ⌘Q │                                                   │
    │  └─────────────┘                                                   │
    └────────────────────────────────────────────────────────────────────┘

    Menus are self-documenting - users can browse to discover features!
```

### Apple Human Interface Guidelines

The Apple IIGS Menu Manager implements Apple's strict Human Interface Guidelines:

```
Apple Menu Design Principles
═══════════════════════════════════════════════════════════════════════════

    1. CONSISTENCY
       All apps have same menu structure:
       ┌─── ┬──────┬──────┬───────────────────────────────┐
       │    │ File │ Edit │ [App-specific menus]          │
       └────┴──────┴──────┴───────────────────────────────┘
         │
         └─ Apple menu (desk accessories, About...)

    2. STANDARD ITEMS
       Every Edit menu has:
       - Undo (⌘Z)
       - Cut (⌘X)
       - Copy (⌘C)
       - Paste (⌘V)
       - Clear

    3. KEYBOARD EQUIVALENTS
       Command key + letter = instant access
       Displayed right-aligned in menu

    4. VISUAL FEEDBACK
       - Menu title hilites when open
       - Current item hilites as mouse moves
       - Selected item "blinks" before executing

    5. DISABLED = GRAYED
       Can't undo? Item appears gray, still visible
       (Shows what would be possible in different context)
```

### Why Pull-Down (Not Drop-Down)?

```
Pull-Down vs Pop-Up vs Drop-Down
═══════════════════════════════════════════════════════════════════════════

    Pull-Down Menu                   Pop-Up Menu
    (Menu Bar - always visible)      (In-place selection)
    ────────────────────────         ──────────────────────────
    ┌─────────────────────────┐      Click on a value:
    │ File  Edit  View  Help  │      ┌────────────────────┐
    └─────────────────────────┘      │ Font: [Geneva    ▼]│
           │                         └────────────────────┘
           ▼ (press & drag down)              │
    ┌─────────────┐                           ▼ (click to open)
    │ New         │                  ┌────────────────────┐
    │ Open...     │                  │ Chicago            │
    │ Save        │                  │ ██████████████████ │← Geneva selected
    │ Save As...  │                  │ Monaco             │
    │ Quit        │                  │ Times              │
    └─────────────┘                  └────────────────────┘

    • Menu stays open while          • Opens, selects, closes
      mouse button held              • Stays put (in context)
    • Release on item to select      • Shows current value
    • Let go outside = cancel

    The IIGS supports both: MenuSelect for pull-down, PopUpMenuSelect for pop-up
```

## Menu Architecture

### Menu Bar Structure

```
Menu Bar Organization
═══════════════════════════════════════════════════════════════════════════

    Screen (320x200 or 640x200)
    ┌──────────────────────────────────────────────────────────────────┐
    │▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓ Menu Bar (20 pixels tall) ▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓│
    ├──────────────────────────────────────────────────────────────────┤
    │                                                                  │
    │                                                                  │
    │                    Desktop / Window Area                         │
    │                                                                  │
    │                                                                  │
    └──────────────────────────────────────────────────────────────────┘

    Menu Bar Detail:
    ┌────┬──────────┬────────┬────────┬────────┬───────────────────────┐
    │    │  File    │  Edit  │  View  │ Window │                       │
    │  │  │ID=256   │ID=257  │ID=258  │ID=259  │      (empty space)    │
    └────┴──────────┴────────┴────────┴────────┴───────────────────────┘
      │
      │  Apple Menu (ID=1)
      │  Special system menu containing:
      │  - About [App Name]...
      │  - ──────────────────
      │  - Desk Accessories (NDAs)
      │  - Calculator, Scrapbook, etc.

    Menu Bar Record Layout:
    ┌────────────────────────────────────────────────────────────────────┐
    │ $00: ctlID (2)        Menu bar control identifier                 │
    │ $02: barRect (8)      Rectangle of menu bar on screen             │
    │ $0A: numMenus (2)     Number of menus in bar                      │
    │ $0C: menuList[]       Array of menu handles                       │
    │      [0] → Apple menu handle                                      │
    │      [1] → File menu handle                                       │
    │      [2] → Edit menu handle                                       │
    │      ...                                                          │
    └────────────────────────────────────────────────────────────────────┘
```

### Menu Structure

```
Menu Record Layout
═══════════════════════════════════════════════════════════════════════════

    Menu Handle → Menu Record:
    ┌────────────────────────────────────────────────────────────────────┐
    │ $00: menuID (2)       Unique menu identifier                      │
    │ $02: menuWidth (2)    Calculated width in pixels                  │
    │ $04: menuHeight (2)   Calculated height in pixels                 │
    │ $06: menuProc (4)     Custom MDEF procedure (or NULL)             │
    │ $0A: menuFlag (2)     Menu flags (visible, enabled, etc.)         │
    │ $0C: numItems (2)     Number of items in menu                     │
    │ $0E: titleWidth (2)   Width of title in menu bar                  │
    │ $10: titleName (var)  Pascal string: menu title                   │
    │ var: items[]          Array of menu item records                  │
    └────────────────────────────────────────────────────────────────────┘

    Example: File Menu
    ┌────────────────────────────────────────────────────────────────────┐
    │ menuID:     256                                                    │
    │ menuWidth:  120 pixels                                             │
    │ menuHeight: 95 pixels (5 items × 16 + padding)                     │
    │ menuProc:   $00000000 (standard MDEF)                              │
    │ menuFlag:   $0000 (visible, enabled)                               │
    │ numItems:   5                                                      │
    │ titleWidth: 32 pixels                                              │
    │ titleName:  $04 "File"                                             │
    │ items:      [New] [Open] [-divider-] [Save] [Quit]                 │
    └────────────────────────────────────────────────────────────────────┘
```

### Menu Item Structure

```
Menu Item Record Layout
═══════════════════════════════════════════════════════════════════════════

    Each item in menu:
    ┌────────────────────────────────────────────────────────────────────┐
    │ $00: itemFlag (2)     Item flags (enabled, checked, style, etc.)  │
    │ $02: itemChar (2)     Keyboard equivalent character               │
    │ $04: itemMark (2)     Check mark character (or 0)                 │
    │ $06: itemIcon (4)     Handle to icon (or NULL)                    │
    │ $0A: itemColor (4)    Custom color (or default)                   │
    │ $0E: itemName (var)   Pascal string: item text                    │
    └────────────────────────────────────────────────────────────────────┘

    Item Flags Bit Layout:
    ┌───┬───┬───┬───┬───┬───┬───┬───┬───┬───┬───┬───┬───┬───┬───┬───┐
    │15 │14 │13 │12 │11 │10 │ 9 │ 8 │ 7 │ 6 │ 5 │ 4 │ 3 │ 2 │ 1 │ 0 │
    └───┴───┴───┴───┴───┴───┴───┴───┴───┴───┴───┴───┴───┴───┴───┴───┘
      │               │   │   │   │               │       │   │   │
      │               │   │   │   │               │       │   │   └─ Disabled
      │               │   │   │   │               │       │   └───── Checked
      │               │   │   │   │               │       └───────── Reserved
      │               │   │   │   │               └─────────────────── Style (4 bits)
      │               │   │   │   └─────────────────────────────────── Divider line
      │               │   │   └─────────────────────────────────────── Hierarchical
      │               │   └─────────────────────────────────────────── XOR hilite
      │               └─────────────────────────────────────────────── Reserved
      └───────────────────────────────────────────────────────────────── Reserved

    Text Styles (itemFlag bits 4-7):
    ─────────────────────────────────────────────────────────────────────
    Bit 4: Bold
    Bit 5: Italic
    Bit 6: Underline
    Bit 7: Outline

    Examples:
    ┌─────────────┐
    │ Normal item │  itemFlag = $0000
    │ ▓Disabled▓▓ │  itemFlag = $0001 (grayed out)
    │ ✓ Checked   │  itemFlag = $0002, itemMark = $12 (checkmark)
    │ Bold item   │  itemFlag = $0010 (bold style)
    │─────────────│  itemFlag = $0100 (divider line)
    │ Submenu   ► │  itemFlag = $0200 (hierarchical)
    └─────────────┘
```

### Hierarchical Menus (Submenus)

```
Hierarchical Menu Structure
═══════════════════════════════════════════════════════════════════════════

    When itemFlag bit 9 is set, the item has a submenu:

    Main Menu                    Submenu
    ┌─────────────────┐         ┌────────────────┐
    │ Font          ► ├────────►│ Chicago        │
    │ Size          ► │         │ Geneva         │
    │ Style         ► │         │ Monaco         │
    │─────────────────│         │ New York       │
    │ Show Clipboard  │         │ Times          │
    └─────────────────┘         └────────────────┘
              │
              │ For "Font" item:
              │ itemFlag = $0200 (hierarchical)
              │ itemChar = submenu ID (e.g., 300)
              │
              │ Submenu (ID=300) is a separate menu
              │ inserted with InsertMenu but not
              │ displayed in menu bar

    Submenu Positioning:
    ┌─────────────────┐
    │ Option A        │
    │ Option B      ► ├───┐
    │ Option C        │   │
    └─────────────────┘   │
                          ▼
                    ┌────────────────┐
                    │ Sub-option 1   │
                    │ Sub-option 2   │
                    │ Sub-option 3   │
                    └────────────────┘

    Submenu appears:
    - To the right of parent menu
    - Aligned with parent item
    - Shifts left if near screen edge
```

## Menu Selection Process

### MenuSelect Flow

```
MenuSelect Call Flow
═══════════════════════════════════════════════════════════════════════════

    User clicks in menu bar
              │
              ▼
    ┌─────────────────────────────────────────────────────────────────────┐
    │                          MenuSelect                                  │
    │  1. Find which menu title was clicked (FindMenu)                    │
    │  2. Hilite the menu title (HiliteMenu)                              │
    │  3. Pull down the menu (draw menu rectangle + items)                │
    └─────────────────────────────────────────────────────────────────────┘
              │
              ▼
    ┌─────────────────────────────────────────────────────────────────────┐
    │                      Tracking Loop                                   │
    │  While mouse button down:                                           │
    │    - Track mouse position                                           │
    │    - If over different item:                                        │
    │      • Unhilite previous item                                       │
    │      • Hilite new item                                              │
    │    - If item has submenu (►):                                       │
    │      • After short delay, show submenu                              │
    │    - If mouse moves to different menu title:                        │
    │      • Hide current menu                                            │
    │      • Show new menu                                                │
    └─────────────────────────────────────────────────────────────────────┘
              │
              ▼
    ┌─────────────────────────────────────────────────────────────────────┐
    │                     Mouse Released                                   │
    │  If over valid (enabled) item:                                      │
    │    1. "Blink" the item (flash 3 times)                              │
    │    2. Hide menu                                                     │
    │    3. Return menu ID and item number                                │
    │  Else:                                                              │
    │    1. Hide menu                                                     │
    │    2. Return 0, 0 (no selection)                                    │
    └─────────────────────────────────────────────────────────────────────┘
              │
              ▼
        Return to caller
        (Menu title stays hilited until HiliteMenu(0) called)
```

### Keyboard Equivalents

```
MenuKey Processing
═══════════════════════════════════════════════════════════════════════════

    When user presses ⌘+key:

    1. MenuKey receives key code and modifiers
    2. Scans all menus in menu bar
    3. For each menu:
       - Scans all items
       - Compares itemChar to pressed key
       - If match found AND item enabled:
         • Flash menu title briefly
         • Return menu ID and item number

    Example: ⌘S pressed
    ─────────────────────────────────────────────────────────────────────
    Menu ID 256 (File):
      Item 1 "New"       itemChar = 'N' → no match
      Item 2 "Open..."   itemChar = 'O' → no match
      Item 3 (divider)   itemChar = 0   → skip
      Item 4 "Save"      itemChar = 'S' → MATCH!
        → Return (256, 4)

    Modifier Handling:
    ─────────────────────────────────────────────────────────────────────
    - Command (⌘) is required - won't match without it
    - Shift is significant: ⌘S ≠ ⌘s (case matters)
    - Option, Control can modify further
```

## Function Reference

### Initialization Functions

#### MenuStartup ($020F)

```
MenuStartup - Start Menu Manager
═══════════════════════════════════════════════════════════════════════════

Call Number: $020F
Category:    Initialization

Purpose:
    Initializes the Menu Manager. Creates the system menu bar and
    prepares for menu operations.

Prerequisites:
    - Tool Locator started
    - Memory Manager started
    - QuickDraw started

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │   User ID       │ ◄─ SP
    └─────────────────┘

Parameters:
    User ID (2 bytes) - Memory Manager user ID

Returns:
    Accumulator contains error code (0 = success)

Side Effects:
    - Creates system menu bar
    - Initializes menu globals
    - Ready for menu creation
```

### Menu Bar Functions

#### NewMenuBar2 ($370F)

```
NewMenuBar2 - Create Menu Bar from Template
═══════════════════════════════════════════════════════════════════════════

Call Number: $370F
Category:    Menu Bar

Purpose:
    Creates a complete menu bar from a template, including all menus
    and menu items.

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │
    ├─────────────────┤         ├─────────────────┤
    │   Space (4)     │         │ Menu Bar Hdl(4) │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │  Template (hi)  │
    ├─────────────────┤
    │  Template (lo)  │ ◄─ SP
    └─────────────────┘

Parameters:
    Template (4 bytes) - Pointer to menu bar template

Template Format:
    Offset  Description
    ──────────────────────────────────────────────────
    $00     Number of menus (word)
    $02     Menu 1 template
    var     Menu 2 template
    ...     Additional menus

Menu Template Format:
    $00     Menu ID (word)
    $02     Menu flags (word)
    $04     Title (Pascal string)
    var     Number of items (word)
    var     Item templates...

Item Template Format:
    $00     Item flags (word)
    $02     Key equivalent (word)
    $04     Item text (Pascal string)

Returns:
    Menu Bar Handle (4 bytes) - Handle to new menu bar
```

#### FixMenuBar ($090F)

```
FixMenuBar - Recalculate Menu Bar Layout
═══════════════════════════════════════════════════════════════════════════

Call Number: $090F
Category:    Menu Bar

Purpose:
    Recalculates the positions and sizes of all menus in the menu bar.
    Must be called after adding/removing menus or changing titles.

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │ ◄─ SP   │   Return Addr   │ ◄─ SP
    └─────────────────┘         └─────────────────┘

Side Effects:
    - Recalculates menu title positions
    - Updates menu bar internal data
    - Does NOT redraw (call DrawMenuBar for that)

Usage:
    ; After adding menus
    _FixMenuBar
    _DrawMenuBar
```

#### DrawMenuBar ($100F)

```
DrawMenuBar - Draw Menu Bar
═══════════════════════════════════════════════════════════════════════════

Call Number: $100F
Category:    Menu Bar

Purpose:
    Redraws the entire menu bar. Call after any changes to menu
    titles or after the menu bar has been obscured.

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │ ◄─ SP   │   Return Addr   │ ◄─ SP
    └─────────────────┘         └─────────────────┘

Side Effects:
    - Erases and redraws menu bar area
    - Draws all menu titles
    - Restores hilite state if any menu hilited
```

### Menu Functions

#### NewMenu ($270F)

```
NewMenu - Create New Menu
═══════════════════════════════════════════════════════════════════════════

Call Number: $270F
Category:    Menu

Purpose:
    Creates a new menu from a template. The menu is not automatically
    inserted into the menu bar.

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │
    ├─────────────────┤         ├─────────────────┤
    │   Space (4)     │         │  Menu Hdl (4)   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │  Template (hi)  │
    ├─────────────────┤
    │  Template (lo)  │ ◄─ SP
    └─────────────────┘

Parameters:
    Template (4 bytes) - Pointer to menu template

Returns:
    Menu Handle (4 bytes) - Handle to new menu
```

#### InsertMenu ($200F)

```
InsertMenu - Insert Menu into Menu Bar
═══════════════════════════════════════════════════════════════════════════

Call Number: $200F
Category:    Menu

Purpose:
    Inserts a menu into the current menu bar. The menu appears in
    the menu bar at the specified position.

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │  Before ID      │         (Before ID = 0 means append)
    ├─────────────────┤
    │  Menu Hdl (hi)  │
    ├─────────────────┤
    │  Menu Hdl (lo)  │ ◄─ SP
    └─────────────────┘

Parameters:
    Menu Handle (4 bytes) - Menu to insert
    Before ID (2 bytes)   - Insert before this menu ID
                            0 = append to end
                            Negative = insert as hierarchical (not in bar)

Usage:
    ; Insert File menu at end of menu bar
    PushLong  fileMenuHandle
    PushWord  #0              ; Append
    _InsertMenu

    ; Insert submenu (not visible in bar)
    PushLong  fontSubMenu
    PushWord  #-1             ; Hierarchical only
    _InsertMenu
```

### Menu Item Functions

#### SetMItemFlag ($2E0F)

```
SetMItemFlag - Set Menu Item Flags
═══════════════════════════════════════════════════════════════════════════

Call Number: $2E0F
Category:    Item

Purpose:
    Sets the flags for a menu item (enabled/disabled, checked, style, etc.)

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │   Flag Value    │
    ├─────────────────┤
    │   Item Number   │
    ├─────────────────┤
    │   Menu ID       │ ◄─ SP
    └─────────────────┘

Parameters:
    Menu ID (2)     - Menu containing item
    Item Number (2) - Item to modify (1-based)
    Flag Value (2)  - New flag value

Common Flag Values:
    $0000 - Normal, enabled
    $0001 - Disabled (grayed)
    $0002 - Checked
    $0010 - Bold
    $0020 - Italic
    $0100 - Divider line
    $0200 - Hierarchical (has submenu)
```

#### EnableMItem ($110F) / DisableMItem ($0E0F)

```
EnableMItem / DisableMItem - Enable or Disable Menu Item
═══════════════════════════════════════════════════════════════════════════

Call Numbers: $110F (Enable), $0E0F (Disable)
Category:     Item

Purpose:
    Enables or disables a menu item. Disabled items appear grayed
    and cannot be selected.

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │   Item Number   │
    ├─────────────────┤
    │   Menu ID       │ ◄─ SP
    └─────────────────┘

Parameters:
    Menu ID (2)     - Menu containing item
    Item Number (2) - Item to enable/disable (1-based)

Usage:
    ; Disable Paste when clipboard empty
    PushWord  #EditMenuID
    PushWord  #PasteItem
    _DisableMItem

    ; Enable Undo after user action
    PushWord  #EditMenuID
    PushWord  #UndoItem
    _EnableMItem
```

#### CheckMItem ($330F)

```
CheckMItem - Check or Uncheck Menu Item
═══════════════════════════════════════════════════════════════════════════

Call Number: $330F
Category:    Item

Purpose:
    Adds or removes a checkmark from a menu item.

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │   Check (bool)  │
    ├─────────────────┤
    │   Item Number   │
    ├─────────────────┤
    │   Menu ID       │ ◄─ SP
    └─────────────────┘

Parameters:
    Menu ID (2)     - Menu containing item
    Item Number (2) - Item to check/uncheck
    Check (2)       - Non-zero to check, zero to uncheck

Visual Result:
    Unchecked:  │ Show Rulers      │
    Checked:    │ ✓ Show Rulers    │
```

### Menu Selection Functions

#### MenuSelect ($260F)

```
MenuSelect - Handle Menu Selection
═══════════════════════════════════════════════════════════════════════════

Call Number: $260F
Category:    Selection

Purpose:
    Called when user clicks in menu bar. Pulls down menus, tracks
    mouse movement, and returns the selected item.

Stack Frame:
    Before:                              After:
    ┌─────────────────────────────┐     ┌─────────────────────────────┐
    │      Return Address         │     │      Return Address         │
    ├─────────────────────────────┤     ├─────────────────────────────┤
    │      Space (4 bytes)        │     │    Menu ID (2)              │
    ├─────────────────────────────┤     ├─────────────────────────────┤
    │    TaskRec Ptr (4)          │     │    Item Number (2)          │ ◄─SP
    ├─────────────────────────────┤     └─────────────────────────────┘
    │    Start Point Y (2)        │
    ├─────────────────────────────┤
    │    Start Point X (2)        │ ◄─ SP
    └─────────────────────────────┘

Parameters:
    Start Point (4) - Mouse position when clicked (global coords)
    TaskRec Ptr (4) - Pointer to task record

Returns:
    Menu ID (2)     - ID of menu containing selection (0 if none)
    Item Number (2) - Selected item number (0 if none)

Usage:
    ; In event loop, when mouseDown in menu bar
    PushLong #0               ; Space for result
    PushLong #myTaskRec       ; Task record
    PushWord eventY
    PushWord eventX
    _MenuSelect
    PullWord menuItem         ; Item number (or 0)
    PullWord menuID           ; Menu ID (or 0)

    ; Remember to unhilite menu when done processing!
    PushWord #0
    _HiliteMenu
```

#### MenuKey ($230F)

```
MenuKey - Handle Keyboard Equivalent
═══════════════════════════════════════════════════════════════════════════

Call Number: $230F
Category:    Selection

Purpose:
    Checks if a key press matches any menu item's keyboard equivalent.
    Command key must be held.

Stack Frame:
    Before:                              After:
    ┌─────────────────────────────┐     ┌─────────────────────────────┐
    │      Return Address         │     │      Return Address         │
    ├─────────────────────────────┤     ├─────────────────────────────┤
    │      Space (4 bytes)        │     │    Menu ID (2)              │
    ├─────────────────────────────┤     ├─────────────────────────────┤
    │    TaskRec Ptr (4)          │     │    Item Number (2)          │ ◄─SP
    ├─────────────────────────────┤     └─────────────────────────────┘
    │    Modifiers (2)            │
    ├─────────────────────────────┤
    │    Key Code (2)             │ ◄─ SP
    └─────────────────────────────┘

Parameters:
    Key Code (2)    - ASCII code of key pressed
    Modifiers (2)   - Modifier key state
    TaskRec Ptr (4) - Task record pointer

Returns:
    Menu ID (2)     - Menu ID if match found (0 if none)
    Item Number (2) - Item number if match found (0 if none)

Usage:
    ; When key event received with Command modifier
    LDA   eventModifiers
    AND   #$0100            ; Command key bit
    BEQ   @notMenuKey       ; Not a menu key

    PushLong #0             ; Space for result
    PushLong #myTaskRec
    PushWord eventModifiers
    PushWord eventMessage   ; Key code
    _MenuKey
    PullWord menuItem
    PullWord menuID

    ORA   menuItem          ; Check if anything returned
    BEQ   @notMenuKey       ; No match

    ; Process menu selection...
```

#### PopUpMenuSelect ($350F)

```
PopUpMenuSelect - Display Popup Menu
═══════════════════════════════════════════════════════════════════════════

Call Number: $350F
Category:    Selection

Purpose:
    Displays a popup menu at a specified location and returns
    the user's selection.

Stack Frame:
    Before:                              After:
    ┌─────────────────────────────┐     ┌─────────────────────────────┐
    │      Return Address         │     │      Return Address         │
    ├─────────────────────────────┤     ├─────────────────────────────┤
    │      Space (2)              │     │    Selected Item (2)        │ ◄─SP
    ├─────────────────────────────┤     └─────────────────────────────┘
    │    Left Position (2)        │
    ├─────────────────────────────┤
    │    Top Position (2)         │
    ├─────────────────────────────┤
    │    Current Item (2)         │
    ├─────────────────────────────┤
    │    Menu ID (2)              │ ◄─ SP
    └─────────────────────────────┘

Parameters:
    Menu ID (2)       - Menu to display (must be hierarchical)
    Current Item (2)  - Item to hilite initially (0 = none)
    Top Position (2)  - Top of popup (global Y)
    Left Position (2) - Left of popup (global X)

Returns:
    Selected Item (2) - Item chosen (0 if cancelled)

Usage:
    ; Display font popup at control location
    PushWord #0               ; Space for result
    PushWord controlLeft
    PushWord controlTop
    PushWord currentFont      ; Hilite current selection
    PushWord #FontPopupMenuID
    _PopUpMenuSelect
    PLA                       ; Get selection
    BEQ   @cancelled
    ; Handle selection...
```

#### HiliteMenu ($1E0F)

```
HiliteMenu - Hilite or Unhilite Menu Title
═══════════════════════════════════════════════════════════════════════════

Call Number: $1E0F
Category:    Selection

Purpose:
    Hilites or unhilites a menu title in the menu bar.
    Used to provide feedback during menu operations.

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │   Menu ID       │ ◄─ SP
    └─────────────────┘

Parameters:
    Menu ID (2) - Menu to hilite (0 = unhilite all)

Usage:
    ; After processing menu selection
    PushWord #0           ; Unhilite all menus
    _HiliteMenu
```

## Error Codes

```
Menu Manager Error Codes
═══════════════════════════════════════════════════════════════════════════

    Code    Name              Description
    ──────────────────────────────────────────────────────────────────────
    $0000   noError           No error
    $0F01   menuNotFound      Menu ID not found
    $0F02   itemNotFound      Item number not found in menu
    $0F03   barNotFound       Menu bar not found
    $0F04   dupMenuID         Duplicate menu ID
    $0F05   noMenuBar         No menu bar active
    $0F06   badMenuTemplate   Invalid menu template format
```

## Usage Examples

### Example 1: Standard Application Menus

```asm
;═══════════════════════════════════════════════════════════════════════════
; Create standard File and Edit menus
;═══════════════════════════════════════════════════════════════════════════

SetupMenus      ENTRY
                ; Create Apple menu
                PushLong #0             ; Space for handle
                PushLong #AppleMenuTmpl
                _NewMenu
                PullLong AppleMenuHdl
                BCS   @error

                ; Insert Apple menu
                PushLong AppleMenuHdl
                PushWord #0             ; At end
                _InsertMenu

                ; Create File menu
                PushLong #0
                PushLong #FileMenuTmpl
                _NewMenu
                PullLong FileMenuHdl
                BCS   @error

                PushLong FileMenuHdl
                PushWord #0
                _InsertMenu

                ; Create Edit menu
                PushLong #0
                PushLong #EditMenuTmpl
                _NewMenu
                PullLong EditMenuHdl
                BCS   @error

                PushLong EditMenuHdl
                PushWord #0
                _InsertMenu

                ; Fix and draw menu bar
                _FixMenuBar
                _DrawMenuBar

                CLC
                RTL

@error          SEC
                RTL

;───────────────────────────────────────────────────────────────────────────
; Menu Templates
;───────────────────────────────────────────────────────────────────────────
AppleMenuTmpl:
                DC.W    1               ; Menu ID
                DC.W    $0000           ; Flags
                DC.B    1, "@"          ; Apple character (1 byte len + char)
                DC.W    1               ; 1 item
                DC.W    $0000           ; Item flags
                DC.W    0               ; No key equivalent
                DC.B    16, "About MyApp..."

FileMenuTmpl:
                DC.W    256             ; Menu ID
                DC.W    $0000           ; Flags
                DC.B    4, "File"       ; Title
                DC.W    6               ; 6 items

                DC.W    $0000           ; New
                DC.W    'N'
                DC.B    3, "New"

                DC.W    $0000           ; Open
                DC.W    'O'
                DC.B    7, "Open..."

                DC.W    $0000           ; Close
                DC.W    'W'
                DC.B    5, "Close"

                DC.W    $0100           ; Divider
                DC.W    0
                DC.B    0

                DC.W    $0000           ; Save
                DC.W    'S'
                DC.B    4, "Save"

                DC.W    $0000           ; Quit
                DC.W    'Q'
                DC.B    4, "Quit"

EditMenuTmpl:
                DC.W    257             ; Menu ID
                DC.W    $0000           ; Flags
                DC.B    4, "Edit"       ; Title
                DC.W    6               ; 6 items

                DC.W    $0000           ; Undo
                DC.W    'Z'
                DC.B    4, "Undo"

                DC.W    $0100           ; Divider
                DC.W    0
                DC.B    0

                DC.W    $0000           ; Cut
                DC.W    'X'
                DC.B    3, "Cut"

                DC.W    $0000           ; Copy
                DC.W    'C'
                DC.B    4, "Copy"

                DC.W    $0000           ; Paste
                DC.W    'V'
                DC.B    5, "Paste"

                DC.W    $0000           ; Clear
                DC.W    0               ; No key equivalent
                DC.B    5, "Clear"
```

### Example 2: Menu Selection Handler

```asm
;═══════════════════════════════════════════════════════════════════════════
; Handle menu selection
;═══════════════════════════════════════════════════════════════════════════

HandleMenuClick ENTRY
                ; MenuSelect already called, ID and Item on stack
                ; (or from MenuKey for keyboard equiv)

                LDA   menuID
                CMP   #1
                BEQ   @appleMenu
                CMP   #256
                BEQ   @fileMenu
                CMP   #257
                BEQ   @editMenu
                BRA   @done

@appleMenu:
                LDA   menuItem
                CMP   #1              ; About item
                BNE   @deskAcc
                JSL   ShowAboutDialog
                BRA   @done
@deskAcc:
                ; Open desk accessory
                ; (handled by system)
                BRA   @done

@fileMenu:
                LDA   menuItem
                CMP   #1              ; New
                BEQ   @doNew
                CMP   #2              ; Open
                BEQ   @doOpen
                CMP   #3              ; Close
                BEQ   @doClose
                CMP   #5              ; Save
                BEQ   @doSave
                CMP   #6              ; Quit
                BEQ   @doQuit
                BRA   @done

@doNew:         JSL   DoNewDocument
                BRA   @done
@doOpen:        JSL   DoOpenDocument
                BRA   @done
@doClose:       JSL   DoCloseDocument
                BRA   @done
@doSave:        JSL   DoSaveDocument
                BRA   @done
@doQuit:        JSL   DoQuitApplication
                BRA   @done

@editMenu:
                LDA   menuItem
                CMP   #1              ; Undo
                BEQ   @doUndo
                CMP   #3              ; Cut
                BEQ   @doCut
                CMP   #4              ; Copy
                BEQ   @doCopy
                CMP   #5              ; Paste
                BEQ   @doPaste
                CMP   #6              ; Clear
                BEQ   @doClear
                BRA   @done

@doUndo:        JSL   DoUndo
                BRA   @done
@doCut:         JSL   DoCut
                BRA   @done
@doCopy:        JSL   DoCopy
                BRA   @done
@doPaste:       JSL   DoPaste
                BRA   @done
@doClear:       JSL   DoClear
                BRA   @done

@done:
                ; Unhilite menu title
                PushWord #0
                _HiliteMenu
                RTL
```

### Example 3: Dynamic Menu Updates

```asm
;═══════════════════════════════════════════════════════════════════════════
; Update Edit menu based on application state
;═══════════════════════════════════════════════════════════════════════════

UpdateEditMenu  ENTRY
                ; Undo
                LDA   canUndo
                BEQ   @disableUndo
                PushWord #EditMenuID
                PushWord #1           ; Undo item
                _EnableMItem
                BRA   @checkClipboard
@disableUndo:
                PushWord #EditMenuID
                PushWord #1
                _DisableMItem

@checkClipboard:
                ; Cut/Copy - enabled if selection exists
                LDA   hasSelection
                BEQ   @disableCutCopy

                PushWord #EditMenuID
                PushWord #3           ; Cut
                _EnableMItem
                PushWord #EditMenuID
                PushWord #4           ; Copy
                _EnableMItem
                BRA   @checkPaste

@disableCutCopy:
                PushWord #EditMenuID
                PushWord #3
                _DisableMItem
                PushWord #EditMenuID
                PushWord #4
                _DisableMItem

@checkPaste:
                ; Paste - enabled if clipboard has data
                LDA   clipboardHasData
                BEQ   @disablePaste

                PushWord #EditMenuID
                PushWord #5           ; Paste
                _EnableMItem
                RTL

@disablePaste:
                PushWord #EditMenuID
                PushWord #5
                _DisableMItem
                RTL
```

## Source Correlation

```
Source File Mapping
═══════════════════════════════════════════════════════════════════════════

    ROM Address     Source File                      Function
    ──────────────────────────────────────────────────────────────────────
    $FD4000        (toolbox source)    Entry dispatcher
    $FD4200        (toolbox source)    MenuStartup/Shutdown
    $FD4400        (toolbox source)    NewMenu, InsertMenu
    $FD4800        (toolbox source)    MenuSelect
    $FD5000        (toolbox source)    MenuKey
    $FD5400        (toolbox source)    Item management
    $FD5C00        (toolbox source)  PopUpMenuSelect
    $FD6400        (toolbox source)        Integration routines
```

## Cross-References

### Dependencies

```
Menu Manager Dependency Tree
═══════════════════════════════════════════════════════════════════════════

    ┌──────────────────────────────────────────────────────────────────┐
    │                       Menu Manager ($0F)                          │
    └───────────────────────────────┬──────────────────────────────────┘
                                    │
                    ┌───────────────┼───────────────┐
                    ▼               ▼               ▼
            ┌───────────┐   ┌───────────┐   ┌───────────┐
            │ QuickDraw │   │  Event    │   │  Memory   │
            │   ($04)   │   │  Manager  │   │  Manager  │
            │  Drawing  │   │   ($06)   │   │   ($02)   │
            └───────────┘   └───────────┘   └───────────┘

    Managers that depend on Menu Manager:
    - Window Manager ($0E) - menu bar integration via TaskMaster
    - Dialog Manager ($15) - menu handling in dialogs
    - Desk Manager ($05) - Apple menu desk accessories
```

---
*Documentation Version: 2.0*
*Last Updated: 2026-01-26*
