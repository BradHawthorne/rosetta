# Dialog Manager ($15) - Complete Technical Reference

## Overview

| Property | Value |
|----------|-------|
| Component | Dialog Manager |
| Tool Number | $15 |
| Location | Bank $FC, Offset $6000 |
| Address Range | $FC6000 - $FC7FFF |
| Size | 8,192 bytes (8KB) |
| ROM Versions | ROM01, ROM3 |
## Historical Context: Communicating with Users

### Why Dialogs Exist

Applications need to communicate with users - ask questions, report problems, gather
information. Before GUIs, this was done inline with the main interface:

```
The Problem: Interrupting User Workflow
═══════════════════════════════════════════════════════════════════════════

    Command Line Era                     GUI Dialog Approach
    ──────────────────────────────       ──────────────────────────────────
    > DELETE FILE.TXT                    ┌─ Delete File ──────────────────┐
    Are you sure? (Y/N) _                │                                │
                                         │  ⚠️  Are you sure you want to  │
    Problems:                            │      delete "FILE.TXT"?        │
    - Easy to type "Y" by accident       │                                │
    - No way to review the question      │  This cannot be undone.        │
    - Text scrolls away                  │                                │
    - No visual hierarchy                │  [ Cancel ]      [ Delete ]    │
                                         │                   ▲             │
                                         └────────────────────│────────────┘
                                                              │
                                              Clearly separated from document
                                              User must acknowledge
                                              Can't accidentally dismiss
```

### Modal vs Modeless

The Dialog Manager supports two paradigms:

```
Modal vs Modeless Dialogs
═══════════════════════════════════════════════════════════════════════════

    MODAL DIALOG                         MODELESS DIALOG
    (Blocks everything else)             (Coexists with document)

    ┌──────────────────────────────┐    ┌──────────────────────────────┐
    │ ░░░░░░░░░░░░░░░░░░░░░░░░░░░░ │    │ Document Window              │
    │ ░░░┌── Save Changes? ──┐░░░░ │    │ ┌── Find ────────────────┐   │
    │ ░░░│                   │░░░░ │    │ │ Find: [          ]     │   │
    │ ░░░│ Save before quit? │░░░░ │    │ │ [ Find Next ]          │   │
    │ ░░░│                   │░░░░ │    │ └────────────────────────┘   │
    │ ░░░│ [Don't] [Cancel]  │░░░░ │    │                              │
    │ ░░░│        [Save]     │░░░░ │    │ Text text text text text     │
    │ ░░░└───────────────────┘░░░░ │    │ text text text text text     │
    │ ░░░░░░░░░░░░░░░░░░░░░░░░░░░░ │    │                              │
    └──────────────────────────────┘    └──────────────────────────────┘

    - Background is disabled (░░)        - User can still work in document
    - Must respond before continuing     - Dialog stays open
    - Used for critical decisions        - Used for ongoing operations
    - Application waits in ModalDialog   - Handled via normal event loop

    Examples:                            Examples:
    - Save/Don't Save/Cancel            - Find/Replace
    - Delete confirmation               - Color picker
    - Error messages                    - Character map
```

### Alert Hierarchy

Apple's Human Interface Guidelines defined a three-tier alert system:

```
Alert Types and Their Meanings
═══════════════════════════════════════════════════════════════════════════

    STOP ALERT                    NOTE ALERT                 CAUTION ALERT
    (Data loss imminent)          (Information only)         (Potential problem)

    ┌────────────────────┐       ┌────────────────────┐     ┌────────────────────┐
    │   ╔═══╗            │       │   ╭───╮            │     │   ╱╲               │
    │   ║ ✖ ║  The disk  │       │   │ i │  Operation │     │  ╱  ╲  You are    │
    │   ╚═══╝  could not │       │   ╰───╯  complete. │     │ ╱ !! ╲ about to   │
    │         be read.   │       │                    │     │ ╲    ╱ replace... │
    │                    │       │    [ OK ]          │     │  ╲  ╱             │
    │    [ OK ]          │       │                    │     │   ╲╱              │
    └────────────────────┘       └────────────────────┘     │ [Cancel] [Replace]│
                                                            └────────────────────┘

    Icon: Stop sign (hand)        Icon: "i" in circle       Icon: Warning triangle
    Sound: 3 beeps               Sound: 1 beep              Sound: 2 beeps
    Use: Unrecoverable errors    Use: Confirmations         Use: Destructive actions
    Buttons: Usually just OK     Buttons: Usually OK        Buttons: Cancel + action

    The visual and audio cues help users quickly understand severity!
```

