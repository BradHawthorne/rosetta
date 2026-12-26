# ADB Manager Function Map (Tool #09)

| Property | Value |
|----------|-------|
| Component | ADB Manager Function Map (Tool #09) |
| Tool Number | $09 |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/ADB/adb.asm` |


Source: `GSToolbox/ADB/adb.asm`
Tool Number: $09
Version: 3.0

## ADB Manager Call Table

### Initialization ($01-$08)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 1 | $0109 | ADBBootInit | Boot-time initialization |
| 2 | $0209 | ADBStartUp | Application startup |
| 3 | $0309 | ADBShutDown | Application shutdown |
| 4 | $0409 | ADBVersion | Get version ($0300) |
| 5 | $0509 | ADBReset | Reset |
| 6 | $0609 | ADBStatus | Check if active |
| 7 | $0709 | (spare) | Not implemented |
| 8 | $0809 | (spare) | Not implemented |

### Low-Level Access ($09-$0C)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 9 | $0909 | SendInfo | Send ADB command with data |
| 10 | $0A09 | ReadADBDevice | Read from device register |
| 11 | $0B09 | SyncADBReceive | Synchronous read |
| 12 | $0C09 | AsyncADBReceive | Asynchronous read |

### Keyboard ($0D-$11)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 13 | $0D09 | GetKeyInfo | Get keyboard state |
| 14 | $0E09 | ClearKeyInfo | Clear keyboard buffer |
| 15 | $0F09 | SetKeyInfo | Set keyboard state |
| 16 | $1009 | ReadKeyMicroData | Read keyboard micro |
| 17 | $1109 | ReadKeyMicroMemory | Read micro memory |

### Mouse ($12-$14)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 18 | $1209 | GetMouseInfo | Get mouse state |
| 19 | $1309 | ClearMouseInfo | Clear mouse data |
| 20 | $1409 | SetMouseInfo | Set mouse state |

### Device Management ($15-$18)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 21 | $1509 | SetADBInfo | Set completion routine |
| 22 | $1609 | GetADBInfo | Get device info |
| 23 | $1709 | AbortADB | Abort pending operation |
| 24 | $1809 | ResetADB | Reset entire bus |

## Call Conventions

### ADBStartUp

```
Input:
  Push UserID (word) - Memory manager ID
```

### SendInfo

```
Input:
  Push Length (word) - Data length
  Push DataPtr (long) - Data buffer
  Push Command (word) - ADB command byte
```

### ReadADBDevice

```
Input:
  Push result space (2 bytes)
  Push Length (word) - Buffer size
  Push DataPtr (long) - Data buffer
  Push Command (word) - ADB command byte

Output:
  Pop ActualLength (word) - Bytes read
```

### SyncADBReceive

```
Input:
  Push result space (2 bytes)
  Push Length (word) - Buffer size
  Push DataPtr (long) - Data buffer
  Push Command (word) - ADB command byte

Output:
  Pop Status (word) - Operation status
```

### AsyncADBReceive

```
Input:
  Push CompPtr (long) - Completion routine
  Push Length (word) - Buffer size
  Push DataPtr (long) - Data buffer
  Push Command (word) - ADB command byte
```

### GetKeyInfo

```
Input:
  Push result space (4 bytes)

Output:
  Pop KeyInfo (long):
    High word: Modifier flags
    Low word: Key code
```

### GetMouseInfo

```
Input:
  Push result space (4 bytes)

Output:
  Pop MouseInfo (long):
    Byte 3: Button state
    Byte 2: X delta
    Bytes 0-1: Y delta
```

### SetADBInfo

```
Input:
  Push CompPtr (long) - Completion routine
  Push DeviceNum (word) - Device address
```

### GetADBInfo

```
Input:
  Push result space (4 bytes)
  Push DeviceNum (word) - Device address

Output:
  Pop Info (long) - Device information
```

### AbortADB

```
Input:
  Push DeviceNum (word) - Device address
```

### ResetADB

```
Input:
  (none)
```

## Notes

1. **Device addresses** are 0-15 (4 bits).

2. **Command format**: (addr << 4) | (cmd << 2) | reg

3. **SRQ** indicates device needs service.

4. **Async operations** call completion on done.

5. **Mouse delta** accumulated since last read.

6. **Keyboard buffer** holds unprocessed keys.

## References

- GSToolbox/ADB/adb.asm
- Apple IIGS Hardware Reference