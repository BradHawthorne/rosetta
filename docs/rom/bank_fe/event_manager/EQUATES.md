# Event Manager Equates (Tool #06)

| Property | Value |
|----------|-------|
| Component | Event Manager Equates (Tool #06) |
| ROM Versions | 3.0 ($0300) |
| Source Files | `GSToolbox/EVENTS/em.asm` |
| Address Range | $FEBA00 - $FEC9FF |
| Size | 4,096 bytes |


Source: `GSToolbox/EVENTS/em.asm`
Version: 3.0 ($0300)

## Version and Constants

| Name | Value | Description |
|------|-------|-------------|
| EMVerNum | $0300 | Version 3.0 |
| EMTSNum | $06 | Tool set number |
| True | $0001 | Boolean true |
| False | $0000 | Boolean false |
| EvtSize | 16 | Size of event record in bytes |
| EvtQSize | 18 | Size of queue element (record + link) |
| DefaultQ | 20 | Default queue size (events) |
| MaxQ | 3639 | Maximum queue size |

## Event Codes

| Name | Value | Description |
|------|-------|-------------|
| NullEvent | $00 | No event |
| MouseDown | $01 | Mouse button pressed |
| MouseUp | $02 | Mouse button released |
| KeyDown | $03 | Key pressed |
| AutoKey | $05 | Key repeat (auto-repeat) |
| Update | $06 | Window needs redraw |
| Activate | $08 | Window activated/deactivated |
| Switch | $09 | Application switch event |
| DeskAccessory | $0A | Desk accessory event |

## Event Mask Bits

| Name | Value | Description |
|------|-------|-------------|
| BUpdate | $0040 | Bit 6 - Update event |
| BActivate | $0100 | Bit 8 - Activate event |
| BSwitch | $0200 | Bit 9 - Switch event |

## Event Record Structure (16 bytes)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | what | 2 | Event code (type) |
| $02 | message | 4 | Event-specific data |
| $06 | when | 4 | Tick count when event occurred |
| $0A | where | 4 | Mouse location (Y, X) |
| $0E | modifiers | 2 | Modifier key and button state |

### Field Offsets

| Name | Value | Description |
|------|-------|-------------|
| MsgOffset | $02 | Offset to Message field |
| WhenOffset | $06 | Offset to When field |
| WhereOffset | $0A | Offset to Where field |
| ModsOffset | $0E | Offset to Modifiers field |
| EvtOffset | $02 | Offset to event record from Q element start |

## Modifier Flags

| Bit | Value | Name | Description |
|-----|-------|------|-------------|
| 0 | $0001 | Command | Command (Apple) key |
| 1 | $0002 | Shift | Shift key |
| 2 | $0004 | CapsLock | Caps Lock |
| 3 | $0008 | Option | Option key |
| 4 | $0010 | Control | Control key |
| 5 | $0020 | Keypad | Keypad key |
| 6 | $0040 | Btn1bit | Button 1 up |
| 7 | $0080 | Btn0bit | Button 0 up |
| 11 | $0800 | RepeatBit | Auto-repeat flag |
| 13 | $2000 | MovedBit | Mouse moved since interrupt |

### Button Status Bits

| Name | Value | Description |
|------|-------|-------------|
| Btn0bit | $0080 | Button 0 up flag |
| Btn1bit | $0040 | Button 1 up flag |
| BtnIntBit | $0004 | Button interrupt bit |
| MoveIntBit | $0002 | Movement interrupt bit |

## Journal Codes

| Name | Value | Description |
|------|-------|-------------|
| JcTickCount | $00 | Journal TickCount |
| JcGetMouse | $01 | Journal GetMouse |
| JcButton | $02 | Journal Button |
| JcEvent | $04 | Journal Event |

## Error Codes ($06xx)

| Name | Value | Description |
|------|-------|-------------|
| InitErr | $0601 | Duplicate init call |
| ResetErr | $0602 | Cannot reset Event Manager |
| ActiveErr | $0603 | Event Manager not active |
| CodeErr | $0604 | Illegal event code |
| BtnErr | $0605 | Illegal button number |
| SizeErr | $0606 | Queue size too large |
| MemErr | $0607 | Not enough memory for queue |
| QError | $0681 | Fatal - queue corrupted |
| HError | $0682 | Fatal - handle corrupted |

## Hardware Equates

| Address | Name | Description |
|---------|------|-------------|
| $7F8 | MouseMode | Mouse mode byte |
| $C000 | KeyLatch | Keyboard keypress latch |
| $C010 | KbdStrobe | Keyboard strobe (clear latch) |
| $C025 | ModLatch | Keyboard modifiers latch |
| $C02D | CardType | Bit 4 = internal/external card |

## Battery RAM Parameters

| Address | Name | Description |
|---------|------|-------------|
| $2B | KeyBufParam | Keyboard buffering parameter |
| $2E | ClickParam | Double-click time parameter |
| $2F | FlashParam | Cursor flash rate parameter |
| $5A | kTransBParamLoc | Key translation table parameter |

## Zero Page Layout (EMZBase = 0)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | TempEvent | 16 | Temporary event record |
| $10 | UserEvtPtr | 4 | User's event record pointer |
| $14 | JResultPtr | 4 | Journal result pointer |
| $18 | SaveLink | 2 | Saved queue link |
| $1A | TempLink | 2 | Temporary link |
| $1C | TempPtr | 4 | Temporary pointer |
| $20 | TempBits | 2 | Temporary bits |
| $22 | SysEventMask | 2 | System event mask |
| $24 | QHandle | 4 | Event queue handle |
| $28 | QPtr | 4 | Event queue pointer |
| $2C | QSize | 2 | Max number of events in queue |
| $2E | QHead | 2 | Link to first queue element |
| $30 | QTail | 2 | Link to last queue element |
| $32 | CheckButton | 2 | Button check flag |
| $34 | WhichButton | 2 | Which button to check |
| $36 | GotSwitchCall | 2 | 1 if switch event pending |
| $38 | WindowMgr | 2 | 1 if Window Manager initialized |
| $3A | RemoveEvent | 2 | Flag used by GetNextEvent |
| $3C | OSRemoveEvent | 2 | Flag used by GetOSEvent |
| $3E | GotMouse | 2 | 1 if mouse present |
| $40 | ExtMouse | 2 | 1 if external mouse |
| $42 | MouseAdrs | 4 | Original mouse vector |
| $46 | KBAdrs | 4 | Original keyboard vector |
| $4A | DAAdrs | 4 | Original desk accessory vector |
| $4E | FBAdrs | 4 | Original flush buffer vector |
| $52 | VBLAdrs | 4 | Original VBL vector |
| $56 | KBufOn | 2 | Keyboard buffering on at init |
| $58 | KBOn | 2 | Keyboard interrupts on at init |
| $5A | VBLOn | 2 | VBL interrupts on at init |
| $5C | SaveMode | 2 | Original mouse mode |
| $5E | SaveP | 2 | Original processor status |
| $60 | ProgID | 2 | Program ID for memory manager |
| $62 | FromGNE | 2 | Called from GetNextEvent flag |
| $64 | AutoKeyLimit | 2 | Auto key event limit |
| $66 | ktransRef | 4 | Key translation table handle |
| $6A | kTransFlag | 2 | Dead key flag |
| $6C | kTransTemp | 2 | Key translation temp |

## Window Manager Zero Page (WMZBase = $80)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $80 | FlgActive | 2 | Activate flag |
| $82 | FlgDeActive | 2 | Deactivate flag |
| $84 | CurActive | 4 | Current active window |
| $88 | CurDeActive | 4 | Deactivated window |
| $8C | CurDeKind | 2 | Deactivated window kind |

| Name | Value | Description |
|------|-------|-------------|
| KindOffset | $04 | Offset to WindowKind field in window |

## Timing Tables

### Double-Click Table

| Index | Value | Description |
|-------|-------|-------------|
| 0 | 50 | Slowest double-click |
| 1 | 40 | |
| 2 | 30 | Default |
| 3 | 20 | |
| 4 | 10 | Fastest double-click |

### Flash Rate Table

| Index | Value | Description |
|-------|-------|-------------|
| 0 | 0 | No flash |
| 1 | 60 | 1 second |
| 2 | 30 | 0.5 seconds |
| 3 | 15 | 0.25 seconds |
| 4 | 10 | Fastest flash |

## Key Translation Table Structure

```
kTransData Structure:
  Sub_Array: Packed array[0..255] of char
    - Index by keycode
    - Value = new keycode or $FF for dead key

  Dead_KeyArray: Packed array[0..xx] of DeadKeyStruct
    - Must end in NIL word ($0000)

  ModTables: Packed array[0..xx,0..yy] of ModifierWord
    - Must end in NIL word ($0000)

DeadKeyStructure:
  Byte: keycode from Sub_Array
  Byte: Offset/2 from end of Sub_Array to ModTable

ModifierWord:
  Byte: keycode from Sub_Array
  Byte: keycode for this dead key combo
```

## Heartbeat Task Structure

| Name | Value | Description |
|------|-------|-------------|
| TaskSig | $A55A | Signature word for heartbeat task |

## Interrupt Vector Numbers

| Number | Description |
|--------|-------------|
| $0C | VBL interrupt |
| $0D | Mouse interrupt |
| $0F | Keyboard interrupt |
| $12 | Desk accessory interrupt |
| $13 | Flush buffer interrupt |

## Global Data Addresses

| Address | Name | Description |
|---------|------|-------------|
| TickCnt | System tick counter (1/60 sec) |
| JournalFlag | Journaling active flag |
| JournalPtr | Pointer to journaling code |
| EMXPos | Current mouse X position |
| EMYPos | Current mouse Y position |
| EMBStat | Mouse button status |
| EvMgrData | Permanent Event Manager data area |
| TaskHead | Heartbeat task header |
| MouseSlot | Mouse slot number |
| MseMode | Mouse mode |

## References

- GSToolbox/EVENTS/em.asm
- Apple IIGS Toolbox Reference Volume 1