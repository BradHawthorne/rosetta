# List Manager Component Documentation

## Overview

| Property | Value |
|----------|-------|
| Component | List Manager |
| Tool Number | $1C |
| Location | Bank $FD |
| ROM Versions | ROM01, ROM3 |
## Historical Context: File Dialogs and Scrolling Lists

### The GUI Selection Problem

```
Selecting from Many Items:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   Command-Line Era:                                                 │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │  C:\> DIR                                                   │   │
│   │  DOCUMENT.TXT    1024  01-15-90                             │   │
│   │  LETTER.DOC      2048  01-14-90                             │   │
│   │  BUDGET.WKS      4096  01-13-90                             │   │
│   │  ... (scrolls off screen if more than ~20 files)            │   │
│   │                                                             │   │
│   │  C:\> TYPE DOCUMENT.TXT                                     │   │
│   │  (Must remember and type exact filename!)                   │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   GUI Revolution (Mac 1984):                                        │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │  ╔════════════════════════════════════════╗                 │   │
│   │  ║         Open Document                  ║                 │   │
│   │  ╠════════════════════════════════════════╣                 │   │
│   │  ║  ┌────────────────────────────┐  ▲     ║                 │   │
│   │  ║  │ ▒ BUDGET.WKS               │  █     ║                 │   │
│   │  ║  │   DOCUMENT.TXT             │  █     ║  ◄─ Scroll bar! │   │
│   │  ║  │   LETTER.DOC               │  ░     ║                 │   │
│   │  ║  │   PROJECT.TXT              │  ░     ║                 │   │
│   │  ║  └────────────────────────────┘  ▼     ║                 │   │
│   │  ║                                        ║                 │   │
│   │  ║  [ Cancel ]           [ Open ]         ║                 │   │
│   │  ╚════════════════════════════════════════╝                 │   │
│   │                                                             │   │
│   │  • Click to select                                          │   │
│   │  • Scroll to see more                                       │   │
│   │  • Type to jump to matching name                            │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

### Type-Ahead: The Hidden Feature

```
Type-Ahead File Selection:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   Users don't realize this exists, but it's essential:             │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   User has 500 files in folder:                             │   │
│   │   ┌──────────────────────┐                                  │   │
│   │   │ AAA.txt              │                                  │   │
│   │   │ ABC.doc              │                                  │   │
│   │   │ ...                  │  ◄── 498 more files             │   │
│   │   │ ZEBRA.txt            │                                  │   │
│   │   └──────────────────────┘                                  │   │
│   │                                                             │   │
│   │   WITHOUT type-ahead:                                       │   │
│   │   • Scroll... scroll... scroll... (tedious!)                │   │
│   │   • 500 items ÷ 8 visible = 62 "pages" to scroll            │   │
│   │                                                             │   │
│   │   WITH type-ahead (ListKey):                                │   │
│   │   • Type "Z" → jumps to first file starting with Z          │   │
│   │   • Type "ZE" → refines to "ZEBRA.txt"                      │   │
│   │   • Delete clears prefix, start over                        │   │
│   │                                                             │   │
│   │   Time savings: ~30 seconds → 1 second                      │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   ListKey function (added System 6.0) implements this!             │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

### Multi-Selection: The Power User Feature

