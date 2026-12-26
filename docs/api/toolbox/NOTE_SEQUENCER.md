# Note Sequencer Component Documentation

## Overview

| Property | Value |
|----------|-------|
| Component | Note Sequencer |
| Tool Number | $1A |
| Location | Bank $FD |
| ROM Versions | ROM01, ROM3 |

## Historical Context: Computer Music Sequencing

### The Tracker Era

Before MIDI sequencers, computer music was extremely limited:

```
Early Computer Music (Pre-1983):
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   Apple II (1977): BASIC Music                                      │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │  10 FOR I = 1 TO 100                                        │   │
│   │  20 POKE 49200, 0: REM Toggle speaker                       │   │
│   │  30 FOR J = 1 TO 50: NEXT J: REM Delay = frequency          │   │
│   │  40 NEXT I                                                  │   │
│   │                                                             │   │
│   │  Problems:                                                  │   │
│   │  • CPU fully occupied during playback                       │   │
│   │  • Can't run other code while music plays                   │   │
│   │  • One voice only (speaker clicks)                          │   │
│   │  • No standard format - every program different             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   Commodore 64 (1982): SID Chip + Custom Players                    │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │  Each game/demo wrote its own music player                  │   │
│   │  No standardization between programs                        │   │
│   │  "Tracker" format eventually emerged from Amiga (1987)      │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

### MIDI Changes Everything (1983)

```
MIDI Revolution:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   MIDI (Musical Instrument Digital Interface):                      │
│   • Industry standard for music communication                       │
│   • 31.25 kbaud serial protocol                                     │
│   • Note On/Off, velocity, pitch bend, program change               │
│   • Multiple channels (16) over one cable                           │
│                                                                     │
│   Professional MIDI Sequencers:                                     │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   Sequence = Time-ordered list of MIDI events              │   │
│   │                                                             │   │
│   │   Time 0:     Note C4 On,  Channel 1, Velocity 100         │   │
│   │   Time 480:   Note E4 On,  Channel 1, Velocity 80          │   │
│   │   Time 480:   Note C4 Off, Channel 1                       │   │
│   │   Time 960:   Note G4 On,  Channel 1, Velocity 90          │   │
│   │   Time 960:   Note E4 Off, Channel 1                       │   │
│   │   ...                                                       │   │
│   │                                                             │   │
│   │   Sequencer plays events at their scheduled times          │   │
│   │   Can control external synthesizers via MIDI cable         │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

### The Apple IIGS Approach

The IIGS Note Sequencer bridges both worlds:

```
Note Sequencer Architecture:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│                        ┌─────────────────────┐                      │
│                        │  Note Sequencer     │                      │
│                        │  (Tool $1A)         │                      │
│                        └─────────┬───────────┘                      │
│                                  │                                  │
│           ┌──────────────────────┼──────────────────────┐           │
│           │                      │                      │           │
│           ▼                      ▼                      ▼           │
│   ┌───────────────┐     ┌───────────────┐     ┌───────────────┐    │
│   │ Note Synth    │     │  MIDI Tools   │     │ (Future)      │    │
│   │ (Tool $19)    │     │  (Tool $20)   │     │               │    │
│   │               │     │               │     │               │    │
│   │ Internal DOC  │     │ External MIDI │     │ Other output  │    │
│   │ chip playback │     │ devices       │     │               │    │
│   └───────────────┘     └───────────────┘     └───────────────┘    │
│           │                      │                                  │
│           ▼                      ▼                                  │
│   ┌───────────────┐     ┌───────────────┐                          │
│   │  Ensoniq DOC  │     │  MIDI Port    │                          │
│   │  (Internal)   │     │  (Optional)   │                          │
│   └───────────────┘     └───────────────┘                          │
│                                                                     │
│   Key Innovation: Same sequence data works for both!               │
│   • StartUp with mode bit 15 = 0: Use Note Synthesizer             │
│   • StartUp with mode bit 15 = 1: Use MIDI Tools                   │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

### Why Async vs Sync Modes?

```
Playback Mode Comparison:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   ASYNCHRONOUS MODE (mode = 0):                                     │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   Application                     Sequencer                 │   │
│   │   ┌─────────┐                    ┌─────────┐                │   │
│   │   │ Drawing │                    │ Playing │                │   │
│   │   │ Input   │  ←── parallel ──→  │ Music   │                │   │
│   │   │ UI      │                    │ via IRQ │                │   │
│   │   └─────────┘                    └─────────┘                │   │
│   │                                                             │   │
│   │   VBL Interrupt fires at 60 Hz                              │   │
│   │   Sequencer checks time, plays pending notes                │   │
│   │   Application continues uninterrupted                       │   │
│   │                                                             │   │
│   │   Best for: Games, productivity apps, background music      │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   SYNCHRONOUS MODE (mode = 1):                                      │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   Application Loop:                                         │   │
│   │   ┌─────────────────────────────────────────────────────┐   │   │
│   │   │  REPEAT:                                            │   │   │
│   │   │    _StepSeq         ; Play next event               │   │   │
│   │   │    UpdateGraphics   ; Draw next animation frame     │   │   │
│   │   │    WaitForSync      ; Wait for timing               │   │   │
│   │   │  UNTIL done                                         │   │   │
│   │   └─────────────────────────────────────────────────────┘   │   │
│   │                                                             │   │
│   │   Application controls exact timing                         │   │
│   │   Music stays in sync with animation                        │   │
│   │                                                             │   │
│   │   Best for: Demos, intros, tightly synchronized A/V        │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

