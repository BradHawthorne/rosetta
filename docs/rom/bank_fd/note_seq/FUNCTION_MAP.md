# Note Sequencer Function Map (Tool #26/$1A)

| Property | Value |
|----------|-------|
| Component | Note Sequencer Function Map (Tool #26/$1A) |
| Tool Number | $1A (26) |
| Address Range | $FDD800 - $FDDFFF |
| Size | 2,048 bytes |
| Source Files | `GSToolbox/NoteSeq/` |


Source: `GSToolbox/NoteSeq/`
Tool Number: $1A (26)

## Note Sequencer Call Table

### Initialization ($01-$08)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 1 | $011A | SeqBootInit | Boot initialization |
| 2 | $021A | SeqStartUp | Initialize sequencer |
| 3 | $031A | SeqShutDown | Release resources |
| 4 | $041A | SeqVersion | Get version |
| 5 | $051A | SeqStatus | Check if active |
| 6 | $061A | SeqReset | Reset |
| 7 | $071A | (spare) | Not implemented |
| 8 | $081A | (spare) | Not implemented |

### Sequence Control ($09-$0D)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 9 | $091A | StartSeq | Begin sequence playback |
| 10 | $0A1A | StopSeq | Stop playback |
| 11 | $0B1A | PauseSeq | Pause playback |
| 12 | $0C1A | ResumeSeq | Resume playback |
| 13 | $0D1A | SetTempo | Set tempo (BPM) |

### Track Control ($0E-$10)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 14 | $0E1A | SetTrackInst | Assign instrument |
| 15 | $0F1A | SetTrackPriority | Set voice priority |
| 16 | $101A | SetTrackMIDI | Route to MIDI channel |

### Pattern Control ($11-$13)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 17 | $111A | StartPattern | Play from pattern |
| 18 | $121A | JumpToPattern | Jump to pattern |
| 19 | $131A | GetPosition | Get current position |

### Callbacks ($14-$15)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 20 | $141A | SetCompletionRtn | Set completion callback |
| 21 | $151A | SetErrorHandler | Set error callback |

## Call Conventions

### SeqStartUp

```
Input:
  Push userID (word) - Memory manager ID
  Push dPageAddr (word) - Direct page address
```

### StartSeq

```
Input:
  Push seqPtr (long) - Sequence data pointer
  Push instTablePtr (long) - Instrument table
```

### SetTempo

```
Input:
  Push tempo (word) - Beats per minute
```

### SetTrackInst

```
Input:
  Push trackNum (word) - Track number (0-15)
  Push instPtr (long) - Instrument definition
```

### SetTrackPriority

```
Input:
  Push trackNum (word) - Track number
  Push priority (word) - Priority value
```

### SetTrackMIDI

```
Input:
  Push trackNum (word) - Track number
  Push channel (word) - MIDI channel (1-16)
```

### SetCompletionRtn

```
Input:
  Push routinePtr (long) - Callback address

Called when sequence ends.
```

## Notes

1. **16 tracks** supported.

2. **Integrates** with Note Synthesizer.

3. **MIDI output** for external devices.

4. **Pattern/phrase** hierarchical structure.

5. **Priority** controls voice stealing.

6. **Completion callback** for sequence end.

7. **doneflag** set when sequence done.

8. **Interrupt-driven** timing.

## References

- GSToolbox/NoteSeq/
- Apple IIGS Toolbox Reference Volume 3