```
Single vs Multiple Selection:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   listType Bit 1 controls selection mode:                          │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   SINGLE SELECTION (bit 1 = 0):                             │   │
│   │   ┌────────────────────────────┐                            │   │
│   │   │   File1.txt                │  Click any item:           │   │
│   │   │ ▒▒File2.txt▒▒▒▒▒▒▒▒▒▒▒▒▒▒  │  ◄── Only one selected    │   │
│   │   │   File3.txt                │                            │   │
│   │   │   File4.txt                │  Previous selection        │   │
│   │   └────────────────────────────┘  cleared automatically     │   │
│   │                                                             │   │
│   │   Use for: Open dialog (one file at a time)                 │   │
│   │                                                             │   │
│   │   MULTIPLE SELECTION (bit 1 = 1):                           │   │
│   │   ┌────────────────────────────┐                            │   │
│   │   │ ▒▒File1.txt▒▒▒▒▒▒▒▒▒▒▒▒▒▒  │  Shift-click: range       │   │
│   │   │   File2.txt                │  Cmd-click: toggle         │   │
│   │   │ ▒▒File3.txt▒▒▒▒▒▒▒▒▒▒▒▒▒▒  │                            │   │
│   │   │   File4.txt                │  Multiple items selected   │   │
│   │   └────────────────────────────┘                            │   │
│   │                                                             │   │
│   │   Use for: Finder (delete multiple files)                   │   │
│   │            Font chooser (compare fonts)                     │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

## Purpose

List Manager provides scrolling list controls for user interfaces:
- Display lists of text items with automatic scrolling
- Single or multiple item selection
- Keyboard navigation and type-ahead searching
- Customizable member drawing
- Integrated scroll bar management
- Sorting with custom compare functions

## Architecture

### List Control Model

A List Control consists of:
1. **List Record** - Data structure describing the list
2. **Member Array** - Array of member records (items)
3. **Scroll Bar** - Automatically managed vertical scroll bar
4. **Drawing Routine** - Standard or custom member rendering

### Member Types

Members can be specified in three ways:

| Type | memFlag Bits 0-1 | Description |
|------|------------------|-------------|
| 0 | Direct pointer | memPtr points directly to string |
| 1 | Handle | memPtr is handle to string |
| 2 | Resource ID | memPtr is resource ID (rPString $8006 or rCString $801D) |

### String Types

| Bit | ListType | Description |
|-----|----------|-------------|
| 0 | 0 | Pascal string (length byte first) |
| 0 | 1 | C string (null-terminated) |

## Entry Points

| Address | Name | Purpose |
|---------|------|---------|
| $E11C00 | LIST_DISPATCH | List Manager dispatch vector |

## Function Reference

### Initialization

| Function | Number | Description |
|----------|--------|-------------|
| ListBootInit | $011C | Boot-time initialization |
| ListStartUp | $021C | Start List Manager |
| ListShutDown | $031C | Shut down List Manager |
| ListVersion | $041C | Get version number |
| ListReset | $051C | Reset List Manager |
| ListStatus | $061C | Get status |

### List Creation

| Function | Number | Description |
|----------|--------|-------------|
| CreateList | $091C | Create a list control |
| NewList | $101C | Modify existing list |
| NewList2 | $161C | Modify list with more options |

### Member Operations

| Function | Number | Description |
|----------|--------|-------------|
| NextMember | $0B1C | Get next member in list |
| NextMember2 | $121C | Get next member (extended) |
| DrawMember | $0C1C | Draw a single member |
| DrawMember2 | $111C | Draw member (extended) |
| SelectMember | $0D1C | Select a member |
| SelectMember2 | $141C | Select member (extended) |
| ResetMember | $0F1C | Reset member flags |
| ResetMember2 | $131C | Reset member (extended) |

### List Operations

| Function | Number | Description |
|----------|--------|-------------|
| SortList | $0A1C | Sort list members |
| SortList2 | $151C | Sort with options |
| GetListDefProc | $0E1C | Get list control defproc address |
| GetListRect | $171C | Get list rectangle |
| ListKey | $181C | Handle keyboard input |
| CompareStrings | $191C | Compare two strings |

## Data Structures

### ListRec (List Record)

| Offset | Size | Name | Description |
|--------|------|------|-------------|
| $00 | 8 | ListRect | Enclosing rectangle |
| $08 | 2 | ListSize | Total number of members |
| $0A | 2 | ListView | Max visible members at once |
| $0C | 2 | ListType | Flags (see below) |
| $0E | 2 | ListStart | Index of first displayed member |
| $10 | 4 | ListCtl | Handle of list's control |
| $14 | 4 | ListDraw | Custom draw routine address |
| $18 | 2 | ListMemHeight | Member height in pixels |
| $1A | 2 | ListMemSize | Bytes per member record |
| $1C | 4 | ListPointer | Pointer to member array |
| $20 | 4 | ListRefCon | User reference value |
| $24 | 4 | ListScrollClr | Scroll bar color table pointer |

### MemRec (Member Record)

| Offset | Size | Name | Description |
|--------|------|------|-------------|
| $00 | 4 | memPtr | Pointer/handle/resource ID |
| $04 | 2 | memFlag | Member flags |

### ListType Flags

| Bit | Mask | Description |
|-----|------|-------------|
| 0 | $0001 | 1 = C-string, 0 = Pascal string |
| 1 | $0002 | 1 = Multiple selection allowed |
| 2 | $0004 | 1 = Scroll bar inside list rect |
| 7 | $0080 | 1 = List control invisible |

### memFlag Bit Values

| Bit | Mask | Name | Description |
|-----|------|------|-------------|
| 0-1 | $0003 | - | Member type (0=ptr, 1=hdl, 2=rsrc) |
| 5 | $0020 | MEM_NEVER | Member can never be selected |
| 6 | $0040 | MEM_DISABLE | Member is disabled (grayed) |
| 7 | $0080 | MEM_SEL | Member is currently selected |

### Extended Control Record Fields

| Offset | Size | Name | Description |
|--------|------|------|-------------|
| CtlColor+4 | 4 | CtlMemDraw | Custom member draw routine |
| +8 | 2 | CtlMemHeight | Member height in pixels |
| +10 | 2 | CtlMemSize | Member record size |
| +12 | 4 | CtlList | Pointer to list data |
| +16 | 4 | CtlListBar | Handle of scroll bar control |

## Function Details

### CreateList ($091C)

```
Input:  Stack - Window pointer (long)
              - ListRec pointer (long)
              - MemRec pointer (long)
