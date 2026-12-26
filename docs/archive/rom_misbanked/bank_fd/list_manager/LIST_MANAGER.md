# List Manager Documentation (Tool #1C)

| Property | Value |
|----------|-------|
| Component | List Manager Documentation (Tool #1C) |
| Tool Number | $1C (28) |
| Location | Banks $FD-$FE (Toolbox) |
| ROM Versions | 1.0 |
| Source Files | `GSToolbox/ListMgr/` |


Source: `GSToolbox/ListMgr/`
ROM Location: Banks $FD-$FE (Toolbox)
Version: 1.0
Tool Number: $1C (28)

## Overview

The List Manager provides scrollable list controls for Apple IIGS applications. It manages lists of selectable items with automatic scrolling, multiple selection support, and customizable item drawing. Lists are commonly used for file selection, option lists, and menus.

### Key Features

1. **Scrollable lists** - Automatic scroll bar integration
2. **Selection modes** - Single and multiple selection
3. **Custom drawing** - Application-defined item rendering
4. **Keyboard navigation** - Type-ahead and arrow keys
5. **List control** - Integrates as Control Manager control

## List Architecture

```
List Control Structure:
  ┌────────────────────────────────────────┐
  │ Control Record (standard)              │
  │   + List-specific extensions           │
  ├────────────────────────────────────────┤
  │ List Record                            │
  │   - Size, view, type, scroll position  │
  ├────────────────────────────────────────┤
  │ Member Array                           │
  │   - Pointer + flags for each member    │
  ├────────────────────────────────────────┤
  │ Scroll Bar (optional)                  │
  └────────────────────────────────────────┘
```

## List Record

```
ListRec Structure:
  ListRect      (8) - Enclosing rectangle
  ListSize      (2) - Total member count
  ListView      (2) - Visible members
  ListType      (2) - Selection flags
  ListStart     (2) - First visible
  ListCtl       (4) - Control handle
  ListDraw      (4) - Draw routine
  ListMemHeight (2) - Member height
  ListMemSize   (2) - Member record size
  ListPointer   (4) - Member array pointer
  ListRefCon    (4) - Reference constant
  ListScrollClr (4) - Scroll bar colors
```

## Member Records

```
Member Record (6 bytes):
  memPtr  (4) - Pointer to member data
  memFlag (2) - Member flags

Member Flags:
  $80 = MEM_SEL     - Selected
  $40 = MEM_DISABLE - Disabled (grayed)
  $20 = MEM_NEVER   - Cannot be selected

Member Data:
  - Application-defined format
  - Often Pascal strings
  - Can be complex structures
```

## Selection Modes

```
Single Selection (default):
  - Only one member selected at a time
  - Click selects new item
  - Previous selection cleared

Multiple Selection:
  - Shift-click extends selection
  - Command-click toggles items
  - Drag selects range

No Disjoint:
  - Selection must be contiguous
  - No gaps in selection range
```

## Custom Draw Routine

```
Draw Routine Signature:
  drawProc (memRec, rect, selected)

Called For:
  - Each visible member
  - When list scrolls
  - When selection changes

Responsibilities:
  - Draw member content
  - Handle highlighting
  - Stay within rectangle
```

## Tool Calls

### Initialization

| Call | Number | Description |
|------|--------|-------------|
| ListBootInit | $011C | Boot-time initialization |
| ListStartUp | $021C | Application startup |
| ListShutDown | $031C | Application shutdown |
| ListVersion | $041C | Get version number |
| ListReset | $051C | Reset |
| ListStatus | $061C | Check if active |

### List Creation

| Call | Number | Description |
|------|--------|-------------|
| CreateList | $091C | Create new list control |
| SortList | $0A1C | Sort list items |
| NextMember | $0B1C | Get next member |
| DrawMember | $0C1C | Draw specific member |

### Selection

| Call | Number | Description |
|------|--------|-------------|
| SelectMember | $0D1C | Select member by index |
| GetFirstSelect | $0E1C | Get first selected |
| GetNextSelect | $0F1C | Get next selected |
| ResetMember | $101C | Deselect all |

### List Data

| Call | Number | Description |
|------|--------|-------------|
| NewList | $111C | Replace list data |
| NewList2 | $121C | Extended replace |
| DrawMember2 | $131C | Extended draw |

### Information

| Call | Number | Description |
|------|--------|-------------|
| GetListSize | $141C | Get member count |
| GetListSelect | $151C | Get selection count |
| GetMemberInfo | $161C | Get member info |
| SetMemberInfo | $171C | Set member info |

## Keyboard Navigation

```
Standard Keys:
  Up Arrow    - Select previous member
  Down Arrow  - Select next member
  Page Up     - Scroll up one page
  Page Down   - Scroll down one page
  Home        - Go to first item
  End         - Go to last item

Type-Ahead:
  - Typing characters selects matching
  - Matches from beginning of member
  - Quick navigation in sorted lists
```

## Scroll Bar Integration

```
Automatic Scroll Bar:
  - Created when list exceeds view
  - Managed by List Manager
  - Positioned automatically
  - Tracks list scrolling

Scroll Bar Colors:
  - Customizable via ListScrollClr
  - Same format as control colors
```

## Hit Testing

```
Part Codes:
  noPart (0)      - Outside list
  inMember (1)    - In member area
  inScrollBar (2) - In scroll bar

TestList Call:
  - Returns part code
  - Returns member index if in member
  - Used for mouse handling
```

## Color Table

```
List Colors:
  FrameClr    - List border
  NorTextClr  - Normal text
  SelTextClr  - Selected text
  NorBackClr  - Normal background
  SelBackClr  - Selected background
```

## Source Files

| File | Description |
|------|-------------|
| listmgr.asm | List Manager implementation |
| ListEquates.asm | Equates and structures |
| lm.loader.asm | Loader segment |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| Control Manager | List as control type |
| Window Manager | List in windows |
| Dialog Manager | List in dialogs |
| Standard File | File list display |
| QuickDraw | Member rendering |

## References

- GSToolbox/ListMgr/
- Apple IIGS Toolbox Reference Volume 3