# Dialog Manager Function Address Map

| Property | Value |
|----------|-------|
| Component | Dialog Manager Function Address Map |
| Tool Number | $15 |
| Address Range | $FC6000 - $FC7FFF |
| Size | 8,192 bytes |


ROM: Apple IIGS ROM
Tool Number: $15

## Dispatch Entry

| Address | Label | Description |
|---------|-------|-------------|
| $E11500 | DIALOG_DISPATCH | Dialog Manager toolbox dispatch |

## Boot/Startup Functions ($FC7000-$FC71FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC7000 | DialogBootInit | $0115 | Cold boot initialization |
| $FC7040 | DialogStartUp | $0215 | Initialize for application |
| $FC7080 | AllocDlgGlobals | - | Allocate global workspace |
| $FC70C0 | DialogShutDown | $0315 | Release resources |
| $FC7100 | DialogVersion | $0415 | Return version |
| $FC7140 | DialogReset | $0515 | Reset Dialog Manager |
| $FC7180 | DialogStatus | $0615 | Return status |

## Dialog Creation ($FC7200-$FC75FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC7200 | NewModalDialog | $0915 | Create modal dialog |
| $FC7240 | AllocDialogRec | - | Allocate dialog record |
| $FC7280 | CreateDialogWindow | - | Create underlying window |
| $FC72C0 | InitItemList | - | Initialize item list |
| $FC7300 | NewModelessDialog | $0A15 | Create modeless dialog |
| $FC7340 | GetNewDialog | $0B15 | Create from resource |
| $FC7380 | LoadDLOG | - | Load DLOG resource |
| $FC73C0 | LoadDITL | - | Load DITL resource |
| $FC7400 | ParseItemList | - | Parse item list data |
| $FC7440 | CreateItems | - | Create items from list |
| $FC7480 | CloseDialog | $0C15 | Close dialog |
| $FC74C0 | DisposeItems | - | Dispose all items |
| $FC7500 | DisposeDialogRec | - | Free dialog record |

## Item Management ($FC7600-$FC79FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC7600 | GetDItemValue | $0D15 | Get item value |
| $FC7640 | FindItemByNum | - | Find item in list |
| $FC7680 | SetDItemValue | $0E15 | Set item value |
| $FC76C0 | GetDItemText | $0F15 | Get item text |
| $FC7700 | GetEditText | - | Get from LineEdit field |
| $FC7740 | GetStaticText | - | Get static text |
| $FC7780 | SetDItemText | $1015 | Set item text |
| $FC77C0 | SetEditText | - | Set LineEdit field |
| $FC7800 | SetStaticText | - | Set static text |
| $FC7840 | GetDItemRect | $2015 | Get item rectangle |
| $FC7880 | SetDItemRect | $2115 | Set item rectangle |
| $FC78C0 | GetDItemType | $2215 | Get item type |
| $FC7900 | SetDItemType | $2315 | Set item type |
| $FC7940 | HideDItem | $2415 | Hide item |
| $FC7980 | ShowDItem | $2515 | Show item |
| $FC79C0 | SelectDItemText | $1A15 | Select editText |

## Modal Dialog Loop ($FC7A00-$FC7DFF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC7A00 | ModalDialog | $1115 | Run modal event loop |
| $FC7A40 | ModalEventLoop | - | Main modal loop |
| $FC7A80 | GetModalEvent | - | Get next event |
| $FC7AC0 | HandleModalEvent | - | Dispatch modal event |
| $FC7B00 | HandleModalKey | - | Process key in modal |
| $FC7B40 | HandleDefaultKey | - | Return = default button |
| $FC7B80 | HandleCancelKey | - | Esc/Cmd+. = cancel |
| $FC7BC0 | HandleModalClick | - | Process click in modal |
| $FC7C00 | TrackModalItem | - | Track mouse in item |
| $FC7C40 | IsDialogEvent | $1215 | Check if dialog event |
| $FC7C80 | CheckDialogEvent | - | Match event to dialog |
| $FC7CC0 | DialogSelect | $1315 | Handle modeless event |
| $FC7D00 | FindDItem | $1B15 | Find item at point |
| $FC7D40 | PointInItem | - | Point-in-rect test |

