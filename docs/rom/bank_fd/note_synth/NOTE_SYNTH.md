# Note Synthesizer Documentation (Tool #25/$19)

| Property | Value |
|----------|-------|
| Component | Note Synthesizer Documentation (Tool #25/$19) |
| Tool Number | $19 (25) |
| Location | Bank $FD |
| Address Range | $FDC800 - $FDD7FF |
| Size | 4,096 bytes |
| ROM Versions | 1.04 |
| Source Files | `GSToolbox/NoteSynth/` |


Source: `GSToolbox/NoteSynth/`
ROM Location: Banks $FD-$FE (Toolbox)
Version: 1.04
Tool Number: $19 (25)

## Overview

The Note Synthesizer provides polyphonic sound synthesis for Apple IIGS applications using the Ensoniq DOC (Digital Oscillator Chip). It manages oscillator allocation, envelope generation, and real-time pitch/volume updates for musical notes.

### Key Features

1. **Oscillator management** - Allocate/deallocate DOC oscillators
2. **Envelope generation** - Multi-segment ADSR envelopes
3. **Priority system** - Voice stealing management
4. **Pitch bend** - Real-time pitch modification
5. **Vibrato** - Automatic pitch modulation
6. **Multi-timbral** - Multiple instruments simultaneously

## Architecture

### Oscillator Configuration

```
Generator Layout (7 stereo pairs):
  Gen 0: Oscillators 0, 1
  Gen 1: Oscillators 2, 3
  Gen 2: Oscillators 4, 5
  Gen 3: Oscillators 6, 7
  Gen 4: Oscillators 8, 9
  Gen 5: Oscillators 10, 11
  Gen 6: Oscillators 12, 13

Timer: Oscillators 14, 15 (reserved)
```

### Envelope System

```
Envelope Segments:
  1. Attack    - Rise to peak level
  2. Decay 1   - Fall to decay 1 level
  3. Decay 2   - Fall to decay 2 level
  4. Sustain   - Hold at sustain level
  5. Release 1 - Begin on NoteOff
  6. Release 2 - Continue release
  7. Release 3 - Final to zero
```

## Tool Calls

### Initialization

| Call | Number | Description |
|------|--------|-------------|
| NSBootInit | $0119 | Boot initialization |
| NSStartUp | $0219 | Initialize Note Synth |
| NSShutDown | $0319 | Release resources |
| NSVersion | $0419 | Returns $0104 |
| NSStatus | $0519 | Returns active status |

### Note Control

| Call | Number | Description |
|------|--------|-------------|
| NoteOn | $0919 | Start note playing |
| NoteOff | $0A19 | Release note |
| AllNotesOff | $0B19 | Stop all notes |

### Generator Management

| Call | Number | Description |
|------|--------|-------------|
| AllocGen | $0C19 | Allocate oscillator pair |
| DeallocGen | $0D19 | Release oscillator pair |

### Update System

| Call | Number | Description |
|------|--------|-------------|
| NSSetUpdateRate | $0E19 | Set envelope rate |
| NSSetUserUpdateRtn | $0F19 | Install callback |

## Priority-Based Voice Stealing

```
Voice Stealing Algorithm:
  1. Search for free oscillator pair
  2. If none, find lowest priority voice
  3. Priority increases over time (aging)
  4. inst_priority_inc controls aging rate
  5. Steal lowest priority if needed

Priority aging prevents notes from
being immediately stolen.
```

## Instrument Format

```
Instrument Definition (32 bytes):
  - 24-byte envelope data
  - Release segment pointer
  - Priority increment
  - Pitch bend range
  - Vibrato depth/rate
  - Wave counts for A/B

Wave Parameters (8 bytes each):
  - Top MIDI key for range
  - DOC RAM page address
  - Waveform size code
  - DOC control value
  - Base pitch offset
```

## DOC Integration

```
Sound GLU Access:
  $E1C03C = Control/Status
  $E1C03D = Data register
  $E1C03E = Address low
  $E1C03F = Address high

Oscillator Registers:
  - Frequency (2 bytes)
  - Volume
  - Waveform address
  - Control flags
  - Size code
```

## Source Files

| File | Description |
|------|-------------|
| Note.aii | Tool header and dispatch |
| ns.equ | Equates and structures |
| NoteOn.aii | NoteOn implementation |
| NoteOff.aii | NoteOff implementation |
| alloc.aii | Generator allocation |
| Update.aii | Envelope update handler |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| Sound Manager | DOC hardware access |
| Note Sequencer | Sequenced playback |
| MIDI Synth | Combined MIDI/synth |
| Misc Tools | Interrupt handling |

## References

- GSToolbox/NoteSynth/
- Apple IIGS Toolbox Reference Volume 3