Output: Stack - List control handle (long)
        Accumulator - Error code
```

Creates a new list control in the specified window.

### NewList ($101C)

```
Input:  Stack - NewMemPtr (long) - new member array (0=unchanged)
              - NewSize (word) - new list size (-1=unchanged)
              - NewStart (word) - new start index (-1=unchanged)
              - ListCtlHandle (long) - list control handle
Output: Accumulator - Error code
```

Modifies an existing list's contents without recreating it.

### NewList2 ($161C)

```
Input:  Stack - NewDrawProc (long) - new draw routine ($FFFFFFFF=unchanged)
              - NewMemPtr (long) - new member array (0=unchanged)
              - NewSize (word) - new list size (-1=unchanged)
              - NewStart (word) - new start index (-1=unchanged)
              - ListCtlHandle (long) - list control handle
Output: Accumulator - Error code
```

Extended version of NewList with draw procedure option.

### NextMember ($0B1C)

```
Input:  Stack - Space for result (long)
              - StartIndex (word) - where to start searching
              - ListCtlHandle (long)
Output: Stack - Member index (word), memPtr (long)
        Accumulator - Error code
```

Finds the next selected member starting from StartIndex. Returns -1 if none found.

### NextMember2 ($121C)

```
Input:  Stack - Space for result (long+word)
              - SearchFlags (word) - what to search for
              - StartIndex (word) - where to start
              - ListCtlHandle (long)
Output: Stack - Index (word), memPtr (long)
        Accumulator - Error code
```

Extended version with flags for searching:
- Bit 7 ($80): Find selected members
- Bit 6 ($40): Find disabled members
- Bit 5 ($20): Find "never select" members

### DrawMember ($0C1C)

```
Input:  Stack - MemberIndex (word)
              - ListCtlHandle (long)
Output: Accumulator - Error code
```

Redraws a single member in the list.

### SelectMember ($0D1C)

```
Input:  Stack - MemberIndex (word) - item to select
              - ListCtlHandle (long)
Output: Accumulator - Error code
```

Selects the specified member and scrolls it into view if necessary.

### SelectMember2 ($141C)

```
Input:  Stack - Flags (word) - selection flags
              - MemberIndex (word)
              - ListCtlHandle (long)
Output: Accumulator - Error code
```

Extended selection with flags:
- Bit 0: 1 = Select, 0 = Deselect
- Bit 1: 1 = Don't deselect others
- Bit 2: 1 = Don't scroll into view

### ResetMember ($0F1C)

```
Input:  Stack - ListCtlHandle (long)
Output: Accumulator - Error code
```

Deselects all members in the list.

### ResetMember2 ($131C)

```
Input:  Stack - Flags (word) - which flags to reset
              - ListCtlHandle (long)
Output: Accumulator - Error code
```

Reset specific member flags across all members.

### SortList ($0A1C)

```
Input:  Stack - ComparePtr (long) - compare routine address
              - ListCtlHandle (long)
Output: Accumulator - Error code
```

Sorts the list using the specified compare routine.

**Special ComparePtr values:**
- $00000000: Standard case-sensitive string sort
- $00000001: Case-insensitive string sort

### SortList2 ($151C)

```
Input:  Stack - ComparePtr (long) - compare routine
              - Flags (word) - sort options
              - ListCtlHandle (long)
Output: Accumulator - Error code
```

Extended sort with flags:
- Bit 15 of ComparePtr: Compare routine returns result on stack

### GetListDefProc ($0E1C)

```
Input:  Stack - Space for result (long)
Output: Stack - DefProc address (long)
        Accumulator - Error code
```

Returns the address of the list control definition procedure.

### GetListRect ($171C)

```
Input:  Stack - RectPtr (long) - where to store rectangle
              - ListCtlHandle (long)
Output: Rectangle filled in
        Accumulator - Error code
```

Gets the bounding rectangle of the list control.

### ListKey ($181C)

```
Input:  Stack - EventPtr (long) - pointer to event record
              - ListCtlHandle (long)
Output: Accumulator - Error code ($1C02 if event rejected)
```

Handles keyboard navigation:
- Up/Down arrows: Move selection
- Page Up/Page Down: Scroll by page
- Home/End: Jump to start/end
- Typing: Jump to matching item (type-ahead)
- Delete/Clear: Reset type-ahead prefix

### CompareStrings ($191C)

```
Input:  Stack - String2Ptr (long) - second string
              - String1Ptr (long) - first string
              - Flags (word) - comparison flags