## Purpose

The Note Sequencer provides MIDI-style sequence playback:
- Sequence playback with tempo control
- Multi-track playback with pattern nesting (up to 12 levels)
- Instrument assignment per track
- MIDI output support
- Synchronous and asynchronous playback modes
- Relative and absolute sequence addressing

## Architecture

### Sequence Structure

Sequences are organized hierarchically:
- **Sequence**: Top-level container
- **Phrases**: Collections of patterns
- **Patterns**: Collections of sequence items
- Patterns can be nested up to 12 levels deep

```
Hierarchical Sequence Model:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   SEQUENCE (Top Level)                                              │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   Header: Tempo, Time Signature, Track Count                │   │
│   │                                                             │   │
│   │   PHRASE 0: Intro                                           │   │
│   │   ├── Pattern A: Drums                                      │   │
│   │   │   ├── Note C2, time 0                                   │   │
│   │   │   ├── Note D2, time 240                                 │   │
│   │   │   └── ...                                               │   │
│   │   └── Pattern B: Bass                                       │   │
│   │       ├── Note C1, time 0                                   │   │
│   │       └── ...                                               │   │
│   │                                                             │   │
│   │   PHRASE 1: Verse (plays 2x)                                │   │
│   │   ├── Pattern C: Melody                                     │   │
│   │   └── Pattern D: Harmony                                    │   │
│   │                                                             │   │
│   │   PHRASE 2: Chorus                                          │   │
│   │   └── Pattern E: Full arrangement                           │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   Nesting (up to 12 levels):                                        │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │   Pattern X                                                 │   │
│   │   ├── Note...                                               │   │
│   │   ├── CALL Pattern Y                                        │   │
│   │   │   ├── Note...                                           │   │
│   │   │   ├── CALL Pattern Z    ← Nested pattern               │   │
│   │   │   │   └── Note...                                       │   │
│   │   │   └── RETURN                                            │   │
│   │   └── RETURN                                                │   │
│   │                                                             │   │
│   │   This allows reusing patterns (like subroutines in code)   │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

### Playback Modes

| Mode | Value | Description |
|------|-------|-------------|
| Async | 0 | Asynchronous playback (interrupt-driven) |
| Sync | 1 | Synchronous playback (application-driven) |

```
Mode Selection at Startup:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   Mode Word: $MXXX where M = MIDI flag, XXX = sync mode             │
│                                                                     │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │  Bit 15  │  Bits 0-14  │  Result                           │   │
│   ├──────────┼─────────────┼────────────────────────────────────┤   │
│   │    0     │    $0000    │  Async, Note Synthesizer output    │   │
│   │    0     │    $0001    │  Sync, Note Synthesizer output     │   │
│   │    1     │    $0000    │  Async, MIDI Tools output          │   │
│   │    1     │    $0001    │  Sync, MIDI Tools output           │   │
│   └──────────┴─────────────┴────────────────────────────────────┘   │
│                                                                     │
│   Common Usage:                                                     │
│   • $0000: Games - async internal sound                             │
│   • $8000: MIDI studio - async external synth                       │
│   • $0001: Demos - sync with graphics                               │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