## Dialog Architecture

### Dialog Window Structure

```
Dialog as a Specialized Window
═══════════════════════════════════════════════════════════════════════════

    A dialog is built on top of a Window with special properties:

    ┌────────────────────────────────────────────────────────────────────┐
    │                         Dialog Window                              │
    │                                                                    │
    │  Window Record                    Dialog Record Extension          │
    │  ┌──────────────────────────┐    ┌──────────────────────────────┐ │
    │  │ wPort → GrafPort         │    │ dlgItemList → Item List      │ │
    │  │ wControls → Control List │    │ dlgEditItem → Edit Item #    │ │
    │  │ wRefCon → Dialog Record ─┼────│ dlgDefaultItem → Default Btn │ │
    │  │ wFrame = $04 (modal)     │    │ dlgCancelItem → Cancel Btn   │ │
    │  │ wKind → dialogKind       │    │ dlgBounds → Content Rect     │ │
    │  └──────────────────────────┘    │ dlgFilterProc → Event Filter │ │
    │                                  └──────────────────────────────┘ │
    │                                                                    │
    │  Dialog Items are implemented as Controls:                        │
    │  ┌──────────────────────────────────────────────────────────────┐ │
    │  │ Item 1: Button "OK"        → Control ($80000000)             │ │
    │  │ Item 2: Button "Cancel"    → Control ($80000000)             │ │
    │  │ Item 3: Static Text        → Control ($85000000)             │ │
    │  │ Item 4: Edit Text          → Control ($86000000) → LineEdit  │ │
    │  │ Item 5: Checkbox           → Control ($81000000)             │ │
    │  └──────────────────────────────────────────────────────────────┘ │
    └────────────────────────────────────────────────────────────────────┘
```

### Dialog Item List

```
Dialog Item List Structure
═══════════════════════════════════════════════════════════════════════════

    Items are stored in a linked list, each with:

    Item Record Layout:
    ┌────────────────────────────────────────────────────────────────────┐
    │ Offset  Size  Field           Description                          │
    ├────────────────────────────────────────────────────────────────────┤
    │ $00     4     itemNext        → Next item in list                  │
    │ $04     4     itemCtl         → Associated control handle          │
    │ $08     2     itemID          Item number (1-based)                │
    │ $0A     2     itemType        Type code (button, text, etc.)       │
    │ $0C     8     itemRect        Bounding rectangle                   │
    │ $14     2     itemFlag        Item flags                           │
    │ $16     var   itemData        Type-specific data                   │
    └────────────────────────────────────────────────────────────────────┘

    Item Types:
    ─────────────────────────────────────────────────────────────────────
    0  itemUserItem      User-defined drawing procedure
    1  itemButton        Push button (OK, Cancel, etc.)
    2  itemCheckBox      Checkbox
    3  itemRadioBtn      Radio button
    4  itemControl       Generic control
    5  itemStatText      Static (non-editable) text
    6  itemEditText      Editable text field
    7  itemIcon          Icon display
    8  itemPicture       Picture display

    Example Dialog Layout:
    ┌────────────────────────────────────────────────────────────────────┐
    │                                                                    │
    │   Item 5: Icon      Item 6: Static Text                            │
    │   ┌───────┐         "Please enter your name:"                      │
    │   │  📝   │                                                        │
    │   └───────┘         Item 7: Edit Text                              │
    │                     ┌────────────────────────────────────┐         │
    │                     │ John Doe                           │         │
    │                     └────────────────────────────────────┘         │
    │                                                                    │
    │   Item 3: Checkbox                  Item 1: Button  Item 2: Button │
    │   [✓] Remember me                   [ Cancel ]      [   OK   ]     │
    │                                                      └─ Default    │
    └────────────────────────────────────────────────────────────────────┘
```

