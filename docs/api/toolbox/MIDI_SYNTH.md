# MIDI Synth Tool ($23)

## Overview

| Property | Value |
|----------|-------|
| Tool Number | $23 (35 decimal) |
| Tool Name | MIDI Synth |
| Version | $0100 (System 6.0.1) |
| Introduced | System 5.0 |
| Memory | Loadable Tool |
| Source | `GSToolbox/MIDISynth/` |

## Purpose

MIDI Synth provides comprehensive MIDI (Musical Instrument Digital Interface) support for the Apple IIGS. It combines internal sound synthesis using the Ensoniq DOC chip with external MIDI I/O through the serial ports, enabling the IIGS to function as both a MIDI controller and a multi-timbral synthesizer.

## Historical Context

MIDI Synth was developed for System 5.0 to provide professional-level MIDI capabilities. The tool integrates closely with the Sound Manager's Ensoniq DOC chip to provide 16-voice polyphonic synthesis while simultaneously supporting MIDI communication with external devices.

Key features:
- 16 instrument definitions
- Real-time MIDI input/output
- Built-in sequencer with recording and playback
- Pitch bend and velocity sensitivity
- Tuning table support
- Metronome support

## Architecture

```
┌─────────────────────────────────────────────────────────────────┐
│                      Application                                 │
│        MSNoteOn() / MSNoteOff() / MSSynthPlayer()               │
├─────────────────────────────────────────────────────────────────┤
│                    MIDI Synth ($23)                              │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │                   Synthesizer                             │   │
│  │  16 instruments • Envelope generator • Pitch control      │   │
│  │  Velocity sensitivity • Detune • Oscillator algorithms    │   │
│  └──────────────────────────────────────────────────────────┘   │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │                   Sequencer                               │   │
│  │  Recording • Playback • Tempo control • Track management │   │
│  │  Time signature • Metronome • User callbacks              │   │
│  └──────────────────────────────────────────────────────────┘   │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │                  MIDI Driver                              │   │
│  │  Serial port I/O • Message parsing • SysEx support        │   │
│  │  Input/output buffers • IRQ handling                     │   │
│  └──────────────────────────────────────────────────────────┘   │
├─────────────────────────────────────────────────────────────────┤
│         Sound Manager ($08)          Serial I/O                  │
│              DOC Chip                 Modem/Printer Port         │
└─────────────────────────────────────────────────────────────────┘
```

## Data Structures

### Instrument Record

Each instrument consists of 2 generator records (144 bytes each = 288 bytes total):

```
Instrument Record (144 bytes per generator):
┌─────────────────────────────────────────────────────────────────┐
│ Envelope Record (16 bytes)                                       │
├────────┬──────┬─────────────┬───────────────────────────────────┤
│ +$00   │  1   │ Vatk        │ Attack level (0-127)              │
│ +$01   │  1   │ Atk         │ Attack rate (0-31)                │
│ +$02   │  1   │ Vd1         │ Decay #1 level (0-127)            │
│ +$03   │  1   │ Dk1         │ Decay #1 rate (0-31)              │
│ +$04   │  1   │ Vd2         │ Decay #2 level (0-127)            │
│ +$05   │  1   │ Dk2         │ Decay #2 rate (0-31)              │
│ +$06   │  1   │ Sus         │ Sustain level (0-127)             │
│ +$07   │  1   │ Dk3         │ Rate to sustain (0-31)            │
│ +$08   │  1   │ Vr1         │ Release level #1 (0-127)          │
│ +$09   │  1   │ Rel1        │ Release rate #1 (0-31)            │
│ +$0A   │  1   │ Vr2         │ Release level #2 (0-127)          │
│ +$0B   │  1   │ Rel2        │ Release rate #2 (0-31)            │
│ +$0C   │  1   │ Rel3        │ Release rate #3 (0-31)            │
│ +$0D   │  1   │ DecayKbd    │ Keyboard decay gain (0-9)         │
│ +$0E   │  1   │ Vsens       │ Velocity sensitivity (0-10)       │
│ +$0F   │  1   │ PBend       │ Pitch bend range (0-11)           │
├────────┴──────┴─────────────┴───────────────────────────────────┤
│ Oscillator Records (8 × 16 bytes = 128 bytes)                    │
├────────┬──────┬─────────────┬───────────────────────────────────┤
│ +$10   │  1   │ TopKey      │ MIDI note (0-127)                 │
│ +$11   │  1   │ Alg         │ Oscillator algorithm (0-5)        │
│ +$12   │  1   │ Channel     │ Output channel (0-7)              │
│ +$13   │  1   │ Detune      │ Detune amount (0-63)              │
│ +$14   │  1   │ AddrA       │ OSC A DOC RAM address             │
│ +$15   │  1   │ SizeA       │ OSC A waveform size (0-7)         │
│ +$16   │  1   │ iVolA       │ OSC A volume (0-127)              │
│ +$17   │  1   │ OctA        │ OSC A octave tuning (0-6)         │
│ +$18   │  1   │ SemiA       │ OSC A semitone tuning (0-11)      │
│ +$19   │  1   │ FineA       │ OSC A fine tuning (0-63)          │
│ +$1A   │  1   │ AddrB       │ OSC B DOC RAM address             │
│ +$1B   │  1   │ SizeB       │ OSC B waveform size (0-7)         │
│ +$1C   │  1   │ iVolB       │ OSC B volume (0-127)              │
│ +$1D   │  1   │ OctB        │ OSC B octave tuning (0-6)         │
│ +$1E   │  1   │ SemiB       │ OSC B semitone tuning (0-11)      │
│ +$1F   │  1   │ FineB       │ OSC B fine tuning (0-63)          │
└─────────────────────────────────────────────────────────────────┘
```

