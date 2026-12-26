# ADB Manager Function Address Map

| Property | Value |
|----------|-------|
| Component | ADB Manager Function Address Map |
| Tool Number | $09 |
| Address Range | $FCC000 - $FCCFFF |
| Size | 4,096 bytes |


ROM: Apple IIGS ROM
Tool Number: $09

## Dispatch Entry

| Address | Label | Description |
|---------|-------|-------------|
| $E10900 | ADB_DISPATCH | ADB Manager toolbox dispatch |

## Boot/Startup Functions ($FC2800-$FC2BFF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC2800 | ADBBootInit | $0109 | Cold boot initialization |
| $FC2820 | ResetADBBus | - | Send bus reset command |
| $FC2860 | EnumerateDevices | - | Find all devices on bus |
| $FC28A0 | AssignAddresses | - | Resolve address conflicts |
| $FC28E0 | InitKeyboard | - | Configure keyboard |
| $FC2920 | InitMouse | - | Configure mouse |
| $FC2960 | ADBStartUp | $0209 | Initialize for application |
| $FC29A0 | ADBShutDown | $0309 | Release resources |
| $FC29E0 | ADBVersion | $0409 | Return version |
| $FC2A00 | ADBReset | $0509 | Reset ADB Manager |
| $FC2A40 | ADBStatus | $0609 | Return status |

## Device Communication ($FC2C00-$FC2FFF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC2C00 | SendInfo | $0909 | Send data to device |
| $FC2C40 | BuildCommand | - | Build ADB command byte |
| $FC2C80 | TransmitByte | - | Send byte to bus |
| $FC2CC0 | WaitBusFree | - | Wait for bus idle |
| $FC2D00 | GetInfo | $0A09 | Get data from device |
| $FC2D40 | ReceiveData | - | Receive data from bus |
| $FC2D80 | ParseResponse | - | Parse device response |
| $FC2DC0 | SyncADBReceive | $1009 | Synchronous receive |
| $FC2E00 | AsyncADBReceive | $1109 | Asynchronous receive |
| $FC2E40 | CheckSRQ | - | Check for service request |

## Keyboard Functions ($FC3000-$FC33FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC3000 | ReadKeyMicroData | $0B09 | Read keyboard micro data |
| $FC3040 | PollKeyboard | - | Poll keyboard register 0 |
| $FC3080 | ReadKeyMicroMem | $0C09 | Read keyboard micro memory |
| $FC30C0 | WriteKeyMicroMem | - | Write keyboard micro memory |
| $FC3100 | SetKeyRepeat | - | Set key repeat rate |
| $FC3140 | SetKeyLEDs | - | Set keyboard LEDs |
| $FC3180 | GetModifiers | - | Get modifier key state |
| $FC31C0 | KeyboardHandler | - | Keyboard SRQ handler |
| $FC3200 | TranslateKeycode | - | Convert to ASCII |
| $FC3240 | UpdateModifiers | - | Update modifier state |

## Mouse Functions ($FC3400-$FC37FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC3400 | GetMouseData | $0D09 | Get mouse position/buttons |
| $FC3440 | PollMouse | - | Poll mouse register 0 |
| $FC3480 | ParseMouseData | - | Parse delta values |
| $FC34C0 | AccumulateDeltas | - | Add to position counters |
| $FC3500 | MouseHandler | - | Mouse SRQ handler |
| $FC3540 | ClampPosition | - | Clamp to screen bounds |
| $FC3580 | UpdateCursor | - | Update cursor position |

## Device Management ($FC3800-$FC3BFF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC3800 | GetADBInfo | $1209 | Get device information |
| $FC3840 | ReadDeviceReg3 | - | Read handler/address |
| $FC3880 | SetADBInfo | $1309 | Set device information |
| $FC38C0 | WriteDeviceReg3 | - | Set handler/address |
| $FC3900 | SetADBVector | $0E09 | Install SRQ handler |
| $FC3940 | AddToVectorTable | - | Add handler to table |
| $FC3980 | ClearADBVector | $0F09 | Remove SRQ handler |
| $FC39C0 | RemoveFromTable | - | Remove handler |

## Interrupt Handling ($FC3C00-$FC3FFF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC3C00 | ADBIRQHandler | - | Main ADB interrupt handler |
| $FC3C40 | IdentifySRQ | - | Find requesting device |
| $FC3C80 | DispatchSRQ | - | Call device handler |
| $FC3CC0 | ClearSRQ | - | Acknowledge interrupt |
| $FC3D00 | DefaultKeyHandler | - | Default keyboard handler |
| $FC3D40 | DefaultMouseHandler | - | Default mouse handler |

## Low-Level Bus Access

ADB communication uses precise timing controlled by the GLU:

```asm
; Send ADB command
SendADBCommand  PROC
                PHP
                SEI                 ; Interrupts off for timing
                STA ADB_STATUS      ; Write command byte
@wait           LDA ADB_STATUS
                AND #ADB_CMD_BUSY
                BNE @wait           ; Wait for completion
                PLP
                RTS
                ENDP

; Read ADB data
ReadADBData     PROC
@wait           LDA ADB_STATUS
                AND #ADB_DATA_FULL
                BEQ @wait           ; Wait for data
                LDA ADB_DATA        ; Read data byte
                RTS
                ENDP
```

## Calling Convention

Standard toolbox calling convention:

**Example - SendInfo (Listen):**
```asm
        PushWord #$02           ; Device address (keyboard)
        PushWord #$0A           ; Command (Listen Reg 2)
        PushLong #DataBuffer    ; Data to send
        PushWord #2             ; Byte count
        LDX #$0909              ; _SendInfo
        JSL $E10000
        BCS @Error
```

**Example - GetInfo (Talk):**
```asm
        PushWord #$03           ; Device address (mouse)
        PushWord #$0C           ; Command (Talk Reg 0)
        PushLong #DataBuffer    ; Buffer for data
        PushWord #0             ; Space for count
        LDX #$0A09              ; _GetInfo
        JSL $E10000
        PullWord BytesReceived
        BCS @Error
```