### Modal Dialog Event Loop

```
ModalDialog Processing Flow
═══════════════════════════════════════════════════════════════════════════

    Application calls ModalDialog():
                    │
                    ▼
    ┌─────────────────────────────────────────────────────────────────────┐
    │                    ModalDialog Internal Loop                         │
    │                                                                      │
    │    ┌──────────────────────────────────────────────────────────────┐ │
    │    │                    GetNextEvent                              │ │
    │    └──────────────────────────────────────────────────────────────┘ │
    │                              │                                       │
    │                              ▼                                       │
    │    ┌──────────────────────────────────────────────────────────────┐ │
    │    │               Call Filter Procedure                          │ │
    │    │     (Application can intercept events)                       │ │
    │    │     If filter returns TRUE, loop continues                   │ │
    │    └──────────────────────────────────────────────────────────────┘ │
    │                              │                                       │
    │                              ▼                                       │
    │    ┌──────────────────────────────────────────────────────────────┐ │
    │    │               Handle Event                                    │ │
    │    │                                                               │ │
    │    │   mouseDown:                                                  │ │
    │    │     - FindDlogItem to locate clicked item                    │ │
    │    │     - TrackControl for buttons/checkboxes                    │ │
    │    │     - If edit text, set focus                                │ │
    │    │                                                               │ │
    │    │   keyDown:                                                    │ │
    │    │     - Return/Enter → click default button                    │ │
    │    │     - Escape/⌘. → click cancel button                        │ │
    │    │     - Tab → move to next edit field                          │ │
    │    │     - Otherwise → send to focused edit text                  │ │
    │    │                                                               │ │
    │    │   updateEvt:                                                  │ │
    │    │     - Redraw dialog items                                    │ │
    │    └──────────────────────────────────────────────────────────────┘ │
    │                              │                                       │
    │                              ▼                                       │
    │    ┌──────────────────────────────────────────────────────────────┐ │
    │    │               Item Activated?                                 │ │
    │    │     If button clicked, checkbox toggled, etc.                │ │
    │    │     Return item number to application                        │ │
    │    └──────────────────────────────────────────────────────────────┘ │
    │                              │                                       │
    │                              │ (If item activated)                   │
    └──────────────────────────────│───────────────────────────────────────┘
                                   │
                                   ▼
                    Application handles item
                    (e.g., OK clicked → close dialog)
```

## Function Reference

### Initialization Functions

#### DialogStartup ($0215)

```
DialogStartup - Start Dialog Manager
═══════════════════════════════════════════════════════════════════════════

Call Number: $0215
Category:    Initialization

Purpose:
    Initializes the Dialog Manager. Must be called before creating
    any dialogs.

Prerequisites:
    - Tool Locator started
    - Memory Manager started
    - Window Manager started
    - Control Manager started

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
```

### Dialog Creation Functions

#### NewModalDialog ($0B15)

```
NewModalDialog - Create Modal Dialog
═══════════════════════════════════════════════════════════════════════════

Call Number: $0B15
Category:    Creation

Purpose:
    Creates a new modal dialog from a template. The dialog is created
    but not displayed until ModalDialog is called.

Stack Frame:
    Before:                              After:
    ┌─────────────────────────────┐     ┌─────────────────────────────┐
    │      Return Address         │     │      Return Address         │
    ├─────────────────────────────┤     ├─────────────────────────────┤
    │      Space (4 bytes)        │     │   Dialog Pointer (4)        │ ◄─SP
    ├─────────────────────────────┤     └─────────────────────────────┘
    │    Template Pointer (4)     │ ◄─ SP
    └─────────────────────────────┘

Parameters:
    Template (4 bytes) - Pointer to dialog template

Template Format:
    Offset  Size  Field
    ───────────────────────────────────────────────────
    $00     8     boundsRect     Dialog bounds (top, left, bottom, right)
    $08     2     visible        Initial visibility
    $0A     4     refCon         Application reference
    $0E     2     itemCount      Number of items
    $10     var   items[]        Array of item templates

Item Template Format:
    $00     2     itemID         Item number
    $02     2     itemType       Item type
    $04     8     itemRect       Item rectangle
    $0C     var   itemData       Type-specific data (title, etc.)

Returns:
    Dialog Pointer (4 bytes) - Pointer to dialog, or NULL on error
```