## Alerts ($FC7E00-$FC81FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC7E00 | Alert | $1415 | Generic alert |
| $FC7E40 | LoadALRT | - | Load ALRT resource |
| $FC7E80 | CreateAlertDialog | - | Create alert dialog |
| $FC7EC0 | DrawAlertIcon | - | Draw alert icon |
| $FC7F00 | StopAlert | $1515 | Stop (error) alert |
| $FC7F40 | NoteAlert | $1615 | Note (info) alert |
| $FC7F80 | CautionAlert | $1715 | Caution (warning) alert |
| $FC7FC0 | DoAlert | - | Common alert handler |
| $FC8000 | AlertSound | - | Play alert beep |

## Dialog Drawing ($FC8200-$FC85FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC8200 | DrawDialog | $1815 | Redraw entire dialog |
| $FC8240 | DrawAllItems | - | Draw all dialog items |
| $FC8280 | DrawItem | - | Draw single item |
| $FC82C0 | DrawButtonItem | - | Draw button |
| $FC8300 | DrawCheckBox | - | Draw checkbox |
| $FC8340 | DrawRadioButton | - | Draw radio button |
| $FC8380 | DrawStatText | - | Draw static text |
| $FC83C0 | DrawEditText | - | Draw edit field |
| $FC8400 | DrawIconItem | - | Draw icon |
| $FC8440 | DrawPicItem | - | Draw picture |
| $FC8480 | DrawUserItem | - | Call user draw proc |
| $FC84C0 | DrawDefaultRing | - | Draw default button ring |
| $FC8500 | UpdateDialog | $1915 | Update dialog region |
| $FC8540 | InvalDItem | - | Invalidate item rect |

## Button Management ($FC8600-$FC87FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC8600 | GetDefButton | $1C15 | Get default button |
| $FC8640 | SetDefButton | $1D15 | Set default button |
| $FC8680 | UpdateDefRing | - | Update default ring |
| $FC86C0 | FlashButton | - | Flash button visual |

## ParamText ($FC8800-$FC8FFF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC8800 | ParamText | $1E15 | Set ^0-^3 parameters |
| $FC8840 | StoreParamText | - | Store parameter strings |
| $FC8880 | SubstituteParams | - | Replace ^n in text |
| $FC88C0 | FindParam | - | Find ^n marker |
| $FC8900 | InsertParam | - | Insert parameter text |

## Default Button Ring

The default button (usually OK) gets a special outline:

```asm
; DrawDefaultRing: Draw rounded rect around default button
; Input: Item rectangle in ItemRect
DrawDefaultRing PROC
                ; Inset rect by -4 pixels
                LDA ItemRect
                SEC
                SBC #4
                STA RingRect
                ; ... repeat for other sides ...

                ; Set pen to 3 pixels
                PushWord #3
                PushWord #3
                _SetPenSize

                ; Draw rounded rect
                PushLong #RingRect
                PushWord #16        ; Corner radius
                PushWord #16
                _FrameRRect

                ; Restore pen
                PushWord #1
                PushWord #1
                _SetPenSize
                RTS
                ENDP
```

## Calling Convention

Standard toolbox calling convention:

**Example - Create and run modal dialog:**
```asm
        PushLong #DialogRect
        PushWord #TRUE          ; Visible
        PushLong #0             ; RefCon
        PushLong #0             ; Space for result
        LDX #$0915              ; _NewModalDialog
        JSL $E10000
        PullLong DialogPtr

        ; Run modal loop
        PushLong #0             ; No filter
        PushWord #0             ; Space for item
        LDX #$1115              ; _ModalDialog
        JSL $E10000
        PullWord ItemHit

        ; Close dialog
        PushLong DialogPtr
        LDX #$0C15              ; _CloseDialog
        JSL $E10000
```
