# ADB Manager Equates

| Property | Value |
|----------|-------|
| Component | ADB Manager Equates |
| Address Range | $FCC000 - $FCCFFF |
| Size | 4,096 bytes |


ROM Banks: $FC (Tool #09)
Verified against: Apple IIGS ROM

## Tool Information

| Equate | Value | Description |
|--------|-------|-------------|
| ADBTool | $09 | ADB Manager tool number |
| ADB_DISPATCH | $E10900 | Toolbox dispatch entry |

## Function Numbers

| Equate | Value | Function |
|--------|-------|----------|
| _ADBBootInit | $0109 | Boot initialization (ROM only) |
| _ADBStartUp | $0209 | Initialize for application |
| _ADBShutDown | $0309 | Release resources |
| _ADBVersion | $0409 | Get version |
| _ADBReset | $0509 | Reset ADB Manager |
| _ADBStatus | $0609 | Get status |
| _SendInfo | $0909 | Send data to device |
| _GetInfo | $0A09 | Get data from device |
| _ReadKeyMicroData | $0B09 | Read keyboard micro data |
| _ReadKeyMicroMem | $0C09 | Read keyboard micro memory |
| _GetMouseData | $0D09 | Get mouse position/buttons |
| _SetADBVector | $0E09 | Install SRQ handler |
| _ClearADBVector | $0F09 | Remove SRQ handler |
| _SyncADBReceive | $1009 | Synchronous receive |
| _AsyncADBReceive | $1109 | Asynchronous receive |
| _GetADBInfo | $1209 | Get device info |
| _SetADBInfo | $1309 | Set device info |

## ADB I/O Registers

| Equate | Address | Description |
|--------|---------|-------------|
| KBD_DATA | $C000 | Keyboard data register |
| KBD_STROBE | $C010 | Keyboard strobe (write to clear) |
| MOUSE_X | $C024 | Mouse X delta |
| MOUSE_Y | $C025 | Mouse Y delta |
| ADB_DATA | $C026 | ADB data register |
| ADB_STATUS | $C027 | ADB status/command |

## ADB Status Register Bits ($C027)

| Equate | Value | Bit | Description |
|--------|-------|-----|-------------|
| ADB_DATA_FULL | $80 | 7 | Data available |
| ADB_MOUSE_IRQ | $40 | 6 | Mouse SRQ pending |
| ADB_CMD_BUSY | $20 | 5 | Command in progress |
| ADB_KEY_IRQ | $10 | 4 | Keyboard SRQ pending |
| ADB_CMD_MASK | $0F | 3-0 | Command result code |

## ADB Command Codes

| Equate | Value | Description |
|--------|-------|-------------|
| ADB_CMD_RESET | $00 | Send Reset |
| ADB_CMD_FLUSH | $01 | Flush device |
| ADB_CMD_LISTEN0 | $08 | Listen Register 0 |
| ADB_CMD_LISTEN1 | $09 | Listen Register 1 |
| ADB_CMD_LISTEN2 | $0A | Listen Register 2 |
| ADB_CMD_LISTEN3 | $0B | Listen Register 3 |
| ADB_CMD_TALK0 | $0C | Talk Register 0 |
| ADB_CMD_TALK1 | $0D | Talk Register 1 |
| ADB_CMD_TALK2 | $0E | Talk Register 2 |
| ADB_CMD_TALK3 | $0F | Talk Register 3 |

## Default Device Addresses

| Equate | Value | Description |
|--------|-------|-------------|
| ADB_ADDR_DONGLE | $00 | Polling address |
| ADB_ADDR_KEYBOARD | $02 | Standard keyboard |
| ADB_ADDR_MOUSE | $03 | Standard mouse |
| ADB_ADDR_TABLET | $04 | Graphics tablet |
| ADB_ADDR_MODEM | $05 | ADB modem |
| ADB_ADDR_RESERVED | $06 | Reserved |
| ADB_ADDR_GENERAL | $07 | General use |

## Keyboard Modifier Bits

| Equate | Value | Bit | Description |
|--------|-------|-----|-------------|
| MOD_COMMAND | $80 | 7 | Command (Apple) key |
| MOD_OPTION | $40 | 6 | Option key |
| MOD_CAPSLOCK | $20 | 5 | Caps Lock |
| MOD_SHIFT | $10 | 4 | Shift key |
| MOD_CONTROL | $08 | 3 | Control key |
| MOD_RESET | $04 | 2 | Reset key |
| MOD_NUMLOCK | $02 | 1 | Num Lock |
| MOD_SCROLL | $01 | 0 | Scroll Lock |

## Keycode Flags

| Equate | Value | Description |
|--------|-------|-------------|
| KEY_UP | $80 | Key release flag |
| KEY_CODE_MASK | $7F | Keycode mask (0-127) |

## Mouse Data Bits

| Equate | Value | Description |
|--------|-------|-------------|
| MOUSE_BTN1 | $80 | Button 1 (Byte 0, bit 7) |
| MOUSE_BTN2 | $80 | Button 2 (Byte 1, bit 7) |
| MOUSE_DELTA_MASK | $7F | Delta value mask (signed 7-bit) |

## Device Handler IDs

| Equate | Value | Description |
|--------|-------|-------------|
| HANDLER_KEYBOARD | $01 | Standard US keyboard |
| HANDLER_KEYPAD | $02 | Numeric keypad |
| HANDLER_MOUSE | $01 | Standard mouse |
| HANDLER_MOUSE_EXT | $02 | Extended mouse (3-button) |
| HANDLER_TABLET | $3A | Graphics tablet |

## Error Codes

| Equate | Value | Description |
|--------|-------|-------------|
| adbBusy | $0901 | Transaction in progress |
| adbTimeout | $0902 | Device timeout |
| adbBadAddr | $0903 | Invalid address (>15) |
| adbBadCmd | $0904 | Invalid command |
| adbNotFound | $0905 | Device not present |
| adbDataErr | $0906 | Data transfer error |

## System Globals (Bank $E1)

| Equate | Address | Description |
|--------|---------|-------------|
| ADBDeviceTable | $E11800 | Device address table (16 entries) |
| ADBVectorTable | $E11840 | SRQ handler vectors |
| ADBStatus | $E11880 | Current bus status |
| ADBLastKey | $E11882 | Last keycode received |
| ADBModifiers | $E11884 | Current modifier state |

## Timing Constants

| Equate | Value | Description |
|--------|-------|-------------|
| ADB_ATTN_TIME | 800 | Attention pulse (μs) |
| ADB_SYNC_TIME | 70 | Sync pulse (μs) |
| ADB_BIT_TIME | 100 | Bit cell time (μs) |
| ADB_BIT0_LOW | 65 | Bit 0 low time (μs) |
| ADB_BIT1_LOW | 35 | Bit 1 low time (μs) |
| ADB_STOP_MIN | 70 | Minimum stop bit (μs) |