#### GetNewModalDialog ($0A15)

```
GetNewModalDialog - Create Dialog from Resource
═══════════════════════════════════════════════════════════════════════════

Call Number: $0A15
Category:    Creation

Purpose:
    Creates a modal dialog from a dialog resource (rDLOG).

Stack Frame:
    Before:                              After:
    ┌─────────────────────────────┐     ┌─────────────────────────────┐
    │      Return Address         │     │      Return Address         │
    ├─────────────────────────────┤     ├─────────────────────────────┤
    │      Space (4 bytes)        │     │   Dialog Pointer (4)        │ ◄─SP
    ├─────────────────────────────┤     └─────────────────────────────┘
    │    Resource ID (4)          │ ◄─ SP
    └─────────────────────────────┘

Parameters:
    Resource ID (4 bytes) - rDLOG resource ID

Returns:
    Dialog Pointer (4 bytes) - Pointer to dialog
```

#### CloseDialog ($0C15)

```
CloseDialog - Close and Dispose Dialog
═══════════════════════════════════════════════════════════════════════════

Call Number: $0C15
Category:    Disposal

Purpose:
    Closes a dialog and releases all associated resources.

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │  Dialog (hi)    │
    ├─────────────────┤
    │  Dialog (lo)    │ ◄─ SP
    └─────────────────┘

Side Effects:
    - Window closed
    - All controls disposed
    - Memory freed
```

### Dialog Handling Functions

#### ModalDialog ($0D15)

```
ModalDialog - Run Modal Dialog Event Loop
═══════════════════════════════════════════════════════════════════════════

Call Number: $0D15
Category:    Event Loop

Purpose:
    Runs the modal dialog event loop. Displays the dialog, handles
    all events, and returns when an item is activated.

Stack Frame:
    Before:                              After:
    ┌─────────────────────────────┐     ┌─────────────────────────────┐
    │      Return Address         │     │      Return Address         │
    ├─────────────────────────────┤     ├─────────────────────────────┤
    │      Space (2 bytes)        │     │   Item Number (2)           │ ◄─SP
    ├─────────────────────────────┤     └─────────────────────────────┘
    │    Filter Proc (4)          │
    ├─────────────────────────────┤
    │    Dialog Pointer (4)       │ ◄─ SP
    └─────────────────────────────┘

Parameters:
    Dialog (4)     - Dialog to run
    Filter (4)     - Event filter procedure (or NULL)

Returns:
    Item Number (2) - Item that was activated (1-based)

Filter Procedure:
    Called for each event before dialog processes it.
    Can intercept events or perform custom handling.

    FilterProc(dialog, event, itemHit)
        ; Return TRUE if event handled, FALSE to continue
        RTL

Usage:
    ; Create dialog
    PushLong #0
    PushLong #DialogTemplate
    _NewModalDialog
    PullLong dialogPtr

    ; Run dialog until OK or Cancel
@loop:
    PushWord #0               ; Space for item
    PushLong #0               ; No filter
    PushLong dialogPtr
    _ModalDialog
    PLA                       ; Get item number

    CMP   #kOKItem
    BEQ   @handleOK
    CMP   #kCancelItem
    BEQ   @handleCancel
    ; Handle other items...
    BRA   @loop

@handleOK:
    ; Validate and accept
    ; ...

@handleCancel:
    ; Close without saving
    PushLong dialogPtr
    _CloseDialog
```

#### IsDialogEvent ($0E15)