### Oscillator Algorithms

| Value | Description |
|-------|-------------|
| 0 | Loop A, Loop B |
| 1 | One-shot A, Loop B |
| 2 | One-shot A, One-shot B |
| 3 | Swap A, Loop B (halted) |
| 4 | Swap A, One-shot B (halted) |
| 5 | Swap A, Swap B (halted) |

### Waveform Sizes

| Value | Size |
|-------|------|
| 0 | 256 bytes |
| 1 | 512 bytes |
| 2 | 1 KB |
| 3 | 2 KB |
| 4 | 4 KB |
| 5 | 8 KB |
| 6 | 16 KB |
| 7 | 32 KB |

### Cubbyhole (System Reserved RAM)

MIDI Synth uses 12 bytes of reserved system RAM at $E11DC4:

```
Cubbyhole ($E11DC4, 12 bytes):
┌─────────────────────────────────────────────────────────────────┐
│ Offset │ Size │ Name        │ Description                      │
├────────┼──────┼─────────────┼──────────────────────────────────┤
│ +$00   │  2   │ awake       │ Initialized flag                 │
│ +$02   │  2   │ myDP        │ Direct page address              │
│ +$04   │  1   │ busy_Flag   │ Update routine running           │
│ +$05   │  3   │ old_vector  │ Previous IRQ vector              │
│ +$08   │  1   │ userjump    │ JML opcode                       │
│ +$09   │  3   │ userUpdate  │ User callback address            │
└─────────────────────────────────────────────────────────────────┘
```

## Entry Points

### Tool Call Table

| Number | Function | Description |
|--------|----------|-------------|
| $0123 | MSBootInit | Initialize at boot |
| $0223 | MSStartUp | Start MIDI Synth |
| $0323 | MSShutDown | Shut down MIDI Synth |
| $0423 | MSVersion | Return version number |
| $0523 | MSReset | Reset MIDI Synth |
| $0623 | MSStatus | Return status |
| $0723 | Reserved | - |
| $0823 | Reserved | - |
| $0923 | SetMIDIChan | Set MIDI channel |
| $0A23 | SetMIDIMode | Set MIDI mode |
| $0B23 | MSNoteOn | Trigger note on |
| $0C23 | MSNoteOff | Trigger note off |
| $0D23 | MSAllNotesOff | Turn all notes off |
| $0E23 | SetRecTrack | Set recording track |
| $0F23 | SetPlayTrack | Set playback track |
| $1023 | TrackToChannel | Map track to channel |
| $1123 | Locate | Set sequencer position |
| $1223 | SetVelComp | Set velocity compensation |
| $1323 | SetMIDIPort | Configure MIDI ports |
| $1423 | MSDefineInst | Define instrument |
| $1523 | MSSynthPlayer | Control sequencer |
| $1623 | MSSetTempo | Set sequencer tempo |
| $1723 | SetUserCallBack | Set callback routine |
| $1823 | MSSysExOut | Send SysEx message |
| $1923 | SetBeat | Set beats per tick |
| $1A23 | MSMIDICmd | Send MIDI command to synth |
| $1B23 | LocateEnd | Get end of sequence |
| $1C23 | MSMerge | Merge sequence buffers |
| $1D23 | MSDeleteTrack | Delete track from buffer |
| $1E23 | SetMetro | Set metronome |
| $1F23 | GetMSData | Get direct page |
| $2023 | CalcTime | Calculate time from measure |
| $2123 | CalcMeasure | Calculate measure from time |
| $2223 | MSSuspend | Suspend tick IRQs |
| $2323 | MSResume | Resume tick IRQs |
| $2423 | SetTuningTable | Set tuning table |
| $2523 | GetTuningTable | Get tuning table |
| $2623 | SeTrackOut | Sequence track output |
| $2723 | StartMIDIDriver | Start MIDI driver |
| $2823 | StopMIDIDriver | Stop MIDI driver |

