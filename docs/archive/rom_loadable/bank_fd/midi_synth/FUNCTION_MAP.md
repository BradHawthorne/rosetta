# MIDI Synthesizer Function Map (Tool #35/$23)

| Property | Value |
|----------|-------|
| Component | MIDI Synthesizer Function Map (Tool #35/$23) |
| Tool Number | $23 (35) |
| ROM Versions | 1.0 |
| Source Files | `GSToolbox/MIDISynth/` |


Source: `GSToolbox/MIDISynth/`
Tool Number: $23 (35)
Version: 1.0

## MIDI Synthesizer Call Table

### Initialization ($01-$08)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 1 | $0123 | MSBootInit | Boot initialization |
| 2 | $0223 | MSStartUp | Initialize MIDI Synth |
| 3 | $0323 | MSShutDown | Release resources |
| 4 | $0423 | MSVersion | Get version ($0100) |
| 5 | $0523 | MSStatus | Check if active |
| 6 | $0623 | MSReset | Reset |
| 7 | $0723 | (spare) | Not implemented |
| 8 | $0823 | (spare) | Not implemented |

### Synthesis Control ($09-$0C)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 9 | $0923 | NoteOn | Start note |
| 10 | $0A23 | NoteOff | Stop note |
| 11 | $0B23 | AllNotesOff | Stop all notes |
| 12 | $0C23 | DefineInst | Load instrument |

### Playback Control ($0D-$10)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 13 | $0D23 | SynthPlayer | Control playback |
| 14 | $0E23 | SetTempo | Set BPM |
| 15 | $0F23 | SetRecTrack | Set record track |
| 16 | $1023 | SetPlayTrack | Set play track |

## Call Conventions

### MSStartUp

```
Input:
  Push userID (word) - Memory manager ID

Output:
  Allocates $400 bytes direct page
  Sets up VCBs and MIDI buffers
```

### NoteOn

```
Input:
  Push channel (word) - MIDI channel (0-15)
  Push key (word) - MIDI note (0-127)
  Push velocity (word) - Volume (0-127)

Output:
  Note starts playing
```

### NoteOff

```
Input:
  Push channel (word) - MIDI channel
  Push key (word) - MIDI note

Output:
  Note enters release
```

### AllNotesOff

```
Input:
  (none)

Output:
  All notes silenced
```

### DefineInst

```
Input:
  Push instNum (word) - Instrument number
  Push instPtr (long) - 288-byte definition

Output:
  Instrument loaded
```

### SynthPlayer

```
Input:
  Push command (word) - Control command

Commands:
  Start, Stop, Pause, Resume
```

### SetTempo

```
Input:
  Push bpm (word) - Beats per minute

Output:
  Playback tempo changed
```

### SetRecTrack / SetPlayTrack

```
Input:
  Push trackNum (word) - Track number

Output:
  Record/play track selected
```

## Notes

1. **7 stereo pairs** for polyphony.

2. **288-byte instruments** (16 env + 128 osc x2).

3. **16 MIDI channels** supported.

4. **Recording** to internal buffer.

5. **Metronome** built-in.

6. **MIDI In/Out** via serial port.

7. **Callback table** for events.

8. **Priority-based** voice stealing.

## References

- GSToolbox/MIDISynth/
- Apple IIGS Toolbox Reference Volume 3