```
IsDialogEvent - Check if Event is for a Dialog
═══════════════════════════════════════════════════════════════════════════

Call Number: $0E15
Category:    Events

Purpose:
    Determines if an event should be handled by a modeless dialog.

Stack Frame:
    Before:                              After:
    ┌─────────────────────────────┐     ┌─────────────────────────────┐
    │      Return Address         │     │      Return Address         │
    ├─────────────────────────────┤     ├─────────────────────────────┤
    │      Space (2 bytes)        │     │   Boolean Result (2)        │ ◄─SP
    ├─────────────────────────────┤     └─────────────────────────────┘
    │    Event Pointer (4)        │ ◄─ SP
    └─────────────────────────────┘

Returns:
    Boolean (2) - TRUE if event is for a dialog
```

#### DialogSelect ($0F15)

```
DialogSelect - Handle Modeless Dialog Event
═══════════════════════════════════════════════════════════════════════════

Call Number: $0F15
Category:    Events

Purpose:
    Handles an event for a modeless dialog. Returns the item
    activated, if any.

Stack Frame:
    Before:                              After:
    ┌─────────────────────────────┐     ┌─────────────────────────────┐
    │      Return Address         │     │      Return Address         │
    ├─────────────────────────────┤     ├─────────────────────────────┤
    │      Space (4 - dialog)     │     │   Dialog Pointer (4)        │
    ├─────────────────────────────┤     ├─────────────────────────────┤
    │      Space (2 - item)       │     │   Item Number (2)           │ ◄─SP
    ├─────────────────────────────┤     └─────────────────────────────┘
    │    Event Pointer (4)        │ ◄─ SP
    └─────────────────────────────┘

Returns:
    Item Number (2)     - Activated item (0 if none)
    Dialog Pointer (4)  - Dialog that handled event
```

### Alert Functions

#### Alert ($2615)

```
Alert - Display Generic Alert
═══════════════════════════════════════════════════════════════════════════

Call Number: $2615
Category:    Alerts

Purpose:
    Displays a generic alert dialog from a template and waits for
    user response.

Stack Frame:
    Before:                              After:
    ┌─────────────────────────────┐     ┌─────────────────────────────┐
    │      Return Address         │     │      Return Address         │
    ├─────────────────────────────┤     ├─────────────────────────────┤
    │      Space (2 bytes)        │     │   Item Number (2)           │ ◄─SP
    ├─────────────────────────────┤     └─────────────────────────────┘
    │    Filter Proc (4)          │
    ├─────────────────────────────┤
    │    Alert ID (4)             │ ◄─ SP
    └─────────────────────────────┘

Parameters:
    Alert ID (4) - Resource ID of alert template (rALRT)
    Filter (4)   - Event filter (or NULL)

Returns:
    Item Number (2) - Button clicked (1 = first, 2 = second, etc.)
```

#### StopAlert ($2715)

```
StopAlert - Display Stop Alert (Error)
═══════════════════════════════════════════════════════════════════════════

Call Number: $2715
Category:    Alerts

Purpose:
    Displays a stop alert with the stop icon and error sound.
    Used for unrecoverable errors or serious problems.

Stack Frame:
    Before:                              After:
    ┌─────────────────────────────┐     ┌─────────────────────────────┐
    │      Return Address         │     │      Return Address         │
    ├─────────────────────────────┤     ├─────────────────────────────┤
    │      Space (2 bytes)        │     │   Item Number (2)           │ ◄─SP
    ├─────────────────────────────┤     └─────────────────────────────┘
    │    Filter Proc (4)          │
    ├─────────────────────────────┤
    │    Alert ID (4)             │ ◄─ SP
    └─────────────────────────────┘

Icon: Stop sign (hand)
Sound: 3 beeps

Example:
    ; Alert resource for disk error
    PushWord #0               ; Space
    PushLong #0               ; No filter
    PushLong #kDiskErrorAlert
    _StopAlert
    PLA                       ; Item clicked (probably OK)
```

#### NoteAlert ($2815)

```
NoteAlert - Display Note Alert (Information)
═══════════════════════════════════════════════════════════════════════════

Call Number: $2815
Category:    Alerts

Purpose:
    Displays a note alert with the information icon.
    Used for confirmations or informational messages.

Stack Frame:
    Same as Alert

Icon: "i" in circle
Sound: 1 beep
```