## Function Reference

### Lifecycle Functions

#### MSBootInit ($0123)
```
MSBootInit()

Inputs:  None
Outputs: A = 0 (no error)
         Carry clear

Initializes MIDI Synth at boot time. Clears cubbyhole
and sets up MIDI input polling vector.
```

#### MSStartUp ($0223)
```
MSStartUp()

Inputs:  None (uses system direct page)
Outputs: A = error code
         Carry set if error

Starts MIDI Synth. Requires Misc Tools and Sound Manager
to be started. Allocates direct page and initializes
the DOC generator.

Errors: NoDPError, NoMemError, MiscToolError, SoundError,
        GenError, errStarted
```

#### MSShutDown ($0323)
```
MSShutDown()

Inputs:  None
Outputs: A = error code
         Carry set if error

Shuts down MIDI Synth, turns off all notes, and releases
resources.
```

#### MSVersion ($0423)
```
MSVersion(): version

Inputs:  None
Outputs: A = version number ($0100)

Returns the MIDI Synth version number.
```

### Instrument Definition

#### MSDefineInst ($1423)
```
MSDefineInst(instNum, instRecPtr)

Inputs:  instNum    - Word: Instrument number (0-15)
         instRecPtr - Long: Pointer to instrument record
Outputs: A = error code
         Carry set if error

Loads an instrument definition into the synthesizer.
Each instrument requires 288 bytes (two 144-byte generator
records).
```

### Note Control

#### MSNoteOn ($0B23)
```
MSNoteOn(instNum, noteNum, velocity)

Inputs:  instNum  - Word: Instrument number (0-15)
         noteNum  - Word: MIDI note number (0-127)
         velocity - Word: Note velocity (0-127)
Outputs: A = error code
         Carry set if error

Triggers a note on the specified instrument.
```

#### MSNoteOff ($0C23)
```
MSNoteOff(instNum, noteNum)

Inputs:  instNum - Word: Instrument number (0-15)
         noteNum - Word: MIDI note number (0-127)
Outputs: A = error code
         Carry set if error

Releases a currently playing note.
```

#### MSAllNotesOff ($0D23)
```
MSAllNotesOff()

Inputs:  None
Outputs: A = error code
         Carry set if error

Turns off all currently playing notes.
```

### MIDI Port Control

#### SetMIDIPort ($1323)
```
SetMIDIPort(inPort, outPort)

Inputs:  inPort  - Word: Input port state (0=disable)
         outPort - Word: Output port state (0=disable)
Outputs: A = error code
         Carry set if error

Enables or disables MIDI input and output on the
configured serial port.
```

#### SetMIDIChan ($0923)
```
SetMIDIChan(channel)

Inputs:  channel - Word: MIDI channel (0-15)
Outputs: A = error code
         Carry set if error

Sets the MIDI channel for receiving and transmitting.
```

#### SetMIDIMode ($0A23)
```
SetMIDIMode(mode)

Inputs:  mode - Word: MIDI mode
Outputs: A = error code
         Carry set if error

Sets the MIDI operating mode.
```

### Sequencer Control

#### MSSynthPlayer ($1523)
```
MSSynthPlayer(command, bufferPtr)

Inputs:  command   - Word: Sequencer command
         bufferPtr - Long: Pointer to sequence buffer
Outputs: A = error code
         Carry set if error

Controls the built-in sequencer. Commands include:
- Play
- Stop
- Record
- Pause
```