### Sequence Item Types

The sequencer processes various MIDI-style events:

```
Sequence Item Format:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   Each item in a sequence:                                          │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │  +$00: Delta Time (variable length)                         │   │
│   │  +$xx: Command Byte + Parameters                            │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   NOTE EVENTS (most common):                                        │
│   ┌──────────┬────────────────────────────────────────────────────┐ │
│   │ $9n      │ Note On - Channel n, Note#, Velocity              │ │
│   │ $8n      │ Note Off - Channel n, Note#, Velocity (or 0)      │ │
│   └──────────┴────────────────────────────────────────────────────┘ │
│                                                                     │
│   CONTROL EVENTS:                                                   │
│   ┌──────────┬────────────────────────────────────────────────────┐ │
│   │ $Cn      │ Program Change - Channel n, Program#              │ │
│   │ $En      │ Pitch Bend - Channel n, LSB, MSB                  │ │
│   │ $Bn      │ Control Change - Channel n, CC#, Value            │ │
│   │ $Dn      │ Channel Pressure - Channel n, Pressure            │ │
│   │ $An      │ Poly Key Pressure - Channel n, Note#, Pressure    │ │
│   └──────────┴────────────────────────────────────────────────────┘ │
│                                                                     │
│   SEQUENCER META EVENTS:                                            │
│   ┌──────────┬────────────────────────────────────────────────────┐ │
│   │ $FF $51  │ Tempo Change - 3 bytes (microseconds per beat)    │ │
│   │ $FF $2F  │ End of Track                                      │ │
│   │ (custom) │ Jump/Loop - Pattern pointer                       │ │
│   │ (custom) │ Call/Return - Nested pattern                      │ │
│   └──────────┴────────────────────────────────────────────────────┘ │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

### Timing Model

```
Sequencer Timing:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   Time Units:                                                       │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   Sequence Time = Accumulated delta times                   │   │
│   │                                                             │   │
│   │   At startup, you specify:                                  │   │
│   │   • UpdateRate: How often sequencer checks (e.g., 500=200Hz)│   │
│   │   • Increment: Time units added per tick                    │   │
│   │                                                             │   │
│   │   Example: UpdateRate=500, Increment=256                    │   │
│   │            Sequence time advances 256 units every 5ms       │   │
│   │            So 256 units = 5ms                               │   │
│   │            480 units (standard quarter note) = ~9.4ms       │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   Delta Time Encoding:                                              │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   Variable-length quantity (like MIDI):                     │   │
│   │   • Bytes with bit 7 set: more bytes follow                 │   │
│   │   • Byte with bit 7 clear: last byte                        │   │
│   │                                                             │   │
│   │   Example: 480 = $E0 $03 (two bytes)                        │   │
│   │   • $E0 = 1110 0000 → value = 0x60, continue               │   │
│   │   • $03 = 0000 0011 → value = 0x03, done                   │   │
│   │   • Total = (0x60 << 7) | 0x03 = 0x1E0 = 480               │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

## Function Reference

### Initialization

| Function | Number | Description |
|----------|--------|-------------|
| SeqBootInit | $011A | Boot-time initialization |
| SeqStartUp | $021A | Start Note Sequencer |
| SeqShutDown | $031A | Shut down Note Sequencer |
| SeqVersion | $041A | Get version number |
| SeqReset | $051A | Reset Note Sequencer |
| SeqStatus | $061A | Get status (active flag) |

### Increment Control

| Function | Number | Description |
|----------|--------|-------------|
| SetIncrement | $091A | Set time increment |
| ClearIncrement | $0A1A | Clear time increment |

### Timing and Position

| Function | Number | Description |
|----------|--------|-------------|
| GetTimer | $0B1A | Get current sequence time |
| GetLoc | $0C1A | Get position in sequence |

### Note Control

| Function | Number | Description |
|----------|--------|-------------|
| SeqAllNotesOff | $0D1A | Turn all notes off |

### Track and Instrument

| Function | Number | Description |
|----------|--------|-------------|
| SetTrkInfo | $0E1A | Set up track info |
| SetInst | $121A | Set instrument table |

### Playback Control