#### CautionAlert ($2915)

```
CautionAlert - Display Caution Alert (Warning)
═══════════════════════════════════════════════════════════════════════════

Call Number: $2915
Category:    Alerts

Purpose:
    Displays a caution alert with the warning icon.
    Used when action may cause data loss or other problems.

Stack Frame:
    Same as Alert

Icon: Warning triangle with "!"
Sound: 2 beeps

Example:
    ; Confirm delete
    PushWord #0               ; Space
    PushLong #0               ; No filter
    PushLong #kDeleteAlert
    _CautionAlert
    PLA
    CMP   #kDeleteButton      ; Did they click Delete?
    BEQ   @doDelete
    ; They clicked Cancel
```

### Item Management Functions

#### GetDlogItemValue ($1815) / SetDlogItemValue ($1915)

```
GetDlogItemValue / SetDlogItemValue - Get/Set Item Value
═══════════════════════════════════════════════════════════════════════════

Call Numbers: $1815 (Get), $1915 (Set)
Category:     Items

Purpose:
    Gets or sets the value of a dialog item.
    For checkboxes: 0 = unchecked, 1 = checked
    For radio buttons: 0 = unselected, 1 = selected
    For buttons: not applicable (always 0)

GetDlogItemValue Stack:
    Before:                              After:
    ┌─────────────────────────────┐     ┌─────────────────────────────┐
    │      Return Address         │     │      Return Address         │
    ├─────────────────────────────┤     ├─────────────────────────────┤
    │      Space (2 bytes)        │     │   Value (2)                 │ ◄─SP
    ├─────────────────────────────┤     └─────────────────────────────┘
    │    Item Number (2)          │
    ├─────────────────────────────┤
    │    Dialog Pointer (4)       │ ◄─ SP
    └─────────────────────────────┘

SetDlogItemValue Stack:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │   Value         │
    ├─────────────────┤
    │   Item Number   │
    ├─────────────────┤
    │  Dialog (hi)    │
    ├─────────────────┤
    │  Dialog (lo)    │ ◄─ SP
    └─────────────────┘
```

#### GetDlogItemText ($1C15) / SetDlogItemText ($1D15)

```
GetDlogItemText / SetDlogItemText - Get/Set Edit Item Text
═══════════════════════════════════════════════════════════════════════════

Call Numbers: $1C15 (Get), $1D15 (Set)
Category:     Items

Purpose:
    Gets or sets the text content of an edit text item.

GetDlogItemText Stack:
    Before:                              After:
    ┌─────────────────────────────┐     ┌─────────────────────────────┐
    │      Return Address         │     │      Return Address         │ ◄─SP
    ├─────────────────────────────┤     └─────────────────────────────┘
    │    Buffer Pointer (4)       │     (Text copied to buffer)
    ├─────────────────────────────┤
    │    Item Number (2)          │
    ├─────────────────────────────┤
    │    Dialog Pointer (4)       │ ◄─ SP
    └─────────────────────────────┘

SetDlogItemText Stack:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │  Text Ptr (hi)  │
    ├─────────────────┤
    │  Text Ptr (lo)  │
    ├─────────────────┤
    │   Item Number   │
    ├─────────────────┤
    │  Dialog (hi)    │
    ├─────────────────┤
    │  Dialog (lo)    │ ◄─ SP
    └─────────────────┘

Example:
    ; Get text from name field
    PushLong dialogPtr
    PushWord #kNameField
    PushLong #nameBuffer
    _GetDlogItemText

    ; Set text in greeting field
    PushLong dialogPtr
    PushWord #kGreetingField
    PushLong #greetingStr
    _SetDlogItemText
```

#### SelectDlogItemText ($1E15)

