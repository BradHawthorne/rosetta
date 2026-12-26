# Text Tools Equates (Tool #12/$0C)

| Property | Value |
|----------|-------|
| Component | Text Tools Equates (Tool #12/$0C) |
| Tool Number | $0C (12) |
| Address Range | $FEA200 - $FEA9FF |
| Size | 2,048 bytes |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/TEXT.TOOLS/` |


Source: `GSToolbox/TEXT.TOOLS/`
Version: 3.0
Tool Number: $0C (12)

## Constants

| Name | Value | Description |
|------|-------|-------------|
| TTToolNum | $0C | Tool set number (12) |
| TTVersion | $0300 | Version 3.0 |

## Device Types

| Value | Name | Description |
|-------|------|-------------|
| 0 | ttBasicDevice | BASIC device (slot-based) |
| 1 | ttPascalDevice | Pascal device (slot-based) |
| 2 | ttRamDevice | RAM-based driver |

## Device Numbers

| Value | Name | Description |
|-------|------|-------------|
| 0 | ttInputDevice | Input device |
| 1 | ttOutputDevice | Output device |
| 2 | ttErrorDevice | Error device |

## Bank E1 Variables ($E115AA+)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | ANDin | 1 | AND mask for input |
| $01 | ORin | 1 | OR mask for input |
| $02 | ANDout | 1 | AND mask for output |
| $03 | ORout | 1 | OR mask for output |
| $04 | ANDerr | 1 | AND mask for error |
| $05 | ORerr | 1 | OR mask for error |
| $06 | DevType | 3 | Device types (in/out/err) |
| $09 | InDevPtr | 4 | Input device pointer |
| $0D | OutDevPt | 4 | Output device pointer |
| $11 | ErrDevPt | 4 | Error device pointer |
| $15 | ErrHook | 4 | Error output hook |

## Default Mask Values

| Name | Value | Description |
|------|-------|-------------|
| DefaultAND | $FF | Keep all bits |
| DefaultOR | $80 | Set high bit |

## System Hooks (Zero Page)

| Address | Name | Description |
|---------|------|-------------|
| $36 | CSW | Character output hook |
| $38 | KSW | Keyboard input hook |

## BASIC Device Entry Points

| Address | Name | Description |
|---------|------|-------------|
| $C000+n | SlotInit | Slot n initialization |
| $FD0C | RDKEY | Read key (Monitor) |
| $FDED | COUT | Character output (Monitor) |

## Pascal Device Offsets

| Offset | Name | Description |
|--------|------|-------------|
| $Cn0D | pdInit | Initialization |
| $Cn0E | pdRead | Read character |
| $Cn0F | pdWrite | Write character |
| $Cn10 | pdStatus | Get status |
| $Cn11 | pdOption | Option flag |
| $Cn12 | pdControl | Control |

## Pascal Device Signature

| Offset | Value | Description |
|--------|-------|-------------|
| $Cn05 | $18 | Pascal signature byte 1 |
| $Cn07 | $38 | Pascal signature byte 2 |

## Device Dispatcher Control Byte (DDCB)

| Bits | Name | Description |
|------|------|-------------|
| 0-2 | CallType | Operation type |
| 3-5 | DriverType | BASIC/Pascal |
| 7 | SubType | Standard/Error |

### Call Types

| Value | Name | Description |
|-------|------|-------------|
| 0 | ddInit | Initialization |
| 1 | ddRead | Read operation |
| 2 | ddWrite | Write operation |
| 3 | ddStatus | Status query |
| 4 | ddControl | Control operation |

## Slot Arbiter

| Address | Name | Description |
|---------|------|-------------|
| $E10208 | SlotArbiter | Slot mapping control |

```
Slot Mapping:
  Slots 1-7  = Internal ($01-$07)
  Slots 9-15 = External ($09-$0F)
  External = Internal + 8
```

## Error Codes ($0Cxx)

| Value | Name | Description |
|-------|------|-------------|
| $0C01 | ttIllegalDeviceError | Invalid device number |

## References

- GSToolbox/TEXT.TOOLS/
- Apple IIGS Toolbox Reference Volume 2