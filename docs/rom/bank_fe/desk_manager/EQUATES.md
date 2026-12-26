# Desk Manager Equates (Tool #05)

| Property | Value |
|----------|-------|
| Component | Desk Manager Equates (Tool #05) |
| Tool Number | $05 |
| Address Range | $FEAA00 - $FEB9FF |
| Size | 4,096 bytes |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/Desk/` |


Source: `GSToolbox/Desk/`
Version: 3.0
Tool Number: $05

## Constants

| Name | Value | Description |
|------|-------|-------------|
| DeskToolNum | $05 | Tool set number |
| DeskVersion | $0300 | Version 3.0 |
| NDARecSize | $24 | NDA record size |
| RunQItemSize | $0C | Run queue item size |

## NDA Record Structure

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | o_NDAStatus | 2 | NDA status flags |
| $02 | o_Open | 4 | Open routine address |
| $06 | o_Close | 4 | Close routine address |
| $0A | o_Action | 4 | Action routine address |
| $0E | o_Init | 4 | Init routine address |
| $12 | o_Period | 2 | Service period (ticks) |
| $14 | o_EventMask | 2 | Event mask |
| $16 | o_LastServiced | 4 | Last service time |
| $1A | o_WindowPtr | 4 | NDA window pointer |
| $1E | o_Handle | 4 | NDA handle |
| $22 | o_UserID | 2 | User ID |

## NDA Action Codes

| Value | Name | Description |
|-------|------|-------------|
| 1 | DAEventCode | Handle event |
| 2 | DARunCode | Periodic run |
| 3 | DACursorCode | Adjust cursor |
| 4 | DAMenuCode | Menu selected |
| 5 | DAUndoCode | Undo |
| 6 | DACutCode | Cut |
| 7 | DACopyCode | Copy |
| 8 | DAPasteCode | Paste |
| 9 | DAClearCode | Clear |
| 10 | sysClickAction | System click (6.0) |
| 11 | optionalCloseAction | Optional close (6.0) |
| 12 | reOpenAction | Reopen (6.0.1) |

## NDA Status Flags

| Bit | Value | Name | Description |
|-----|-------|------|-------------|
| 15 | $8000 | ndaActive | NDA is active |
| 14 | $4000 | ndaSystem | System NDA |
| 0 | $0001 | ndaOpen | Window is open |

## Run Queue Item Record

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | o_NextItemPtr | 4 | Next item in queue |
| $04 | o_RunPeriod | 2 | Run period (ticks) |
| $06 | o_Signature | 2 | Signature ($A55A) |
| $08 | o_RunService | 4 | Last service time |
| $0C | o_RunEntry | - | Code starts here |

## Run Queue Signature

| Value | Description |
|-------|-------------|
| $A55A | Valid run queue item |

## Desk Manager Globals Structure

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | o_NumEntries | 2 | Number of NDAs installed |
| $02 | o_ActiveFlag | 2 | DeskStartUp called flag |
| $04 | o_NotAgain | 2 | CDA menu active flag |
| $06 | o_TickAddress | 4 | Tick count location |
| $0A | o_TaskQueueHeader | 4 | First task in queue |

## Bank E0 Storage ($E01D00-$E01DFF)

| Address | Name | Size | Description |
|---------|------|------|-------------|
| $E01D00 | bregsave | 2 | B register save |
| $E01D02 | intstatus | 1 | Interrupt status |
| $E01D03 | svstatereg | 1 | State register save |
| $E01D04 | col80sv | 20 | 80-column save |
| $E01D18 | newvidsv | - | New video save |
| $E01D67 | numints | 1 | Number of interrupts |
| $E01D68 | mmode | 1 | Mouse mode |
| $E01D7C | numdas | 2 | Number of DAs |
| $E01D84 | cdatabhndl | 4 | CDA table handle |
| $E01D9C | stacksv | 4 | Stack save |

## CDA Menu Constants

| Name | Value | Description |
|------|-------|-------------|
| WindowWidth | 39 | Menu width (chars) |
| LeftBorder40 | 3 | Left border (40 col) |
| LeftBorder80 | 23 | Left border (80 col) |
| Top | 4 | First DA line |
| NumLines | 14 | Max visible DAs |

## Special Characters

| Value | Name | Description |
|-------|------|-------------|
| $1B | MouseOn | Mouse text on |
| $18 | MouseOff | Mouse text off |

## Event Modifier Flags

| Bit | Value | Name | Description |
|-----|-------|------|-------------|
| 0 | $0001 | m_ActiveFlag | Window is active |
| 1 | $0002 | m_ChangeFlag | State changed |
| 6 | $0040 | m_Btn1State | Button 1 state |
| 7 | $0080 | m_Btn0State | Button 0 state |
| 8 | $0100 | m_AppleKey | Apple key |
| 9 | $0200 | m_ShiftKey | Shift key |
| 10 | $0400 | m_CapsLock | Caps lock |
| 11 | $0800 | m_OptionKey | Option key |
| 12 | $1000 | m_ControlKey | Control key |
| 13 | $2000 | m_KeyPad | Keypad key |

## CDA Header Format

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | cdaNext | 4 | Next CDA pointer |
| $04 | cdaName | 34 | CDA name (Pascal string) |
| $26 | cdaOpen | 4 | Open routine |
| $2A | cdaClose | 4 | Close routine |

## NDA Header Format

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | ndaOpen | 4 | Open routine |
| $04 | ndaClose | 4 | Close routine |
| $08 | ndaAction | 4 | Action routine |
| $0C | ndaInit | 4 | Init routine |
| $10 | ndaPeriod | 2 | Run period |
| $12 | ndaEventMask | 2 | Event mask |
| $14 | ndaMenuLine | n | Menu item (Pascal string) |

## Global Selectors

| Value | Name | Description |
|-------|------|-------------|
| 0 | gNumNDAs | Number of NDAs |
| 1 | gActiveFlag | Active flag |
| 2 | gNotAgain | Not again flag |

## Error Codes ($05xx)

| Value | Name | Description |
|-------|------|-------------|
| $0510 | DANotFound | DA not found |
| $0511 | NotSysWindow | Not a system window |
| $0512 | BadNDA | Invalid NDA |
| $0520 | deskBadSelector | Bad selector |

## System Addresses

| Address | Name | Description |
|---------|------|-------------|
| $E10064 | IncBusyFlg | Increment busy flag |
| $E10068 | DecBusyFlg | Decrement busy flag |

## References

- GSToolbox/Desk/
- Apple IIGS Toolbox Reference Volume 1