# ADB Manager Equates (Tool #09)

| Property | Value |
|----------|-------|
| Component | ADB Manager Equates (Tool #09) |
| Tool Number | $09 |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/ADB/adb.asm` |


Source: `GSToolbox/ADB/adb.asm`
Version: 3.0
Tool Number: $09

## Constants

| Name | Value | Description |
|------|-------|-------------|
| ADBToolNum | $09 | ADB Tool number |
| ADBVersion | $0300 | Version 3.0 |

## ADB Hardware Registers

| Address | Name | Description |
|---------|------|-------------|
| $C026 | ADBCmd | ADB command/status register |
| $C027 | ADBData | ADB data register |

## ADB Status Bits

| Value | Name | Description |
|-------|------|-------------|
| $01 | CMDFULL | Command register full |
| $20 | DATAFULL | Data register full |
| $80 | STATUSBIT | Status/interrupt pending |

## ADB Device Addresses

| Address | Device |
|---------|--------|
| $0 | Host (reserved) |
| $1 | Keyboard (primary) |
| $2 | Mouse/Trackball |
| $3 | Keyboard (secondary) |
| $4-$7 | Additional devices |
| $8-$F | Relocatable devices |

## ADB Command Format

```
Command Byte:
  Bits 7-4 = Device address (0-15)
  Bits 3-2 = Command type
  Bits 1-0 = Register number (0-3)

Command Types:
  00 = Send Reset
  01 = Flush
  10 = Listen (write to device)
  11 = Talk (read from device)
```

## ADB Commands

| Code | Command | Description |
|------|---------|-------------|
| $00 | Reset | Reset device |
| $01 | Flush | Flush device |
| $02 | Listen Reg 0 | Write to register 0 |
| $03 | Listen Reg 1 | Write to register 1 |
| $0C | Talk Reg 0 | Read register 0 |
| $0D | Talk Reg 1 | Read register 1 |
| $0E | Talk Reg 2 | Read register 2 |
| $0F | Talk Reg 3 | Read register 3 |

## SRQ Table

| Address | Name | Description |
|---------|------|-------------|
| $E1154A | SRQTable | Service request flags per device |

## Keyboard Key Codes

| Value | Key |
|-------|-----|
| $24 | Return |
| $30 | Tab |
| $31 | Space |
| $33 | Delete |
| $35 | Escape |
| $37 | Command |
| $38 | Shift |
| $39 | Caps Lock |
| $3A | Option |
| $3B | Control |

### Key Code Format

```
Key Code Byte:
  Bit 7 = Up/Down (1=key up, 0=key down)
  Bits 6-0 = Key code
```

## Modifier Flags

| Bit | Value | Name | Description |
|-----|-------|------|-------------|
| 0 | $01 | modCaps | Caps Lock |
| 1 | $02 | modControl | Control key |
| 2 | $04 | modOption | Option key (Open Apple) |
| 3 | $08 | modCommand | Command key (Closed Apple) |
| 4 | $10 | modShift | Shift key |
| 5 | $20 | modKeypad | Keypad key |
| 6 | $40 | modAlpha | Alpha Lock |
| 7 | $80 | modReset | Reset |

## Mouse Data Format

```
Mouse Register 0:
  Byte 0: Button state + Y delta high
  Byte 1: X delta low
  Byte 2: Y delta low

Button State (bits 7-6 of byte 0):
  Bit 7: Button down (0=down, 1=up)
  Bit 6: Second button (if present)
```

## ADB Variables

| Address | Name | Description |
|---------|------|-------------|
| $E1xxxx | SRQTable | Service request flags |
| $E1xxxx | KbdAddr | Current keyboard address |
| $E1xxxx | MouseAddr | Current mouse address |
| $E1xxxx | KbdModifiers | Modifier key state |
| $E1xxxx | MouseButton | Mouse button state |

## Error Codes ($09xx)

| Value | Name | Description |
|-------|------|-------------|
| $0901 | adbNotStarted | ADB not initialized |
| $0902 | adbBusy | ADB busy |
| $0903 | adbBadAddr | Invalid device address |
| $0904 | adbCantSync | Sync receive failed |
| $0905 | adbTimeOut | Device timeout |

## SKI Protocol Status

| Value | Meaning |
|-------|---------|
| $00 | Success |
| $01 | Timeout |
| $02 | SRQ asserted |
| $03 | No response |

## References

- GSToolbox/ADB/adb.asm
- Apple IIGS Hardware Reference
- Apple Desktop Bus Specification