Output: Stack - Result (word) - comparison result
        Accumulator - Error code
```

Compares two strings:
- Result < 0: String1 < String2
- Result = 0: Strings equal
- Result > 0: String1 > String2

**Flags:**
- Bit 0: Case-insensitive comparison
- Bit 15: GS/OS string format (word length prefix)

## Custom Draw Routine

Custom member draw routines are called with:

```
Input:  Stack - ListCtlHandle (long)
              - MemberRect (8 bytes) - rectangle to draw in
              - MemberIndex (word)
              - memPtr (long) - pointer to member data
              - memFlag (word) - member flags
Output: Clean up stack, RTL
```

The routine should draw the member within MemberRect, checking MEM_SEL and MEM_DISABLE flags for appropriate rendering.

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $0000 | noError | No error |
| $1C01 | badItemNumber | Invalid member index |
| $1C02 | listRejectEvent | ListKey rejected event |

## Source Correlation

### Source Files

| File | Content |
|------|---------|
| `(GS/OS toolbox source)` | Main List Manager implementation |
| `(GS/OS toolbox source)` | Constants and structure definitions |
| `(GS/OS toolbox source)` | Loader segment |

### Version History

- Version 2.3 (June 1988): MAX conversion
- Version 2.4 (Aug 1988): Code cleanup
- Version 2.5 (Nov 1988): MEM_NEVER bit added
- Version 3.0 ($0300): NewControl2 support
- Version 3.2: ListKey, CompareStrings added

### Change Notes (from source)

- Nov 1990: ListKey routine added for keyboard navigation
- Dec 1990: Target control support (Tab navigation, focus frame)
- Mar 1991: CompareStrings for case-insensitive, international-friendly comparison
- Mar 1991: 320-mode frame drawing fix (1 pixel vs 2 pixel width)

## Usage Examples

### Creating a List

```asm
; Create a simple list
        PushLong TheWindow          ; Window pointer
        PushLong #ListRecord        ; List configuration
        PushLong #MemberArray       ; Member data
        _CreateList
        PullLong ListHandle         ; Save handle

ListRecord:
        DC.W 10,10,150,200          ; Rectangle (y1,x1,y2,x2)
        DC.W 5                      ; List size (5 items)
        DC.W 4                      ; View size (4 visible)
        DC.W 0                      ; Type (Pascal strings)
        DC.W 0                      ; Start at first item
        DC.L 0                      ; CtlHandle (filled in)
        DC.L 0                      ; Draw proc (standard)
        DC.W 12                     ; Member height
        DC.W 6                      ; Member record size
        DC.L MemberArray            ; Pointer to members
        DC.L 0                      ; RefCon
        DC.L 0                      ; Scroll bar colors

MemberArray:
        DC.L String1                ; Member 0
        DC.W 0                      ; Flags
        DC.L String2                ; Member 1
        DC.W 0
        ; ... etc
```

### Finding Selected Items

```asm
; Find all selected items
        lda #-1                     ; Start before first item
FindLoop:
        pha                         ; Space for result
        pha
        pha
        inc a                       ; Next index
        pha
        PushLong ListHandle
        _NextMember
        pla                         ; Get memPtr
        sta memPtr
        pla
        sta memPtr+2
        pla                         ; Get index
        bmi NoMore                  ; -1 = no more selected
        ; Process selected item at index in A
        ; memPtr points to member string
        bra FindLoop
NoMore:
```

### Keyboard Handling

```asm
; In event loop, pass key events to list
        PushLong #EventRecord
        PushLong ListHandle
        _ListKey
        bcc Handled                 ; Carry clear = handled
        ; Key was not used by list
Handled:
```

### Sorting a List

```asm
; Case-insensitive sort
        PushLong #$00000001         ; Case-insensitive flag
        PushLong ListHandle
        _SortList

; Custom sort routine
        PushLong #MyCompare
        PushLong ListHandle
        _SortList
```

## Cross-References

### Tools Used

| Target | Purpose |
|--------|---------|
| Control Manager ($10) | Base control functionality |
| Memory Manager ($02) | Handle/memory allocation |
| QuickDraw ($04) | Drawing operations |
| Window Manager ($0E) | Window integration |
| Resource Manager ($1E) | Loading string resources |

### Tools That Use List Manager

- Standard File ($18) - File dialogs
- Font Manager ($1B) - ChooseFont dialog
- Finder - File lists
- Any application with scrolling lists

---
*Documentation Version: 2.0*
*Last Updated: 2026-01-26*
