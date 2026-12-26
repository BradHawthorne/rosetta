# Dialog Manager Documentation (Tool #15)

| Property | Value |
|----------|-------|
| Component | Dialog Manager Documentation (Tool #15) |
| Tool Number | $15 (21) |
| Location | Banks $FD-$FE (Toolbox) |
| ROM Versions | 3.3 |
| Source Files | `GSToolbox/DialogMgr/` |


Source: `GSToolbox/DialogMgr/`
ROM Location: Banks $FD-$FE (Toolbox)
Version: 3.3
Tool Number: $15 (21)

## Overview

The Dialog Manager provides modal and modeless dialog support for Apple IIGS applications. Originally written by Jean-Charles Mourey and modified by Harry Yee, it handles dialog windows, standard dialog items, alert boxes, and filter procedures.

### Key Features

1. **Modal dialogs** - Blocks until user responds
2. **Modeless dialogs** - Non-blocking windows
3. **Alert boxes** - Standard warning/error dialogs
4. **Dialog items** - 19 standard item types
5. **Custom items** - Application-defined items
6. **Filter procedures** - Event interception

## Dialog Architecture

### Dialog Types

```
Dialog Types:
  ┌─────────────────────────────────────────┐
  │ Modal Dialog                            │
  │  - Blocks event loop                    │
  │  - Requires user response               │
  │  - Typically centered on screen         │
  │  - Has default/cancel buttons           │
  └─────────────────────────────────────────┘

  ┌─────────────────────────────────────────┐
  │ Modeless Dialog                         │
  │  - Does not block                       │
  │  - Coexists with main windows           │
  │  - Uses IsDialogEvent/DialogSelect      │
  │  - Can be moved, hidden                 │
  └─────────────────────────────────────────┘
```

### Dialog Structure

```
Dialog = Window + Items:
  ┌─────────────────────────────────────────┐
  │ Window Record                           │
  ├─────────────────────────────────────────┤
  │ Item List                               │
  │   Item 1: OK Button                     │
  │   Item 2: Cancel Button                 │
  │   Item 3: Static Text                   │
  │   Item 4: Edit Line                     │
  │   ...                                   │
  ├─────────────────────────────────────────┤
  │ Dialog Extensions                       │
  │   defaultItem, cancelItem               │
  │   filterProc, editItem                  │
  └─────────────────────────────────────────┘
```

## Dialog Item Types

### Control Items (0-4)

| Type | Name | Description |
|------|------|-------------|
| 0 | Button | Push button (OK, Cancel, etc.) |
| 1 | Checkbox | On/off toggle with label |
| 2 | RadioButton | Mutually exclusive selection |
| 3 | Scroll | Scroll bar control |
| 4 | UserCtl | Custom control defProc |

### Text Items (5-7)

| Type | Name | Description |
|------|------|-------------|
| 5 | StatText | Static text label |
| 6 | LongStatText | Multi-line static text |
| 7 | EditLine | Single-line editable text |

### Visual Items (8-9)

| Type | Name | Description |
|------|------|-------------|
| 8 | IconButton | Button with icon |
| 9 | Picture | QuickDraw picture |

### Extended Items (10-18)

| Type | Name | Description |
|------|------|-------------|
| 10 | UserItem | App-defined draw/hit |
| 11 | UserItem2 | Extended user item |
| 12 | ItemDisable | Disabled marker |
| 13 | ListBox | Scrollable string list |
| 14 | PopUp | Pop-up menu |
| 15 | LongStatText2 | Long text variant |
| 16 | EditText | Multi-line TextEdit |
| 17 | IconItem | Static icon |
| 18 | Signature | Signature item |

## Alert Boxes

Standard alert dialogs with icons and buttons:

```
Alert Box Layout:
  ┌─────────────────────────────────────────┐
  │                                         │
  │   ┌─────┐                               │
  │   │  ⚠  │  Message text goes here      │
  │   │     │  with additional details     │
  │   └─────┘                               │
  │                                         │
  │            [ Cancel ]  [[ OK ]]         │
  │                                         │
  └─────────────────────────────────────────┘
```

### Alert Types

| Type | Icon | Usage |
|------|------|-------|
| Stop (0) | 🛑 | Error, operation failed |
| Note (1) | ℹ️ | Information message |
| Caution (2) | ⚠️ | Warning, proceed with caution |

### Alert Buttons

| Type | Buttons | Returns |
|------|---------|---------|
| OK | OK | 1 |
| OKCancel | OK, Cancel | 1, 2 |
| YesNo | Yes, No | 3, 4 |
| YesNoCancel | Yes, No, Cancel | 3, 4, 2 |

## Modal Dialog Flow

```
ModalDialog Flow:
  1. NewModalDialog(template)
     - Create dialog window
     - Create item controls
     - Show dialog

  2. Repeat:
     - Call ModalDialog(filterProc)
     - Handle returned itemHit

  3. Until done:
     - OK/Cancel clicked
     - Or application decides

  4. CloseDialog(dialogPtr)
     - Dispose items
     - Close window
```

## Filter Procedures

Filter procs intercept events before standard handling:

```
FilterProc(dialogPtr, eventPtr, itemHitPtr): boolean

Processing:
  1. Examine event
  2. Handle special cases:
     - Custom keyboard shortcuts
     - Special mouse handling
     - Timer events
  3. Return:
     - TRUE: Event handled, itemHit set
     - FALSE: Let Dialog Manager handle
```

### Standard Keyboard Handling

| Key | Default Action |
|-----|----------------|
| Return/Enter | Click default button |
| Escape | Click cancel button |
| Command-. | Click cancel button |
| Tab | Next edit field |
| Shift-Tab | Previous edit field |

## Tool Calls

### Initialization

| Call | Number | Description |
|------|--------|-------------|
| DialogBootInit | $0115 | Boot initialization |
| DialogStartUp | $0215 | Application startup |
| DialogShutDown | $0315 | Application shutdown |
| DialogVersion | $0415 | Get version number |
| DialogReset | $0515 | Reset |
| DialogStatus | $0615 | Check if active |

### Dialog Creation

| Call | Number | Description |
|------|--------|-------------|
| NewModalDialog | $0915 | Create modal dialog |
| NewModelessDialog | $0A15 | Create modeless dialog |
| GetNewDlog | $1615 | Create from resource |
| GetNewModalDialog | $2015 | Modal from resource |
| CloseDialog | $0B15 | Close and dispose |

### Dialog Items

| Call | Number | Description |
|------|--------|-------------|
| GetDItemType | $0C15 | Get item type |
| GetDItemValue | $1915 | Get item value |
| SetDItemValue | $1A15 | Set item value |
| GetDItemText | $1B15 | Get item text |
| SetDItemText | $1C15 | Set item text |
| GetDItemRect | $0D15 | Get item rectangle |
| SetDItemRect | $0E15 | Set item rectangle |

### Item Control

| Call | Number | Description |
|------|--------|-------------|
| EnableDItem | $1015 | Enable item |
| DisableDItem | $0F15 | Disable item |
| ShowDItem | $2715 | Show item |
| HideDItem | $2615 | Hide item |
| SelectDItemText | $1715 | Select edit text |

### Dialog Handling

| Call | Number | Description |
|------|--------|-------------|
| ModalDialog | $1115 | Run modal event loop |
| ModalDialog2 | $2515 | Extended modal loop |
| IsDialogEvent | $1215 | Test event for dialog |
| DialogSelect | $1315 | Handle modeless event |
| DefaultFilter | $2A15 | Standard filter proc |

### Alerts

| Call | Number | Description |
|------|--------|-------------|
| Alert | $1715 | Display alert from template |
| StopAlert | $1815 | Display stop alert |
| NoteAlert | $2115 | Display note alert |
| CautionAlert | $2215 | Display caution alert |
| ErrorSound | $2D15 | Play error sound |

### Default/Cancel Items

| Call | Number | Description |
|------|--------|-------------|
| GetDefButton | $1D15 | Get default button |
| SetDefButton | $1E15 | Set default button |
| GetCancelButton | $2815 | Get cancel button |
| SetCancelButton | $2915 | Set cancel button |

### Dialog Properties

| Call | Number | Description |
|------|--------|-------------|
| GetDItemHandle | $1415 | Get item handle |
| SetDAFont | $1515 | Set dialog font |
| ParamText | $1B15 | Set parameter text |
| SetUserItemProcGl | $2B15 | Set user item proc |
| GetUserItemProcGl | $2C15 | Get user item proc |

## Item Interaction

### Getting Item Information

```
GetDItemType:
  - Returns item type code (0-18)

GetDItemValue:
  - For buttons: 0
  - For checkboxes: 0=unchecked, 1=checked
  - For radios: 0=off, 1=on
  - For scrollbars: current value
  - For popups: current selection

GetDItemText:
  - For StatText: label text
  - For EditLine: user input
  - For EditText: full text content
```

### Setting Item State

```
SetDItemValue:
  - For checkboxes: 0=uncheck, 1=check
  - For radios: 0=off, 1=on
  - For scrollbars: new position
  - For popups: new selection

EnableDItem/DisableDItem:
  - Enable: item responds to clicks
  - Disable: item is dimmed and inactive

ShowDItem/HideDItem:
  - Show: make item visible
  - Hide: make item invisible
```

## Radio Button Groups

Radio buttons in a dialog should be grouped:

```
Radio Button Group:
  Item 3: Radio "Option A" (group 1)
  Item 4: Radio "Option B" (group 1)
  Item 5: Radio "Option C" (group 1)

Handling:
  1. When radio clicked:
  2. Set that radio value = 1
  3. Set all other radios in group = 0
  4. This must be done by application
```

## Edit Field Handling

```
Edit Line Features:
  - Single line text entry
  - Automatic text selection
  - Cut/Copy/Paste support
  - Tab navigation between fields

Edit Text Features:
  - Multi-line text entry
  - Full TextEdit capabilities
  - Scrolling support
  - Word wrap
```

## Resource Templates

### Dialog Template Resource

```
rControlList ($800A):
  numItems  (2)   - Item count
  item[0]   (var) - First item template
  item[1]   (var) - Second item template
  ...
```

### Alert Template Resource

```
rAlertString ($8015):
  bounds    (8)   - Alert rectangle
  alertType (2)   - Icon type
  buttonType(2)   - Button configuration
  strRef    (4)   - Message string reference
```

## Source Files

| File | Description |
|------|-------------|
| dialog.asm | Complete Dialog Manager source |
| special.macros | Dialog-specific macros |
| MakeFile | Build instructions |

## Version History

| Version | Date | Author | Changes |
|---------|------|--------|---------|
| 1.3 | Jan 1987 | Steven Glass | DefProc fixes |
| 2.0 | Apr 1987 | Dan Hitchens | LongStatText2, IsDialogEvent |
| 2.1 | Feb 1988 | Harry Yee | MAX build, ROM |
| 2.2 | Mar 1988 | Harry Yee | Enable/Disable fixes |
| 3.3 | Current | - | Final version |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| Window Manager | Dialog windows |
| Control Manager | Dialog controls |
| Menu Manager | Pop-up items |
| LineEdit | Edit line items |
| TextEdit | Edit text items |
| Resource Manager | Dialog templates |
| QuickDraw | Item drawing |

## References

- GSToolbox/DialogMgr/dialog.asm
- Apple IIGS Toolbox Reference Volume 2