#### MSSetTempo ($1623)
```
MSSetTempo(tempo)

Inputs:  tempo - Word: Tempo in BPM
Outputs: A = error code
         Carry set if error

Sets the sequencer tempo in beats per minute.
```

#### SetBeat ($1923)
```
SetBeat(ticksPerBeat)

Inputs:  ticksPerBeat - Word: Ticks per beat
Outputs: A = error code
         Carry set if error

Sets the timing resolution for the sequencer.
```

#### Locate ($1123)
```
Locate(position)

Inputs:  position - Long: Position in ticks
Outputs: A = error code
         Carry set if error

Sets the current sequencer position.
```

#### LocateEnd ($1B23)
```
LocateEnd(bufferPtr): endPosition

Inputs:  bufferPtr - Long: Pointer to sequence buffer
Outputs: A/X = end position in ticks
         Carry set if error

Returns the end position of a sequence.
```

### Track Management

#### SetRecTrack ($0E23)
```
SetRecTrack(track)

Inputs:  track - Word: Track number for recording
Outputs: A = error code
         Carry set if error

Sets which track receives recorded MIDI data.
```

#### SetPlayTrack ($0F23)
```
SetPlayTrack(track)

Inputs:  track - Word: Track number for playback
Outputs: A = error code
         Carry set if error

Sets which track to play back.
```

#### TrackToChannel ($1023)
```
TrackToChannel(track, channel)

Inputs:  track   - Word: Track number
         channel - Word: MIDI channel
Outputs: A = error code
         Carry set if error

Maps a sequence track to a MIDI channel.
```

#### MSDeleteTrack ($1D23)
```
MSDeleteTrack(bufferPtr, track)

Inputs:  bufferPtr - Long: Pointer to sequence buffer
         track     - Word: Track to delete
Outputs: A = error code
         Carry set if error

Removes all events for a track from a sequence buffer.
```

### MIDI Messages

#### MSMIDICmd ($1A23)
```
MSMIDICmd(message)

Inputs:  message - Long: MIDI message
Outputs: A = error code
         Carry set if error

Sends a MIDI command directly to the internal synthesizer.
```

#### MSSysExOut ($1823)
```
MSSysExOut(bufferPtr, length)

Inputs:  bufferPtr - Long: Pointer to SysEx data
         length    - Word: Length of message
Outputs: A = error code
         Carry set if error

Sends a System Exclusive message to the MIDI output.
```

### Timing Functions

#### CalcTime ($2023)
```
CalcTime(measure, beat): time

Inputs:  measure - Word: Measure number
         beat    - Word: Beat within measure
Outputs: A/X = time in ticks
         Carry set if error

Calculates absolute time from measure and beat.
```

#### CalcMeasure ($2123)
```
CalcMeasure(time, measurePtr, beatPtr)

Inputs:  time       - Long: Time in ticks
         measurePtr - Long: Pointer to receive measure
         beatPtr    - Long: Pointer to receive beat
Outputs: Measure and beat stored to pointers
         Carry set if error

Calculates measure and beat from absolute time.
```

### Interrupt Control

#### MSSuspend ($2223)
```
MSSuspend()

Inputs:  None
Outputs: A = error code
         Carry set if error

Suspends tick-based IRQ processing. Use when modifying
timing-sensitive data.
```

#### MSResume ($2323)
```
MSResume()

Inputs:  None
Outputs: A = error code
         Carry set if error

Resumes tick-based IRQ processing after a suspend.
```

### Tuning

#### SetTuningTable ($2423)
```
SetTuningTable(tablePtr)

Inputs:  tablePtr - Long: Pointer to tuning table
Outputs: A = error code
         Carry set if error

Sets a custom tuning table for non-standard temperaments.
```

#### GetTuningTable ($2523)
```
GetTuningTable(bufferPtr)

Inputs:  bufferPtr - Long: Pointer to receive table
Outputs: Tuning table copied to buffer
         Carry set if error

Retrieves the current tuning table.
```

### Utility Functions

#### SetVelComp ($1223)
```
SetVelComp(compensation)

Inputs:  compensation - Word: Velocity compensation value
Outputs: A = error code
         Carry set if error

Sets velocity compensation for dynamics control.
```