| Function | Number | Description |
|----------|--------|-------------|
| StartSeq | $0F1A | Start sequence playback |
| StepSeq | $101A | Play next sequence item |
| StopSeq | $111A | Stop sequence playback |
| StartInt | $131A | Start NS interrupt |
| StopInt | $141A | Stop NS interrupt |
| StartSeqRel | $151A | Start relative sequence playback |

## Function Details

### SeqStartUp ($021A)

```
Stack Frame:
         ┌─────────────────────┐
  SP+00  │   Increment         │  Time units per tick
  SP+02  │   UpdateRate        │  Timer rate (500 = 200Hz)
  SP+04  │   Mode              │  Bit 15: MIDI, Bit 0: Sync
  SP+06  │   DirectPage        │  Base of 3-page direct page
         └─────────────────────┘
         Total: 8 bytes of parameters

Output: Accumulator = Error code
```

Starts the Note Sequencer. Requires 3 pages of direct page:
- 1 page for Sound Tools/Note Synthesizer
- 2 pages for Sequencer

```
Direct Page Layout:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   DirectPage+$0000: Sound/Note Synth workspace (256 bytes)          │
│   DirectPage+$0100: Sequencer page 1 (256 bytes)                    │
│   DirectPage+$0200: Sequencer page 2 (256 bytes)                    │
│                                                                     │
│   Total: 768 bytes ($0300) of direct page required                  │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘

Mode Word:
┌─────────────────────────────────────────────────────────────────────┐
│  Bit │ Meaning                                                      │
├──────┼──────────────────────────────────────────────────────────────┤
│  15  │ Output: 0 = Note Synthesizer, 1 = MIDI Tools                 │
│  0   │ Sync:   0 = Asynchronous (IRQ), 1 = Synchronous              │
└──────┴──────────────────────────────────────────────────────────────┘
```

### StartSeq ($0F1A)

```
Stack Frame:
         ┌─────────────────────┐
  SP+00  │ CompRoutine (low)   │  Completion callback (or 0)
  SP+02  │ CompRoutine (high)  │
  SP+04  │ SequencePtr (low)   │  Pointer to sequence data
  SP+06  │ SequencePtr (high)  │
         └─────────────────────┘
         Total: 8 bytes of parameters

Output: Accumulator = Error code
```

Starts playback of a sequence. The completion routine is called when the sequence ends.

```
Completion Routine:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   Called with: JSL CompletionRoutine                                │
│   At entry:    Interrupts may be disabled                           │
│   Must:        Preserve all registers, RTL when done                │
│                                                                     │
│   Typical uses:                                                     │
│   • Set a flag indicating sequence complete                         │
│   • Start another sequence (chain playback)                         │
│   • Post an event to the application's event queue                  │
│                                                                     │
│   WARNING: Keep completion routine SHORT!                           │
│            Called from interrupt context in async mode              │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

### StartSeqRel ($151A)

```
Stack Frame:
         ┌─────────────────────┐
  SP+00  │ CompRoutine (low)   │  Completion callback (or 0)
  SP+02  │ CompRoutine (high)  │
  SP+04  │ SequencePtr (low)   │  Pointer to sequence data
  SP+06  │ SequencePtr (high)  │
         └─────────────────────┘
         Total: 8 bytes of parameters

Output: Accumulator = Error code
```

Like StartSeq but uses relative addressing within the sequence data. Pattern pointers are interpreted as offsets from the start of the sequence, not absolute addresses.

```
Relative vs Absolute Addressing:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   ABSOLUTE (StartSeq):                                              │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │   Pattern pointer $02/8000 → Address $02/8000 in memory     │   │
│   │   Sequence data must be at fixed address                    │   │
│   │   Cannot relocate sequence after assembly                   │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   RELATIVE (StartSeqRel):                                           │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │   Sequence at $02/5000                                      │   │
│   │   Pattern offset $1000 → Address $02/5000 + $1000 = $02/6000│   │
│   │   Sequence can be loaded anywhere in memory                 │   │
│   │   Just load and play - no relocation needed                 │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   Relative mode added October 1988 for easier resource loading     │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

### StepSeq ($101A)

```
Stack Frame:
         ┌─────────────────────┐
  SP+00  │    (empty)          │  No input parameters
         └─────────────────────┘

Output: Accumulator = Error code
```

In synchronous mode, plays the next item in the sequence. Call repeatedly to advance playback.

