# Misc Tools Function Map (Tool #03)

| Property | Value |
|----------|-------|
| Component | Misc Tools Function Map (Tool #03) |
| Tool Number | $03 |
| Address Range | $FDC000 - $FDC7FF |
| Size | 2,048 bytes |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/MISC.TOOLS/` |


Source: `GSToolbox/MISC.TOOLS/`
Tool Number: $03
Version: 3.0

## Misc Tools Call Table

### Initialization ($01-$06)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 1 | $0103 | MTBootInit | Boot-time initialization |
| 2 | $0203 | MTStartUp | Application startup |
| 3 | $0303 | MTShutDown | Application shutdown |
| 4 | $0403 | MTVersion | Get version number |
| 5 | $0503 | MTStatus | Check if active |
| 6 | $0603 | MTReset | System reset handler |

### Interrupt Management ($07)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 7 | $0703 | IntSource | Enable/disable interrupt source |

### Queue Operations ($08-$09)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 8 | $0803 | AddToQueue | Add record to queue |
| 9 | $0903 | DeleteFromQueue | Remove record from queue |

### Heartbeat Tasks ($0A-$0B)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 10 | $0A03 | SetHeartBeat | Install heartbeat task |
| 11 | $0B03 | ClrHeartBeat | Remove heartbeat task |

### System Utilities ($0C-$0F)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 12 | $0C03 | GetAddr | Get system address by selector |
| 13 | $0D03 | GetIDTag | Allocate unique ID tag |
| 14 | $0E03 | ReleaseIDTag | Release allocated ID tag |
| 15 | $0F03 | FWEntry | Firmware task entry point |

### Extended Calls ($10+)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 16 | $1003 | WriteBRam | Write battery RAM |
| 17 | $1103 | ReadBRam | Read battery RAM |
| 18 | $1203 | ReadTimeHex | Read time (hex format) |
| 19 | $1303 | WriteTimeHex | Write time (hex format) |
| 20 | $1403 | PackBytes | Pack data bytes |
| 21 | $1503 | UnPackBytes | Unpack data bytes |
| 22 | $1603 | Munger | String manipulation |
| 23 | $1703 | GetVector | Get system vector |
| 24 | $1803 | SetVector | Set system vector |
| 25 | $1903 | SetAbsClamp | Set absolute mouse clamp |
| 26 | $1A03 | GetAbsClamp | Get absolute mouse clamp |
| 27 | $1B03 | SysFailMgr | System failure handler |
| 28 | $1C03 | GetNewID | Get new ID (System 6.0) |
| 29 | $1D03 | DeleteID | Delete ID (System 6.0) |

## Call Conventions

### IntSource

```
Input:
  Push refNum (word) - Interrupt reference number
  Push enable (word) - TRUE to enable, FALSE to disable
```

### AddToQueue

```
Input:
  Push recordPtr (long) - Pointer to queue record
  Push firstPtrPtr (long) - Pointer to queue head pointer

Output:
  Error if already in queue
  Error if bad signature
```

### DeleteFromQueue

```
Input:
  Push recordPtr (long) - Pointer to queue record
  Push firstPtrPtr (long) - Pointer to queue head pointer

Output:
  Error if not found
  Error if bad signature
```

### SetHeartBeat

```
Input:
  Push taskPtr (long) - Pointer to heartbeat task record

Output:
  Task added to heartbeat queue
  Called every hbCount ticks
```

### ClrHeartBeat

```
Input:
  Push taskPtr (long) - Pointer to heartbeat task record

Output:
  Task removed from heartbeat queue
```

### GetAddr

```
Input:
  Push result space (4 bytes)
  Push selector (word)

Output:
  Pop address (long)

Selectors:
  $0000 = TickCount address
  $0001 = Mouse mode address
  $0002 = Shift flag address
  $0003 = Busy flag address
  $0004 = Interrupt status address
```

### GetIDTag

```
Input:
  Push result space (2 bytes)

Output:
  Pop tag (word) - Unique ID tag
```

### ReleaseIDTag

```
Input:
  Push tag (word) - ID tag to release
```

### FWEntry

```
Input:
  Push callNum (word) - Firmware call number
  Push params (varies) - Call-specific parameters

Output:
  Call-specific results
```

### WriteBRam / ReadBRam

```
Input:
  Push bufferPtr (long) - Data buffer
  Push offset (word) - BRAM offset
  Push count (word) - Bytes to read/write
```

### ReadTimeHex / WriteTimeHex

```
Input:
  Push bufferPtr (long) - 8-byte time buffer

Time Buffer Format:
  Byte 0: Second
  Byte 1: Minute
  Byte 2: Hour
  Byte 3: Day of week
  Byte 4: Day of month
  Byte 5: Month
  Byte 6: Year
  Byte 7: Century
```

### PackBytes / UnPackBytes

```
Input:
  Push srcPtr (long) - Source data
  Push srcLen (word) - Source length
  Push dstPtr (long) - Destination buffer
  Push result space (2 bytes)

Output:
  Pop count (word) - Bytes written
```

### Munger

```
Input:
  Push destPtr (long) - Destination string
  Push destPos (word) - Position in dest
  Push srcPtr (long) - Source pattern
  Push srcLen (word) - Source length
  Push replPtr (long) - Replacement string
  Push replLen (word) - Replacement length
  Push result space (2 bytes)

Output:
  Pop position (word) - Position found or -1
```

### GetVector / SetVector

```
Input:
  For GetVector:
    Push result space (4 bytes)
    Push selector (word)

  For SetVector:
    Push vector (long) - New vector address
    Push selector (word)
```

### SysFailMgr

```
Input:
  Push errorCode (word) - Error code to display
  Push messagePtr (long) - Error message string

Output:
  System halts with failure dialog
```

## Notes

1. **Queue signature** $A55A prevents corruption.

2. **Heartbeat tasks** run at interrupt level.

3. **IntSource** controls hardware interrupt enables.

4. **FWEntry** provides access to ROM firmware.

5. **BRAM** is preserved by battery when power off.

6. **Munger** is powerful string search/replace.

7. **SysFailMgr** is fatal - system must restart.

8. **GetNewID/DeleteID** are System 6.0+ only.

## References

- GSToolbox/MISC.TOOLS/
- Apple IIGS Toolbox Reference Volume 1