#### SetMetro ($1E23)
```
SetMetro(enabled, noteNum)

Inputs:  enabled - Word: Metronome on/off
         noteNum - Word: Metronome note number
Outputs: A = error code
         Carry set if error

Configures the built-in metronome.
```

#### SetUserCallBack ($1723)
```
SetUserCallBack(callbackPtr)

Inputs:  callbackPtr - Long: Pointer to callback routine
Outputs: A = error code
         Carry set if error

Sets a user callback routine that is called during
sequencer updates.
```

#### GetMSData ($1F23)
```
GetMSData(): directPage

Inputs:  None
Outputs: A = direct page address

Returns the MIDI Synth direct page address for
advanced access to internal state.
```

### MIDI Driver Control

#### StartMIDIDriver ($2723)
```
StartMIDIDriver(port)

Inputs:  port - Word: Serial port (1 or 2)
Outputs: A = error code
         Carry set if error

Starts the MIDI driver on the specified serial port.
```

#### StopMIDIDriver ($2823)
```
StopMIDIDriver()

Inputs:  None
Outputs: A = error code
         Carry set if error

Stops the MIDI driver and releases the serial port.
```

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $2301 | errStarted | MIDI Synth already started |
| $2302 | errNotStarted | MIDI Synth not started |
| $2303 | NoDPError | Cannot allocate direct page |
| $2304 | NoMemError | Cannot allocate memory |
| $2305 | MiscToolError | Misc Tools not started |
| $2306 | SoundError | Sound Manager not started |
| $2307 | GenError | Generator in use |
| $2308 | IllegalPort | Invalid MIDI port |
| $2309 | SlotBusy | Serial port is busy |
| $230A | RangeError | Parameter out of range |
| $230B | MQFull | MIDI message queue full |
| $230C | RecBufFull | Record buffer full |
| $230D | MIDIoutOff | MIDI output not enabled |
| $230E | MessageError | SysEx format error |
| $230F | MIDIBufFull | MIDI output buffer full |
| $2310 | noMIDIDriver | MIDI driver not set |
| $2311 | DriverAlreadySet | MIDI driver already running |
| $2380 | miDevNotAvail | Device not available |
| $2381 | miDevSlotBusy | Slot already in use |
| $2382 | miDevBusy | Device already in use |
| $2384 | miDevNoConnect | No MIDI connection |
| $2386 | miDevVersion | Incompatible ROM version |
| $2387 | miIRQError | Conflicting IRQ handler |

## Implementation Notes

### DOC Integration

MIDI Synth uses the Ensoniq DOC (Digital Oscillator Chip) through the Sound Manager. It manages oscillator allocation and envelope generation for polyphonic synthesis.

### Serial Port Usage

MIDI communication uses either the modem or printer serial port at 31.25K baud. The tool handles interrupt-driven I/O for both input and output.

### Instrument Organization

- 16 instrument slots (0-15)
- Each instrument has 2 generators
- Each generator has 8 oscillator configurations
- Multi-sample support via TopKey boundaries

### Envelope Stages

The 7-stage envelope provides:
1. Attack (0 → Vatk)
2. Decay 1 (Vatk → Vd1)
3. Decay 2 (Vd1 → Vd2)
4. Decay 3 (Vd2 → Sus)
5. Sustain (hold at Sus)
6. Release 1 (Sus → Vr1)
7. Release 2 (Vr1 → Vr2)
8. Release 3 (Vr2 → 0)

## Version History

| Version | Date | Changes |
|---------|------|---------|
| $0100 | 1992 | System 6.0.1 release |

## See Also

- Sound Manager ($08) - DOC chip access
- Note Synthesizer ($19) - Simple synthesis
- Note Sequencer ($1A) - Basic sequencing

## Source Files

| File | Description |
|------|-------------|
| `MIDISynth.aii` | Main entry points, lifecycle |
| `ToolCalls.aii` | Tool call implementations |
| `Midi.Control.aii` | MIDI port control |
| `Midi.Driver.aii` | Serial port driver |
| `NoteOn.aii` | Note on processing |
| `NoteOff.aii` | Note off processing |
| `Update.aii` | IRQ update routines |
| `Buffer.aii` | Sequence buffer management |
| `Tables.aii` | Frequency/tuning tables |
| `ns.equ` | Equates and constants |
| `Note.Macros` | Assembly macros |

---
*Last Updated: 2026-02-01*
*MIDI Synth Tool Documentation*
