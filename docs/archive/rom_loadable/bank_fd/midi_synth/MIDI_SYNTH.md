# MIDI Synthesizer Documentation (Tool #35/$23)

| Property | Value |
|----------|-------|
| Component | MIDI Synthesizer Documentation (Tool #35/$23) |
| Tool Number | $23 (35) |
| Location | Banks $FD-$FE (Toolbox) |
| ROM Versions | 1.0 |
| Source Files | `GSToolbox/MIDISynth/` |


Source: `GSToolbox/MIDISynth/`
ROM Location: Banks $FD-$FE (Toolbox)
Version: 1.0
Tool Number: $23 (35)

## Overview

The MIDI Synthesizer combines the Note Synthesizer's sound generation with comprehensive MIDI support, providing a complete music workstation for the Apple IIGS. It handles MIDI input/output, tempo-synchronized sequencing, recording, and playback with support for multiple voices and tracks.

### Key Features

1. **MIDI I/O** - Full MIDI input/output
2. **Polyphonic synthesis** - 7 stereo pairs
3. **Multi-track recording** - Record performances
4. **Sequence playback** - Play sequences
5. **Metronome** - Built-in click track
6. **Real-time control** - Volume, pitch bend

## Instrument Format

### Full Instrument (288 bytes)

```
Instrument Structure:
  1 Envelope Record (16 bytes)
  8 Oscillator Records (128 bytes)
  x 2 for stereo = 288 bytes total
```

### Envelope Record

```
ADSR Envelope:
  - Attack level/rate
  - Decay 1 level/rate
  - Decay 2 level/rate
  - Sustain level/rate
  - Release 1-3 levels/rates
  - Keyboard decay scaling
  - Velocity sensitivity
  - Pitch bend range
```

### Oscillator Algorithms

```
Algorithm Codes:
  0 = A loop, B loop
  1 = A 1-shot, B loop
  2 = A 1-shot, B 1-shot
  3 = A swap, B loop
  4 = A swap, B 1-shot
  5 = A swap, B swap
```

## Tool Calls

### Initialization

| Call | Number | Description |
|------|--------|-------------|
| MSBootInit | $0123 | Boot initialization |
| MSStartUp | $0223 | Initialize |
| MSShutDown | $0323 | Release resources |
| MSVersion | $0423 | Returns $0100 |
| MSStatus | $0523 | Check if active |

### Synthesis

| Call | Number | Description |
|------|--------|-------------|
| NoteOn | $0923 | Start note |
| NoteOff | $0A23 | Stop note |
| AllNotesOff | $0B23 | Stop all |
| DefineInst | $0C23 | Load instrument |

### Playback

| Call | Number | Description |
|------|--------|-------------|
| SynthPlayer | $0D23 | Control playback |
| SetTempo | $0E23 | Set BPM |
| SetRecTrack | $0F23 | Set record track |
| SetPlayTrack | $1023 | Set play track |

## Callback System

```
Callback Offsets:
  $00 usend    - Sequence end
  $04 mupdate  - Meter update
  $08 Mstart   - MIDI start
  $0C Mstop    - MIDI stop
  $10 MPin     - MIDI packet in
  $14 Sevent   - Sequence event
  $18 sx       - SysEx in
  $1C MPout    - MIDI packet out
  $20 Pchg     - Program change
  $24 MCont    - MIDI continue
  $28 Smark    - Sequence marker
  $2C RBfull   - Record buffer full
```

## Sequencer Flags

```
F_Play    = $0100 - Playback active
F_Record  = $0200 - Recording active
F_clock   = $0400 - External clock
F_Metro   = $0800 - Metronome on
F_KStart  = $1000 - Key start mode
```

## MIDI Messages

```
Status Bytes:
  $80 = Note Off
  $90 = Note On
  $B0 = Control Change
  $C0 = Program Change
  $E0 = Pitch Bend
  $F0 = System Exclusive
  $F8 = Timing Clock
  $FA = Start
  $FB = Continue
  $FC = Stop
```

## Hardware

```
DOC Configuration:
  7 stereo oscillator pairs
  Timer oscillator ($1F)
  Metronome oscillator ($1E)

Buffer Sizes:
  Input: 1024 bytes
  Queue: 128 events
  Direct page: $400 bytes
```

## Source Files

| File | Description |
|------|-------------|
| MIDISynth.aii | Tool header |
| ns.equ | Equates |
| NoteOn.aii | Note on |
| NoteOff.aii | Note off |
| Update.aii | Envelope |
| Buffer.aii | MIDI buffer |
| Midi.Driver.aii | Driver |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| Note Synthesizer | Sound base |
| Sound Manager | DOC hardware |
| Serial Tool | MIDI port |
| Event Manager | Timing |

## References

- GSToolbox/MIDISynth/
- Apple IIGS Toolbox Reference Volume 3