```
SelectDlogItemText - Select Text in Edit Item
═══════════════════════════════════════════════════════════════════════════

Call Number: $1E15
Category:    Items

Purpose:
    Selects a range of text in an edit text item, or sets
    the insertion point.

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │   End Position  │
    ├─────────────────┤
    │   Start Pos     │
    ├─────────────────┤
    │   Item Number   │
    ├─────────────────┤
    │  Dialog (hi)    │
    ├─────────────────┤
    │  Dialog (lo)    │ ◄─ SP
    └─────────────────┘

Parameters:
    Dialog (4)      - Dialog pointer
    Item Number (2) - Edit text item
    Start (2)       - Selection start (0 = beginning)
    End (2)         - Selection end ($FFFF = end of text)

Example:
    ; Select all text in name field
    PushLong dialogPtr
    PushWord #kNameField
    PushWord #0               ; Start at beginning
    PushWord #$FFFF           ; Select to end
    _SelectDlogItemText
```

### Item State Functions

#### SetDefDlogItem ($2315)

```
SetDefDlogItem - Set Default Button
═══════════════════════════════════════════════════════════════════════════

Call Number: $2315
Category:    Items

Purpose:
    Sets which button is activated when Return/Enter is pressed.
    The default button is drawn with a bold outline.

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │   Item Number   │
    ├─────────────────┤
    │  Dialog (hi)    │
    ├─────────────────┤
    │  Dialog (lo)    │ ◄─ SP
    └─────────────────┘

Visual Effect:
    Normal button:    Default button:
    ┌─────────┐       ╔═════════╗
    │   OK    │       ║   OK    ║  ← Bold outline
    └─────────┘       ╚═════════╝
```

## Error Codes

```
Dialog Manager Error Codes
═══════════════════════════════════════════════════════════════════════════

    Code    Name                  Description
    ──────────────────────────────────────────────────────────────────────
    $0000   noError               No error
    $1501   dlgNotStarted         Dialog Manager not started
    $1502   dlgBadDialog          Invalid dialog pointer
    $1503   dlgBadItem            Invalid item number
    $1504   dlgBadTemplate        Invalid template format
    $1505   dlgNoMemory           Memory allocation failed
```

## Usage Examples

### Example 1: Simple Confirmation Dialog

```asm
;═══════════════════════════════════════════════════════════════════════════
; Display "Save changes?" dialog
;═══════════════════════════════════════════════════════════════════════════

AskSaveChanges  ENTRY
                ; Create dialog from template
                PushLong #0             ; Space for dialog ptr
                PushLong #SaveDlogTmpl
                _NewModalDialog
                PullLong dialogPtr
                BCS   @error

                ; Run modal loop
@loop:
                PushWord #0             ; Space for item
                PushLong #0             ; No filter
                PushLong dialogPtr
                _ModalDialog
                PLA                     ; Get clicked item

                CMP   #kSaveBtn
                BEQ   @doSave
                CMP   #kDontSaveBtn
                BEQ   @dontSave
                CMP   #kCancelBtn
                BEQ   @cancelled
                BRA   @loop             ; Unknown item, continue

@doSave:
                LDA   #1                ; Return "save" flag
                STA   result
                BRA   @close

@dontSave:
                LDA   #0                ; Return "don't save" flag
                STA   result
                BRA   @close

@cancelled:
                LDA   #-1               ; Return "cancelled" flag
                STA   result

@close:
                PushLong dialogPtr
                _CloseDialog

                LDA   result
                RTL

@error:         LDA   #-1
                RTL

; Dialog template
SaveDlogTmpl:
                DC.W    100, 100, 180, 400   ; Bounds
                DC.W    0                     ; Not visible initially
                DC.L    0                     ; RefCon
                DC.W    4                     ; 4 items

                ; Item 1: Save button (default)
                DC.W    1                     ; ID
                DC.W    itemButton            ; Type
                DC.W    50, 230, 70, 290      ; Rect
                DC.B    4, "Save"             ; Title

                ; Item 2: Don't Save button
                DC.W    2
                DC.W    itemButton
                DC.W    50, 100, 70, 180
                DC.B    10, "Don't Save"

                ; Item 3: Cancel button
                DC.W    3
                DC.W    itemButton
                DC.W    50, 10, 70, 80
                DC.B    6, "Cancel"

                ; Item 4: Static text
                DC.W    4
                DC.W    itemStatText
                DC.W    10, 10, 40, 290
                DC.B    30, "Save changes to \"Document\"?"
```