```
Synchronous Playback Loop:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   ; Initialize with sync mode                                       │
│   PushWord #256           ; Increment                               │
│   PushWord #500           ; UpdateRate                              │
│   PushWord #$0001         ; Mode = sync, internal                   │
│   PushWord MyDP           ; Direct page                             │
│   _SeqStartUp                                                       │
│                                                                     │
│   ; Start sequence                                                  │
│   PushLong #0             ; No completion routine                   │
│   PushLong #MySeq         ; Sequence pointer                        │
│   _StartSeq                                                         │
│                                                                     │
│   ; Main loop                                                       │
│   @loop:                                                            │
│       _StepSeq            ; Process next event(s)                   │
│       bcs @done           ; Carry set = sequence ended              │
│                                                                     │
│       jsr UpdateGraphics  ; Do frame work                           │
│       jsr WaitVBL         ; Sync to display                         │
│       bra @loop                                                     │
│                                                                     │
│   @done:                                                            │
│       _SeqShutDown                                                  │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

### StopSeq ($111A)

```
Stack Frame:
         ┌─────────────────────┐
  SP+00  │    (empty)          │  No input parameters
         └─────────────────────┘

Output: Accumulator = Error code
```

Stops sequence playback. Notes currently playing continue through their release envelope (not abruptly cut off).

### GetTimer ($0B1A)

```
Stack Frame:
         ┌─────────────────────┐
  SP+00  │   ResultSpace (low) │  Space for time (long)
  SP+02  │   ResultSpace (high)│
         └─────────────────────┘
         Total: 4 bytes of parameters

Output: Stack - CurrentTime (long) - accumulated sequence time
        Accumulator = Error code
```

Returns the current playback time in the sequence. Useful for progress displays or synchronized effects.

### GetLoc ($0C1A)

```
Stack Frame:
         ┌─────────────────────┐
  SP+00  │   LocRecPtr (low)   │  Pointer to 6-byte buffer
  SP+02  │   LocRecPtr (high)  │
         └─────────────────────┘
         Total: 4 bytes of parameters

Output: LocRec filled with current position
        Accumulator = Error code
```

Gets the current position in the sequence (phrase, pattern, nesting level).

### SetInst ($121A)

```
Stack Frame:
         ┌─────────────────────┐
  SP+00  │ InstTablePtr (low)  │  Pointer to 64-byte table
  SP+02  │ InstTablePtr (high) │
         └─────────────────────┘
         Total: 4 bytes of parameters

Output: Accumulator = Error code
```

Sets the instrument table used for mapping sequence channels to instruments. Table is 16 long pointers to Note Synthesizer instrument records.

### SetTrkInfo ($0E1A)

```
Stack Frame:
         ┌─────────────────────┐
  SP+00  │ TrackInfoPtr (low)  │  Pointer to track info
  SP+02  │ TrackInfoPtr (high) │
         └─────────────────────┘
         Total: 4 bytes of parameters

Output: Accumulator = Error code
```

Sets up track information for the sequence (enable flags, volumes, pans, transpose).

## Data Structures

### LocRec (Location Record)

```
LocRec Structure (6 bytes):
┌────────────────────────────────────────────────────────────────────┐
│  Offset   │ Size │ Name          │ Description                    │
├───────────┼──────┼───────────────┼────────────────────────────────┤
│  +$00     │  2   │ curPhraseItem │ Current phrase item index      │
│  +$02     │  2   │ curPattItem   │ Current pattern item index     │
│  +$04     │  2   │ curLevel      │ Current nesting level (0-11)   │
├───────────┴──────┴───────────────┴────────────────────────────────┤
│  Total Size: 6 bytes                                              │
└────────────────────────────────────────────────────────────────────┘

