# Dialog Manager Equates

| Property | Value |
|----------|-------|
| Component | Dialog Manager Equates |
| Address Range | $FC6000 - $FC7FFF |
| Size | 8,192 bytes |


ROM Banks: $FC (Tool #15)
Verified against: Apple IIGS ROM

## Tool Information

| Equate | Value | Description |
|--------|-------|-------------|
| DialogTool | $15 | Dialog Manager tool number |
| DIALOG_DISPATCH | $E11500 | Toolbox dispatch entry |

## Function Numbers

### Initialization

| Equate | Value | Function |
|--------|-------|----------|
| _DialogBootInit | $0115 | Boot initialization (ROM only) |
| _DialogStartUp | $0215 | Initialize for application |
| _DialogShutDown | $0315 | Release resources |
| _DialogVersion | $0415 | Get version |
| _DialogReset | $0515 | Reset Dialog Manager |
| _DialogStatus | $0615 | Get status |

### Dialog Creation/Destruction

| Equate | Value | Function |
|--------|-------|----------|
| _NewModalDialog | $0915 | Create modal dialog |
| _NewModelessDialog | $0A15 | Create modeless dialog |
| _GetNewDialog | $0B15 | Create from resource |
| _CloseDialog | $0C15 | Close and dispose dialog |
| _DisposeDialog | $0C15 | Alias for CloseDialog |

### Item Management

| Equate | Value | Function |
|--------|-------|----------|
| _GetDItemValue | $0D15 | Get item value |
| _SetDItemValue | $0E15 | Set item value |
| _GetDItemText | $0F15 | Get item text |
| _SetDItemText | $1015 | Set item text |
| _GetDItemRect | $2015 | Get item rectangle |
| _SetDItemRect | $2115 | Set item rectangle |
| _GetDItemType | $2215 | Get item type |
| _SetDItemType | $2315 | Set item type |
| _HideDItem | $2415 | Hide item |
| _ShowDItem | $2515 | Show item |

### Dialog Event Handling

| Equate | Value | Function |
|--------|-------|----------|
| _ModalDialog | $1115 | Run modal event loop |
| _IsDialogEvent | $1215 | Check if dialog event |
| _DialogSelect | $1315 | Handle modeless event |

### Alerts

| Equate | Value | Function |
|--------|-------|----------|
| _Alert | $1415 | Generic alert |
| _StopAlert | $1515 | Stop (error) alert |
| _NoteAlert | $1615 | Note (info) alert |
| _CautionAlert | $1715 | Caution (warning) alert |

### Additional Functions

| Equate | Value | Function |
|--------|-------|----------|
| _DrawDialog | $1815 | Redraw entire dialog |
| _UpdateDialog | $1915 | Update dialog region |
| _SelectDItemText | $1A15 | Select editText content |
| _FindDItem | $1B15 | Find item at point |
| _GetDefButton | $1C15 | Get default button |
| _SetDefButton | $1D15 | Set default button |
| _ParamText | $1E15 | Set ^0-^3 parameters |

## Dialog Record Offsets

| Equate | Offset | Size | Description |
|--------|--------|------|-------------|
| dlgWindow | $00 | 4 | Window pointer |
| dlgItems | $04 | 4 | Item list pointer |
| dlgDefItem | $08 | 2 | Default button item # |
| dlgCancelItem | $0A | 2 | Cancel button item # |
| dlgDrawProc | $0C | 4 | Custom draw procedure |
| dlgFlags | $10 | 2 | Dialog flags |
| dlgRefCon | $12 | 4 | User-defined value |
| dlgRecSize | $16 | - | Record size (22 bytes) |

## Dialog Item Offsets

| Equate | Offset | Size | Description |
|--------|--------|------|-------------|
| itmNext | $00 | 4 | Next item pointer |
| itmRect | $04 | 8 | Bounding rectangle |
| itmType | $0C | 2 | Item type code |
| itmValue | $0E | 2 | Item value |
| itmData | $10 | 4 | Type-specific data |
| itmFlags | $14 | 2 | Item flags |
| itmRecSize | $16 | - | Record size (22 bytes) |

## Item Type Codes

| Equate | Value | Description |
|--------|-------|-------------|
| userItem | $00 | Custom user item |
| buttonItem | $04 | Push button |
| checkBox | $05 | Checkbox control |
| radioButton | $06 | Radio button control |
| ctrlItem | $07 | Generic control |
| resourceCtrl | $08 | Resource-based control |
| statText | $10 | Static text label |
| editText | $11 | Editable text field |
| iconItem | $12 | Icon |
| picItem | $20 | Picture |

## Item Type Modifiers

| Equate | Value | Description |
|--------|-------|-------------|
| itemDisable | $80 | Item is disabled (OR with type) |
| disableFlag | $40 | Alternate disable flag |

## Dialog Flags

| Equate | Value | Bit | Description |
|--------|-------|-----|-------------|
| dlgModal | $0001 | 0 | Modal dialog |
| dlgVisible | $0002 | 1 | Dialog is visible |
| dlgActive | $0004 | 2 | Dialog has focus |
| dlgMovable | $0008 | 3 | Dialog can be moved |
| dlgClosable | $0010 | 4 | Has close box |

## Standard Item Numbers

| Equate | Value | Description |
|--------|-------|-------------|
| okButton | 1 | Standard OK button |
| cancelButton | 2 | Standard Cancel button |

## Alert Icon IDs

| Equate | Value | Description |
|--------|-------|-------------|
| stopIcon | 0 | Stop icon (X) |
| noteIcon | 1 | Note icon (document) |
| cautionIcon | 2 | Caution icon (triangle) |

## ParamText Placeholders

| Equate | Pattern | Description |
|--------|---------|-------------|
| param0 | "^0" | First parameter |
| param1 | "^1" | Second parameter |
| param2 | "^2" | Third parameter |
| param3 | "^3" | Fourth parameter |

## Error Codes

| Equate | Value | Description |
|--------|-------|-------------|
| dlgBadDialog | $1501 | Invalid dialog pointer |
| dlgBadItem | $1502 | Invalid item number |
| dlgNoItem | $1503 | Item not found |
| dlgNoDialog | $1504 | No dialog open |
| dlgNotStarted | $1505 | Dialog Manager not started |

## System Globals (Bank $E1)

| Equate | Address | Description |
|--------|---------|-------------|
| DLGActiveDialog | $E11A00 | Current active dialog |
| DLGParamText | $E11A04 | ParamText strings (4 pointers) |

## Resource Types

| Equate | Value | Description |
|--------|-------|-------------|
| rDLOG | $8002 | Dialog template |
| rDITL | $8003 | Dialog item list |
| rALRT | $8004 | Alert template |
