# Note Synthesizer Function Map (Tool #25/$19)

| Property | Value |
|----------|-------|
| Component | Note Synthesizer Function Map (Tool #25/$19) |
| Tool Number | $19 (25) |
| Address Range | $FDC800 - $FDD7FF |
| Size | 4,096 bytes |
| ROM Versions | 1.04 |
| Source Files | `GSToolbox/NoteSynth/` |


Source: `GSToolbox/NoteSynth/`
Tool Number: $19 (25)
Version: 1.04

## Note Synthesizer Call Table

### Initialization ($01-$08)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 1 | $0119 | NSBootInit | Boot-time initialization |
| 2 | $0219 | NSStartUp | Initialize Note Synth |
| 3 | $0319 | NSShutDown | Release resources |
| 4 | $0419 | NSVersion | Get version ($0104) |
| 5 | $0519 | NSStatus | Check if active |
| 6 | $0619 | NSReset | Reset |
| 7 | $0719 | (spare) | Not implemented |
| 8 | $0819 | (spare) | Not implemented |

### Note Control ($09-$0B)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 9 | $0919 | NoteOn | Start note playing |
| 10 | $0A19 | NoteOff | Release note |
| 11 | $0B19 | AllNotesOff | Stop all notes |

### Generator Management ($0C-$0D)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 12 | $0C19 | AllocGen | Allocate oscillator pair |
| 13 | $0D19 | DeallocGen | Release oscillator pair |

### Update System ($0E-$0F)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 14 | $0E19 | NSSetUpdateRate | Set envelope update rate |
| 15 | $0F19 | NSSetUserUpdateRtn | Install user callback |

## Call Conventions

### NSStartUp

```
Input:
  (none - uses system resources)

Output:
  Note Synth initialized
  Interrupt handler installed
  Requires Sound Tools v2.04+
```

### NoteOn

```
Input:
  Push genNum (word) - Generator number (0-13)
  Push key (word) - MIDI note (0-127)
  Push velocity (word) - Volume (0-127)
  Push instPtr (long) - Instrument definition

Output:
  Note starts playing
```

### NoteOff

```
Input:
  Push genNum (word) - Generator number
  Push key (word) - MIDI note

Output:
  Note enters release phase
```

### AllNotesOff

```
Input:
  (none)

Output:
  All generators silenced immediately
```

### AllocGen

```
Input:
  Push result space (2 bytes)
  Push priority (word) - Voice priority

Output:
  Pop genNum (word) - Allocated generator
  Error if none available
```

### DeallocGen

```
Input:
  Push genNum (word) - Generator to release

Output:
  Generator returned to pool
```

### NSSetUpdateRate

```
Input:
  Push rate (word) - Ticks per second

Output:
  Envelope update rate changed
  Default: 500 (200 Hz, 5ms period)
```

### NSSetUserUpdateRtn

```
Input:
  Push routinePtr (long) - Callback address

Output:
  Routine called each envelope tick
  Called in native mode
```

## Notes

1. **14 generators** (7 stereo pairs).

2. **Requires Sound Tools** v2.04+.

3. **Priority aging** prevents note stealing.

4. **Envelope updates** at ~200 Hz default.

5. **User callback** runs at interrupt level.

6. **NoteOff triggers** release envelope.

7. **AllNotesOff** is immediate (no release).

8. **Oscillators 14-15** reserved for timer.

## References

- GSToolbox/NoteSynth/
- Apple IIGS Toolbox Reference Volume 3