# Dialog Manager Function Map (Tool #15)

| Property | Value |
|----------|-------|
| Component | Dialog Manager Function Map (Tool #15) |
| Tool Number | $15 (21) |
| ROM Versions | 3.3 |
| Source Files | `GSToolbox/DialogMgr/dialog.asm` |


Source: `GSToolbox/DialogMgr/dialog.asm`
Tool Number: $15 (21)
Version: 3.3

## Dialog Manager Call Table

### Initialization ($01-$08)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 1 | $0115 | DialogBootInit | Boot-time initialization |
| 2 | $0215 | DialogStartUp | Application startup |
| 3 | $0315 | DialogShutDown | Application shutdown |
| 4 | $0415 | DialogVersion | Get version number |
| 5 | $0515 | DialogReset | Reset |
| 6 | $0615 | DialogStatus | Check if active |
| 7 | $0715 | (spare) | Not implemented |
| 8 | $0815 | (spare) | Not implemented |

### Dialog Creation ($09-$0B)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 9 | $0915 | NewModalDialog | Create modal dialog |
| 10 | $0A15 | NewModelessDialog | Create modeless dialog |
| 11 | $0B15 | CloseDialog | Close and dispose dialog |

### Item Information ($0C-$0E)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 12 | $0C15 | GetDItemType | Get item type |
| 13 | $0D15 | GetDItemRect | Get item rectangle |
| 14 | $0E15 | SetDItemRect | Set item rectangle |

### Item State ($0F-$10)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 15 | $0F15 | DisableDItem | Disable dialog item |
| 16 | $1015 | EnableDItem | Enable dialog item |

### Dialog Handling ($11-$13)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 17 | $1115 | ModalDialog | Run modal event loop |
| 18 | $1215 | IsDialogEvent | Test event for dialog |
| 19 | $1315 | DialogSelect | Handle modeless event |

### Item Access ($14-$15)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 20 | $1415 | GetDItemHandle | Get item control handle |
| 21 | $1515 | SetDAFont | Set dialog font |

### Resource Creation ($16)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 22 | $1615 | GetNewDlog | Create dialog from resource |

### Alerts ($17-$18)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 23 | $1715 | Alert | Display alert from template |
| 24 | $1815 | StopAlert | Display stop alert |

### Item Values ($19-$1C)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 25 | $1915 | GetDItemValue | Get item value |
| 26 | $1A15 | SetDItemValue | Set item value |
| 27 | $1B15 | GetDItemText | Get item text |
| 28 | $1C15 | SetDItemText | Set item text |

### Default Button ($1D-$1E)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 29 | $1D15 | GetDefButton | Get default button item |
| 30 | $1E15 | SetDefButton | Set default button item |

### Text Selection ($1F)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 31 | $1F15 | SelectDItemText | Select edit item text |

### Extended Creation ($20)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 32 | $2015 | GetNewModalDialog | Create modal from resource |

### Additional Alerts ($21-$22)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 33 | $2115 | NoteAlert | Display note alert |
| 34 | $2215 | CautionAlert | Display caution alert |

### Parameter Text ($23-$24)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 35 | $2315 | ParamText | Set parameter text strings |
| 36 | $2415 | GetParamText | Get parameter text strings |

### Extended Modal ($25)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 37 | $2515 | ModalDialog2 | Extended modal event loop |

### Item Visibility ($26-$27)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 38 | $2615 | HideDItem | Hide dialog item |
| 39 | $2715 | ShowDItem | Show dialog item |

### Cancel Button ($28-$29)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 40 | $2815 | GetCancelButton | Get cancel button item |
| 41 | $2915 | SetCancelButton | Set cancel button item |

### Filter Procedure ($2A)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 42 | $2A15 | DefaultFilter | Get default filter proc |

### User Item Procs ($2B-$2C)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 43 | $2B15 | SetUserItemProcGl | Set global user item proc |
| 44 | $2C15 | GetUserItemProcGl | Get global user item proc |

### Error Sound ($2D)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 45 | $2D15 | ErrorSound | Play error sound |

### Extended Calls ($2E-$34)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 46 | $2E15 | DrawDialog | Redraw entire dialog |
| 47 | $2F15 | UpdateDialog | Update dialog items |
| 48 | $3015 | GetFirstDItem | Get first item in dialog |
| 49 | $3115 | GetNextDItem | Get next item in dialog |
| 50 | $3215 | FindDItem | Find item at point |
| 51 | $3315 | NewDItem | Add new item to dialog |
| 52 | $3415 | RemoveDItem | Remove item from dialog |

### Dialog Window ($35-$36)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 53 | $3515 | GetDItemBox | Get item bounding box |
| 54 | $3615 | SetDItemBox | Set item bounding box |

## Internal Functions

### Dialog Creation

| Label | Description |
|-------|-------------|
| CreateDialog | Core dialog creation |
| CreateItems | Create dialog items |
| InstallItems | Install items in dialog |
| DisposeItems | Dispose all items |

### Item Handling

| Label | Description |
|-------|-------------|
| DrawItem | Draw single item |
| HitTestItem | Test point against item |
| HandleItem | Handle item event |
| GetItemCtl | Get item's control handle |

### Modal Loop

| Label | Description |
|-------|-------------|
| DoModalLoop | Main modal event loop |
| ProcessEvent | Process dialog event |
| CheckDefault | Check for default button |
| CheckCancel | Check for cancel button |

### Alert Support

| Label | Description |
|-------|-------------|
| CreateAlert | Create alert dialog |
| DrawAlertIcon | Draw alert icon |
| SetAlertButtons | Configure alert buttons |

### Edit Field Support

| Label | Description |
|-------|-------------|
| HandleEditKey | Process key in edit field |
| HandleEditClick | Process click in edit field |
| TabToNextEdit | Tab to next edit field |
| TabToPrevEdit | Tab to previous edit field |

## Call Conventions

### DialogStartUp

```
Input:
  Push ZPToUse (word) - Direct page address
  Push UserID (word) - Memory manager ID
```

### NewModalDialog

```
Input:
  Push result space (4 bytes)
  Push TemplatePtr (long) - Dialog template

Output:
  Pop DialogPtr (long)
```

### NewModelessDialog

```
Input:
  Push result space (4 bytes)
  Push TemplatePtr (long) - Dialog template

Output:
  Pop DialogPtr (long)
```

### CloseDialog

```
Input:
  Push DialogPtr (long)
```

### ModalDialog

```
Input:
  Push result space (2 bytes)
  Push FilterProc (long) - Filter procedure (or 0)

Output:
  Pop ItemHit (word) - Item number clicked
```

### ModalDialog2

```
Input:
  Push result space (2 bytes)
  Push FilterProc (long) - Filter procedure
  Push DialogPtr (long) - Dialog to process

Output:
  Pop ItemHit (word)
```

### IsDialogEvent

```
Input:
  Push result space (2 bytes)
  Push EventPtr (long) - Pointer to event record

Output:
  Pop Result (word) - TRUE if dialog event
```

### DialogSelect

```
Input:
  Push result space (2 bytes)
  Push EventPtr (long) - Event record
  Push DialogPtrPtr (long) - Receives dialog pointer
  Push ItemHitPtr (long) - Receives item number

Output:
  Pop Result (word) - TRUE if handled
```

### GetDItemType

```
Input:
  Push result space (2 bytes)
  Push ItemNum (word) - Item number
  Push DialogPtr (long)

Output:
  Pop ItemType (word)
```

### GetDItemValue / SetDItemValue

```
GetDItemValue:
  Push result space (2 bytes)
  Push ItemNum (word)
  Push DialogPtr (long)
  Pop Value (word)

SetDItemValue:
  Push Value (word)
  Push ItemNum (word)
  Push DialogPtr (long)
```

### GetDItemText / SetDItemText

```
GetDItemText:
  Push StringPtr (long) - Buffer for text
  Push ItemNum (word)
  Push DialogPtr (long)

SetDItemText:
  Push StringPtr (long) - Text to set
  Push ItemNum (word)
  Push DialogPtr (long)
```

### Alert

```
Input:
  Push result space (2 bytes)
  Push TemplatePtr (long) - Alert template
  Push FilterProc (long) - Filter procedure

Output:
  Pop ItemHit (word) - Button clicked
```

### StopAlert / NoteAlert / CautionAlert

```
Input:
  Push result space (2 bytes)
  Push AlertID (word) - Alert resource ID

Output:
  Pop ItemHit (word) - Button clicked
```

### ParamText

```
Input:
  Push Param0 (long) - ^0 substitution text
  Push Param1 (long) - ^1 substitution text
  Push Param2 (long) - ^2 substitution text
  Push Param3 (long) - ^3 substitution text
```

### SelectDItemText

```
Input:
  Push ItemNum (word) - Edit item number
  Push DialogPtr (long)
```

### SetDefButton / SetCancelButton

```
Input:
  Push ItemNum (word) - Button item number
  Push DialogPtr (long)
```

### EnableDItem / DisableDItem

```
Input:
  Push ItemNum (word)
  Push DialogPtr (long)
```

### ShowDItem / HideDItem

```
Input:
  Push ItemNum (word)
  Push DialogPtr (long)
```

## Filter Procedure Interface

```
FilterProc(dialogPtr, eventPtr, itemHitPtr): boolean

Input:
  dialogPtr  (long) - Current dialog
  eventPtr   (long) - Event record pointer
  itemHitPtr (long) - Pointer to item number

Output:
  A = TRUE if event handled
  Store item number at itemHitPtr if handled
```

### Default Filter Behavior

```
Default Filter Processing:
  1. Return key → click default button
  2. Escape key → click cancel button
  3. Command-. → click cancel button
  4. Tab → advance to next edit field
  5. Shift-Tab → go to previous edit field
  6. Other → return FALSE (let DM handle)
```

## User Item Procedure Interface

```
UserItemProc(dialogPtr, itemNum):

Input:
  dialogPtr (long) - Dialog pointer
  itemNum   (word) - Item number

Purpose:
  - Draw custom item
  - Called during dialog update
```

## Notes

1. **Item numbering** starts at 1, not 0.

2. **Default button** is drawn with bold outline.

3. **Cancel button** responds to Escape and Command-.

4. **Radio buttons** must be managed by application for grouping.

5. **Parameter text** supports ^0 through ^3 substitutions.

6. **Filter procs** should return quickly to maintain responsiveness.

7. **Modeless dialogs** require IsDialogEvent/DialogSelect in event loop.

## References

- GSToolbox/DialogMgr/dialog.asm
- Apple IIGS Toolbox Reference Volume 2