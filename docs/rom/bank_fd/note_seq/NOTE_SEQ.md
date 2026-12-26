# Note Sequencer Documentation (Tool #26/$1A)

| Property | Value |
|----------|-------|
| Component | Note Sequencer Documentation (Tool #26/$1A) |
| Tool Number | $1A (26) |
| Location | Bank $FD |
| Address Range | $FDD800 - $FDDFFF |
| Size | 2,048 bytes |
| Source Files | `GSToolbox/NoteSeq/` |


Source: `GSToolbox/NoteSeq/`
ROM Location: Banks $FD-$FE (Toolbox)
Tool Number: $1A (26)

## Overview

The Note Sequencer provides MIDI-based music sequencing for Apple IIGS applications. It manages tempo-synchronized playback of musical sequences, supports multiple tracks with priority-based voice allocation, and integrates with the Note Synthesizer and external MIDI devices.

### Key Features

1. **Sequence playback** - Tempo-controlled notes
2. **Multi-track** - Multiple tracks simultaneously
3. **Pattern/phrase** - Hierarchical song structure
4. **MIDI integration** - External MIDI I/O
5. **Generator table** - Track-to-oscillator mapping
6. **Callbacks** - Sequence event notification

## Tool Calls

### Initialization

| Call | Number | Description |
|------|--------|-------------|
| SeqBootInit | $011A | Boot initialization |
| SeqStartUp | $021A | Initialize sequencer |
| SeqShutDown | $031A | Release resources |
| SeqVersion | $041A | Get version |
| SeqStatus | $051A | Check if active |

### Sequence Control

| Call | Number | Description |
|------|--------|-------------|
| StartSeq | $091A | Begin playback |
| StopSeq | $0A1A | Stop playback |
| PauseSeq | $0B1A | Pause playback |
| ResumeSeq | $0C1A | Resume playback |
| SetTempo | $0D1A | Set BPM |

### Track Control

| Call | Number | Description |
|------|--------|-------------|
| SetTrackInst | $0E1A | Assign instrument |
| SetTrackPriority | $0F1A | Set priority |
| SetTrackMIDI | $101A | Route to MIDI |

### Pattern/Phrase

| Call | Number | Description |
|------|--------|-------------|
| StartPattern | $111A | Play pattern |
| JumpToPattern | $121A | Jump to pattern |
| GetPosition | $131A | Get position |

### Callbacks

| Call | Number | Description |
|------|--------|-------------|
| SetCompletionRtn | $141A | Set completion callback |
| SetErrorHandler | $151A | Set error callback |

## Sequence Structure

### Hierarchical Organization

```
Song Structure:
  Song -> Phrases -> Patterns -> Events

Phrase Table (12 entries):
  Each entry points to a pattern list
  Allows nested song structure
```

### Sequence Item Format

```
Note Event (4 bytes):
  Byte 0-1: Duration
  Byte 2: Note/Command
  Byte 3: Velocity/Data
```

## Generator Table

```
14 generators, 5 bytes each:
  - Duration remaining
  - MIDI note number
  - Track assignment

Maps tracks to oscillator pairs.
Priority-based voice stealing.
```

## Track Configuration

```
Per-track settings:
  - Priority (voice stealing)
  - MIDI channel (for output)
  - Instrument pointer
  - Internal/external routing
```

## MIDI Integration

```
Handled MIDI Messages:
  $80 = Note Off
  $90 = Note On
  $B0 = Control Change
  $C0 = Program Change
  $E0 = Pitch Bend
  $FA = Start
  $FB = Continue
  $FC = Stop
  $F8 = Timing Clock
```

## Source Files

| File | Description |
|------|-------------|
| tool.aii | Main entry |
| dirpage.aii | DP equates |
| data.aii | Data tables |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| Note Synthesizer | Sound generation |
| MIDI Manager | External MIDI |
| Sound Manager | DOC access |
| Event Manager | Timing |

## References

- GSToolbox/NoteSeq/
- Apple IIGS Toolbox Reference Volume 3