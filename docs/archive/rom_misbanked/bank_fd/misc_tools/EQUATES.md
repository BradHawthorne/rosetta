# Misc Tools Equates (Tool #03)

| Property | Value |
|----------|-------|
| Component | Misc Tools Equates (Tool #03) |
| Tool Number | $03 |
| Address Range | $FDC000 - $FDC7FF |
| Size | 2,048 bytes |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/MISC.TOOLS/` |


Source: `GSToolbox/MISC.TOOLS/`
Version: 3.0
Tool Number: $03

## Constants

| Name | Value | Description |
|------|-------|-------------|
| MTToolNum | $03 | Tool set number |
| QueueSignature | $A55A | Valid queue record signature |
| vblDisable | $0003 | VBL interrupt reference |

## Queue Header Structure

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | HeaderLink | 4 | Pointer to next record |
| $04 | HeaderReserved | 2 | Reserved |
| $06 | HeaderSignature | 2 | Signature ($A55A) |
| $08 | HeaderRoutine | 4 | Routine address |

```
Queue Header Layout:
  ┌────────────────────────────────────────┐
  │ HeaderLink      │ 4 bytes │ Next ptr   │
  ├────────────────────────────────────────┤
  │ HeaderReserved  │ 2 bytes │ Reserved   │
  ├────────────────────────────────────────┤
  │ HeaderSignature │ 2 bytes │ $A55A      │
  ├────────────────────────────────────────┤
  │ HeaderRoutine   │ 4 bytes │ Callback   │
  └────────────────────────────────────────┘
```

## Heartbeat Task Record

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | hbLink | 4 | Next task pointer |
| $04 | hbReserved | 2 | Reserved |
| $06 | hbSignature | 2 | Signature ($A55A) |
| $08 | hbRoutine | 4 | Task routine address |
| $0C | hbCount | 2 | Tick countdown |
| $0E | hbReload | 2 | Reload value |

## Interrupt Sources

| Value | Name | Description |
|-------|------|-------------|
| $0001 | scanIntRef | Scan line interrupt |
| $0002 | soundIntRef | Sound interrupt |
| $0003 | vblIntRef | Vertical blank interrupt |
| $0004 | mouseIntRef | Mouse interrupt |
| $0005 | quarterSecRef | Quarter-second interrupt |

## Error Codes ($03xx)

| Value | Name | Description |
|-------|------|-------------|
| $0301 | mtBadInputErr | Bad input parameter |
| $0302 | mtNoDevParamErr | No device for parameter |
| $0303 | mtTaskInstlErr | Task already in queue |
| $0304 | mtNoSigTaskErr | No signature in task header |
| $0305 | mtQueueDmgdErr | Damaged queue (fatal) |
| $0306 | mtTaskNtFdErr | Task not found in queue |
| $0307 | mtFirmTaskErr | Firmware task unsuccessful |
| $0308 | mtHBQueueBadErr | Damaged heartbeat queue (fatal) |
| $0309 | mtUnCnctdDevErr | Dispatch to unconnected device |
| $030B | mtIdTagNtAvlErr | No ID tag available |

## Queue Operation Errors

| Value | Name | Description |
|-------|------|-------------|
| $0380 | mtRecordNotFound | Record not in queue |
| $0381 | mtBadSignature | Invalid queue signature |
| $0382 | mtAlreadyInQueue | Record already queued |

## GetAddr Selectors

| Value | Name | Description |
|-------|------|-------------|
| $0000 | getTickCount | System tick count address |
| $0001 | getMouseMode | Mouse mode address |
| $0002 | getShiftFlag | Shift flag address |
| $0003 | getBusyFlag | Busy flag address |
| $0004 | getIntStat | Interrupt status address |

## System Addresses

| Address | Name | Description |
|---------|------|-------------|
| $E10000 | ToolDispatch | Tool dispatch entry |
| $E10064 | IncBusyFlg | Increment busy flag |
| $E10068 | DecBusyFlg | Decrement busy flag |
| $E100E4 | TickCount | System tick count |

## Firmware Call Numbers

| Value | Name | Description |
|-------|------|-------------|
| $00 | fwReset | Reset firmware |
| $01 | fwReadTime | Read clock |
| $02 | fwWriteTime | Write clock |
| $03 | fwReadBRAM | Read battery RAM |
| $04 | fwWriteBRAM | Write battery RAM |

## References

- GSToolbox/MISC.TOOLS/
- Apple IIGS Toolbox Reference Volume 1