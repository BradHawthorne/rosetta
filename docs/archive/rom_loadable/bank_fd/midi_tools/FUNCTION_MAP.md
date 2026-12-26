# MIDI Tools Function Map (Tool #32/$20)

| Property | Value |
|----------|-------|
| Component | MIDI Tools Function Map (Tool #32/$20) |
| Tool Number | $20 (32) |
| ROM Versions | 1.03 |
| Source Files | `GSToolbox/Midi/` |


Source: `GSToolbox/Midi/`
Tool Number: $20 (32)
Version: 1.03

## MIDI Tools Call Table

### Initialization ($01-$08)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 1 | $0120 | MidiBootInit | Boot-time initialization |
| 2 | $0220 | MidiStartUp | Initialize MIDI |
| 3 | $0320 | MidiShutDown | Release MIDI |
| 4 | $0420 | MidiVersion | Get version ($0103) |
| 5 | $0520 | MidiStatus | Check if active |
| 6 | $0620 | MidiReset | Reset |
| 7 | $0720 | (spare) | Not implemented |
| 8 | $0820 | (spare) | Not implemented |

### Device Management ($09-$0B)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 9 | $0920 | MidiLoadDriver | Load MIDI driver |
| 10 | $0A20 | MidiUnloadDriver | Unload driver |
| 11 | $0B20 | MidiInfo | Get MIDI information |

### Input Operations ($0C-$10)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 12 | $0C20 | MidiInputPoll | Poll for input data |
| 13 | $0D20 | MidiReadPacket | Read MIDI packet |
| 14 | $0E20 | MidiInputEnable | Enable/disable input |
| 15 | $0F20 | MidiSetInBuf | Set input buffer size |
| 16 | $1020 | MidiClearInput | Clear input buffer |

### Output Operations ($11-$14)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 17 | $1120 | MidiWritePacket | Write MIDI packet |
| 18 | $1220 | MidiOutputEnable | Enable/disable output |
| 19 | $1320 | MidiSetOutBuf | Set output buffer size |
| 20 | $1420 | MidiFlush | Flush output, send note-offs |

### Timing ($15-$17)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 21 | $1520 | MidiClock | Start/stop MIDI clock |
| 22 | $1620 | MidiGetTime | Get current time stamp |
| 23 | $1720 | MidiSetTime | Set time stamp value |

### Vectors ($18-$1A)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 24 | $1820 | MidiSetRecVec | Set receive vector |
| 25 | $1920 | MidiSetXmitVec | Set transmit vector |
| 26 | $1A20 | MidiSetTimerVec | Set timer vector |

### Extended Calls ($1B+)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 27 | $1B20 | MidiSetRunStat | Set running status mode |
| 28 | $1C20 | MidiConvert | Convert MIDI data |

## Call Conventions

### MidiStartUp

```
Input:
  Push userID (word) - Memory manager ID
```

### MidiLoadDriver

```
Input:
  Push driverPath (long) - Path to driver file

Output:
  Driver loaded and initialized
```

### MidiUnloadDriver

```
Input:
  (none)

Output:
  Current driver unloaded
```

### MidiInfo

```
Input:
  Push result space (varies)
  Push selector (word) - Info type

Output:
  Requested information
```

### MidiInputPoll

```
Input:
  (none)

Output:
  Polls hardware for incoming data
```

### MidiReadPacket

```
Input:
  Push result space (2 bytes)
  Push bufferPtr (long) - Buffer for packet

Output:
  Pop length (word) - Bytes read
  Packet data in buffer
```

### MidiInputEnable

```
Input:
  Push enable (word) - TRUE to enable

Output:
  Input enabled/disabled
```

### MidiSetInBuf

```
Input:
  Push size (word) - Buffer size (max 32767)

Output:
  Input buffer resized
```

### MidiClearInput

```
Input:
  (none)

Output:
  Input buffer cleared
```

### MidiWritePacket

```
Input:
  Push bufferPtr (long) - Packet data
  Push length (word) - Packet length

Output:
  Packet queued for output
```

### MidiOutputEnable

```
Input:
  Push enable (word) - TRUE to enable

Output:
  Output enabled/disabled
```

### MidiSetOutBuf

```
Input:
  Push size (word) - Buffer size

Output:
  Output buffer resized
```

### MidiFlush

```
Input:
  (none)

Output:
  Output buffer flushed
  Note-offs sent for all active notes
```

### MidiClock

```
Input:
  Push onOff (word) - TRUE to start, FALSE to stop

Output:
  MIDI clock started/stopped
```

### MidiGetTime

```
Input:
  Push result space (4 bytes)

Output:
  Pop time (long) - Current time stamp
```

### MidiSetTime

```
Input:
  Push time (long) - New time value

Output:
  Time stamp set
```

### MidiSetRecVec

```
Input:
  Push address (long) - Receive vector

Output:
  Called when packet received
```

### MidiSetXmitVec

```
Input:
  Push address (long) - Transmit vector

Output:
  Called when packet transmitted
```

### MidiSetTimerVec

```
Input:
  Push address (long) - Timer vector

Output:
  Called on each timer tick
```

### MidiSetRunStat

```
Input:
  Push enable (word) - TRUE for running status

Output:
  Running status mode set
```

## Vector Callbacks

### Receive Vector

```
Called when MIDI packet received:
  X = Packet length
  Stack has packet data

Vector must preserve registers
Return via RTL
```

### Transmit Vector

```
Called when packet sent:
  X = Packet length

Vector must preserve registers
Return via RTL
```

### Timer Vector

```
Called on each timer tick:
  Timer value available

Vector must preserve registers
Return via RTL
Must be fast (interrupt context)
```

## Notes

1. **Driver required** before I/O.

2. **8KB default buffers** sufficient for most uses.

3. **MidiFlush** prevents hung notes.

4. **Running status** reduces output bytes.

5. **Timer tick** is 76 microseconds default.

6. **Vectors** called at interrupt level.

7. **Note tracking** automatic with flush.

8. **System Exclusive** handled as raw bytes.

## References

- GSToolbox/Midi/
- Apple IIGS Toolbox Reference Volume 3