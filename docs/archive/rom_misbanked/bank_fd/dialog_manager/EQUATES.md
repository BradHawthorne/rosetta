# Dialog Manager Equates (Tool #15)

| Property | Value |
|----------|-------|
| Component | Dialog Manager Equates (Tool #15) |
| Tool Number | $15 (21) |
| ROM Versions | 3.3 |
| Source Files | `GSToolbox/DialogMgr/dialog.asm` |


Source: `GSToolbox/DialogMgr/dialog.asm`
Version: 3.3
Tool Number: $15 (21)

## Constants

| Name | Value | Description |
|------|-------|-------------|
| DiaToolNum | $15 | Tool set number (21) |
| DialogVersion | $0303 | Version 3.3 |

## Dialog Item Types

| Value | Name | Description |
|-------|------|-------------|
| 0 | Button | Push button control |
| 1 | Checkbox | Checkbox control |
| 2 | RadioButton | Radio button control |
| 3 | Scroll | Scroll bar control |
| 4 | UserCtl | User-defined control |
| 5 | StatText | Static text (not editable) |
| 6 | LongStatText | Long static text |
| 7 | EditLine | Single-line edit field |
| 8 | IconButton | Icon button |
| 9 | Picture | QuickDraw picture |
| 10 | UserItem | Application-defined item |
| 11 | UserItem2 | Extended user item |
| 12 | ItemDisable | Disabled item marker |
| 13 | ListBox | Scrollable list |
| 14 | PopUp | Pop-up menu control |
| 15 | LongStatText2 | Long static text type 2 |
| 16 | EditText | Multi-line edit (TextEdit) |
| 17 | IconItem | Icon item |
| 18 | Signature | Signature item |

## Item Part Codes

| Value | Name | Description |
|-------|------|-------------|
| 2 | buttonPart | Button part |
| 3 | checkPart | Checkbox part |
| 4 | radioPart | Radio button part |
| 5-8 | scrollParts | Scroll bar parts |
| 9 | userPart | User control part |
| 10 | statTextPart | Static text |
| 11 | longStatPart | Long static text |
| 12 | editLinePart | Edit line |
| 13 | iconButtonPart | Icon button |
| 14 | picturePart | Picture |
| 15 | longStatPart2 | Long static text 2 |

## Alert Types

| Value | Name | Description |
|-------|------|-------------|
| 0 | stopIcon | Stop sign (error) |
| 1 | noteIcon | Note (information) |
| 2 | cautionIcon | Caution (warning) |

## Alert Button Types

| Value | Name | Buttons |
|-------|------|---------|
| 0 | okAlert | OK only |
| 1 | okCancelAlert | OK, Cancel |
| 2 | yesNoAlert | Yes, No |
| 3 | yesNoCancelAlert | Yes, No, Cancel |

## Alert Button Returns

| Value | Name | Description |
|-------|------|-------------|
| 1 | okButton | OK clicked |
| 2 | cancelButton | Cancel clicked |
| 3 | yesButton | Yes clicked |
| 4 | noButton | No clicked |

## Dialog Item Record

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | itemRect | 8 | Item bounding rectangle |
| $08 | itemType | 2 | Item type code |
| $0A | itemData | 4 | Type-specific data |
| $0E | itemID | 2 | Unique item identifier |
| $10 | itemFlag | 2 | Item flags |
| $12 | (varies) | var | Type-specific extension |

## Dialog Template

```
Dialog Template:
  $00  numItems   (2)  - Number of items
  $02  itemList   (var) - Array of item templates

Item Template:
  $00  itemID     (2)  - Item identifier
  $02  itemRect   (8)  - Bounding rectangle
  $0A  itemType   (2)  - Item type
  $0C  itemData   (var) - Type-specific data
```

## Dialog Window Extension

The Dialog Manager extends window records with dialog-specific data:

| Field | Description |
|-------|-------------|
| itemList | List of dialog items |
| defaultItem | Default button item ID |
| cancelItem | Cancel button item ID |
| filterProc | Event filter procedure |

## Error Codes ($15xx)

| Value | Name | Description |
|-------|------|-------------|
| $1501 | paramErr | Invalid parameter |
| $1502 | memFullErr | Memory allocation failed |
| $1503 | badDlogID | Invalid dialog ID |
| $1504 | itemNotFound | Item not found |
| $1505 | noDlogActive | No dialog active |

## Modal Dialog Flags

| Value | Name | Description |
|-------|------|-------------|
| $0001 | dlogMoveable | Dialog can be moved |
| $0002 | dlogCloseBox | Has close box |
| $0004 | dlogForceFront | Force to front on open |

## Item Flags

| Bit | Value | Name | Description |
|-----|-------|------|-------------|
| 0 | $0001 | itemDisabled | Item is disabled |
| 1 | $0002 | itemHidden | Item is hidden |
| 7 | $0080 | itemResourceRef | Data is resource ref |

## Filter Procedure

```
FilterProc(dialogPtr, eventPtr, itemHitPtr): boolean

Input:
  dialogPtr  - Dialog window pointer
  eventPtr   - Pointer to event record
  itemHitPtr - Pointer to receive item number

Return:
  TRUE  - Event handled, return itemHit
  FALSE - Let Dialog Manager handle event

Purpose:
  - Intercept events before standard handling
  - Implement custom keyboard shortcuts
  - Handle special items
  - Return/Enter maps to default button
  - Escape/Command-. maps to cancel button
```

## Standard Filter Behavior

| Event | Default Handling |
|-------|------------------|
| Return/Enter | Click default button |
| Escape/Cmd-. | Click cancel button |
| Tab | Move to next edit field |
| Shift-Tab | Move to previous edit field |
| Update | Redraw dialog items |
| Activate | Handle focus changes |

## Resource Types

| Type | Name | Description |
|------|------|-------------|
| rControlTemplate | $8004 | Control template |
| rPicture | $8001 | Picture resource |
| rIcon | $8001 | Icon resource |
| rStringList | $8002 | String list |
| rAlertString | $8015 | Alert string |
| rWindowTemplate | $800E | Window template |

## Control Template Fields

```
Control Template:
  pCount      (2)  - Parameter count
  ID          (4)  - Control ID
  rect        (8)  - Bounding rectangle
  procRef     (4)  - DefProc reference
  flag        (2)  - Control flags
  moreFlags   (2)  - Extended flags
  refCon      (4)  - Reference constant
  (type-specific)  - Additional data
```

## Button Template Extension

```
Button Template:
  titleRef    (4)  - Title string reference
```

## EditLine Template Extension

```
EditLine Template:
  maxSize     (2)  - Maximum text length
  defaultRef  (4)  - Default text reference
```

## PopUp Template Extension

```
PopUp Template:
  titleWidth  (2)  - Title width
  menuRef     (4)  - Menu reference
  initialVal  (2)  - Initial selection
```

## ListBox Template Extension

```
ListBox Template:
  listSize    (2)  - Number of entries
  listRef     (4)  - String list reference
  drawProc    (4)  - Custom draw procedure
```

## Dialog Manager Zero Page

The Dialog Manager shares zero page with other UI managers. Key fields:

| Offset | Name | Description |
|--------|------|-------------|
| $00 | dialogPtr | Current dialog pointer |
| $04 | itemHit | Last item hit |
| $06 | filterProc | Filter procedure |
| $0A | defaultItem | Default button ID |
| $0C | cancelItem | Cancel button ID |
| $0E | editItem | Current edit item |
| $10 | work | Work area |

## Version History

| Version | Date | Changes |
|---------|------|---------|
| 1.3 | Jan 1987 | UserCtl/LineEdit defProc fixes |
| 2.0 | Apr 1987 | LongStatText2, IsDialogEvent fix |
| 2.1 | Feb 1988 | MAX build, ROM compatibility |
| 2.2 | Mar 1988 | DisableDItem/EnableDItem fixes |
| 3.3 | Current | Final version |

## References

- GSToolbox/DialogMgr/dialog.asm
- Apple IIGS Toolbox Reference Volume 2