Usage:
┌─────────────────────────────────────────────────────────────────┐
│  ; Get current position for later resume                       │
│  PushLong #MyLocRec                                             │
│  _GetLoc                                                        │
│  ; MyLocRec now contains position                               │
│                                                                 │
│  ; Later: use position to create "bookmark" or progress bar    │
│  lda MyLocRec+4        ; Get nesting level                      │
│  ; If level > 0, we're in a nested pattern                      │
└─────────────────────────────────────────────────────────────────┘
```

| Offset | Size | Name | Description |
|--------|------|------|-------------|
| $00 | 2 | curPhraseItem | Current phrase item index |
| $02 | 2 | curPattItem | Current pattern item index |
| $04 | 2 | curLevel | Current nesting level |

### Instrument Table

```
Instrument Table Format:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   Array of instrument pointers, indexed by channel (0-15):          │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │  +$00: Instrument 0 pointer (long)  → Channel 0 instrument  │   │
│   │  +$04: Instrument 1 pointer (long)  → Channel 1 instrument  │   │
│   │  +$08: Instrument 2 pointer (long)  → Channel 2 instrument  │   │
│   │  ...                                                        │   │
│   │  +$3C: Instrument 15 pointer (long) → Channel 15 instrument │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   Each pointer references a Note Synthesizer instrument record      │
│   (see Note Synthesizer documentation for instrument format)        │
│                                                                     │
│   When sequence plays "Note On channel 3":                          │
│   1. Look up InstrumentTable[3]                                     │
│   2. Pass instrument to Note Synthesizer                            │
│   3. Play note with that instrument's waveform/envelope             │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

### Track Info Structure

```
TrackInfo Format:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   Per-track settings for multi-track sequences:                     │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │  +$00: Track enable flags (word) - bit per track            │   │
│   │  +$02: Volume array (16 bytes) - per-channel volume         │   │
│   │  +$12: Pan array (16 bytes) - per-channel pan (if stereo)   │   │
│   │  +$22: Transpose array (16 bytes) - per-channel transpose   │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   Track enable allows muting individual parts:                      │
│   • Bit 0 set = Channel 0 plays                                     │
│   • Bit 0 clear = Channel 0 muted                                   │
│   Useful for "karaoke" style playback (mute melody track)           │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

### Pattern Stack (Internal)

```
Nesting Stack (12 levels):
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   When pattern CALLs another pattern:                               │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   Level 0: ┌─────────────────────────────────────────────┐  │   │
│   │            │ Return Address: $02/4500 (Pattern A +$50)   │  │   │
│   │            └─────────────────────────────────────────────┘  │   │
│   │            Currently playing Pattern B                      │   │
│   │                                                             │   │
│   │   Level 1: ┌─────────────────────────────────────────────┐  │   │
│   │            │ Return Address: $02/4800 (Pattern B +$30)   │  │   │
│   │            └─────────────────────────────────────────────┘  │   │
│   │            Currently playing Pattern C                      │   │
│   │                                                             │   │
│   │   ... up to 12 levels deep                                  │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   On RETURN: Pop return address, resume parent pattern              │
│                                                                     │
│   Error $1A02 (noRoomErr) if CALL would exceed 12 levels           │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $0000 | noError | No error |
| $1A00 | noRoomMidiErr | No room in MIDI buffer |
| $1A01 | noCommandErr | Unknown sequence item command |
| $1A02 | noRoomErr | Sequence nested more than 12 levels |
| $1A03 | startedErr | Note Sequencer already started |
| $1A04 | noNoteErr | Can't find note to turn off |
| $1A05 | noStartErr | Note Sequencer not started |
| $1A06 | instBndsErr | Instrument number out of range |
| $1A07 | nsWrongVer | Incompatible Note Synthesizer version |

## Version

Note Sequencer version $0104 (1.04). Requires Note Synthesizer version $0103 or later (for MIDI polling support).

## Usage Example

```asm
; Start Note Sequencer
        PushWord MyDirectPage       ; Direct page
        PushWord #$8000             ; Mode: async + MIDI
        PushWord #500               ; Update rate (200Hz)
        PushWord #256               ; Increment
        _SeqStartUp
        bcs @error

; Set up instruments
        PushLong #InstrumentTable
        _SetInst

; Start sequence playback
        PushLong #MySequence        ; Sequence data
        PushLong #SeqComplete       ; Completion callback
        _StartSeq
        bcs @error

; ... sequence plays via interrupts ...

; Stop playback
        _StopSeq

; Shutdown
        _SeqShutDown
```

## Cross-References

### Tools Used

| Target | Purpose |
|--------|---------|
| Note Synthesizer ($19) | Note playback |
| Sound Manager ($08) | DOC chip access |
| MIDI Tools ($20) | Optional MIDI output |

### Related Tools

- Note Synthesizer ($19) - Low-level note control
- MIDI Synth ($1D) - MIDI-based synthesis
- Sound Manager ($08) - Direct DOC access

---
*Documentation Version: 2.0*