### Example 2: Data Entry Dialog

```asm
;═══════════════════════════════════════════════════════════════════════════
; Get user name and email
;═══════════════════════════════════════════════════════════════════════════

GetUserInfo     ENTRY
                PushLong #0
                PushLong #UserInfoTmpl
                _NewModalDialog
                PullLong dialogPtr
                BCS   @error

                ; Set default button
                PushLong dialogPtr
                PushWord #kOKItem
                _SetDefDlogItem

                ; Select all text in name field for easy replacement
                PushLong dialogPtr
                PushWord #kNameItem
                PushWord #0
                PushWord #$FFFF
                _SelectDlogItemText

@loop:
                PushWord #0
                PushLong #0
                PushLong dialogPtr
                _ModalDialog
                PLA

                CMP   #kOKItem
                BEQ   @validate
                CMP   #kCancelItem
                BEQ   @cancelled
                BRA   @loop

@validate:
                ; Get the entered text
                PushLong dialogPtr
                PushWord #kNameItem
                PushLong #nameBuffer
                _GetDlogItemText

                ; Check if name is empty
                LDA   nameBuffer        ; Length byte
                AND   #$FF
                BNE   @nameOK

                ; Show error - name required
                PushWord #0
                PushLong #0
                PushLong #kNameRequiredAlert
                _NoteAlert
                PLA

                ; Select name field again
                PushLong dialogPtr
                PushWord #kNameItem
                PushWord #0
                PushWord #$FFFF
                _SelectDlogItemText
                BRA   @loop

@nameOK:
                ; Get email
                PushLong dialogPtr
                PushWord #kEmailItem
                PushLong #emailBuffer
                _GetDlogItemText

                ; Success
                LDA   #1
                BRA   @close

@cancelled:
                LDA   #0

@close:
                PHA
                PushLong dialogPtr
                _CloseDialog
                PLA
                RTL

@error:         LDA   #0
                RTL
```

## Source Correlation

```
Source File Mapping
═══════════════════════════════════════════════════════════════════════════

    ROM Address     Source File                      Function
    ──────────────────────────────────────────────────────────────────────
    $FC6000        (toolbox source)   Entry dispatcher
    $FC6200        (toolbox source)   DialogStartup/Shutdown
    $FC6400        (toolbox source)   NewModalDialog
    $FC6800        (toolbox source)   ModalDialog loop
    $FC6C00        (toolbox source)   Item management
    $FC7000        (toolbox source)   Alert functions
    $FC7400        (toolbox source)   Edit functions
```

## Cross-References

### Dependencies

```
Dialog Manager Dependency Tree
═══════════════════════════════════════════════════════════════════════════

    ┌──────────────────────────────────────────────────────────────────┐
    │                     Dialog Manager ($15)                          │
    └───────────────────────────────┬──────────────────────────────────┘
                                    │
        ┌───────────────────────────┼───────────────────────────────┐
        ▼                           ▼                               ▼
    ┌───────────┐           ┌───────────────┐               ┌───────────┐
    │  Window   │           │   Control     │               │   Event   │
    │  Manager  │           │   Manager     │               │  Manager  │
    │  ($0E)    │           │   ($10)       │               │   ($06)   │
    └───────────┘           └───────────────┘               └───────────┘
                                    │
                            ┌───────┴───────┐
                            ▼               ▼
                    ┌───────────┐   ┌───────────┐
                    │ LineEdit  │   │   Scrap   │
                    │   ($14)   │   │  Manager  │
                    │(edit text)│   │   ($16)   │
                    └───────────┘   └───────────┘

    Dialog Manager provides:
    - Modal and modeless dialogs
    - Standard alert dialogs
    - Item management (buttons, text, checkboxes)
    - Edit text integration
```

---
*Documentation Version: 2.0*
*Last Updated: 2026-01-26*
