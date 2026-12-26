# Note Synthesizer Component Documentation

## Overview

| Property | Value |
|----------|-------|
| Component | Note Synthesizer |
| Tool Number | $19 |
| Location | Bank $FD |
| ROM Versions | ROM01, ROM3 |

## Historical Context: Music Synthesis on Personal Computers

### The 8-Bit Audio Landscape (1977-1986)

Before the Apple IIGS, personal computer sound was primitive:

```
Computer Audio Comparison (1985):
┌─────────────────────────────────────────────────────────────────────────┐
│                        SOUND CAPABILITIES                               │
│                                                                         │
│  IBM PC (1981):                                                         │
│  ┌─────────────────────────────────────────────────────────────────┐   │
│  │  PC Speaker: 1 channel, square wave only, no volume control      │   │
│  │  Sound: BEEP! BOOP! (that's it)                                  │   │
│  │  Music: Technically possible but painful                          │   │
│  └─────────────────────────────────────────────────────────────────┘   │
│                                                                         │
│  Commodore 64 (1982):                                                   │
│  ┌─────────────────────────────────────────────────────────────────┐   │
│  │  SID 6581: 3 voices, 4 waveforms each, filter, ring mod         │   │
│  │  Revolutionary for its time - dedicated music chip               │   │
│  │  Still limited: 3 voices, no samples                             │   │
│  └─────────────────────────────────────────────────────────────────┘   │
│                                                                         │
│  Apple II/IIe (1977-1983):                                              │
│  ┌─────────────────────────────────────────────────────────────────┐   │
│  │  1-bit speaker: Toggle bit = crude waveforms                      │   │
│  │  MockingBoard: Add-on card with AY-3-8910 (3 voices)             │   │
│  │  Music required 100% CPU attention (no background audio)          │   │
│  └─────────────────────────────────────────────────────────────────┘   │
│                                                                         │
│  Apple IIGS (1986):                                                     │
│  ┌─────────────────────────────────────────────────────────────────┐   │
│  │  Ensoniq 5503 DOC: 32 oscillators, 64KB wavetable RAM           │   │
│  │  Professional-quality sampled sound synthesis                     │   │
│  │  Same chip family as Ensoniq Mirage sampler ($1695 keyboard)     │   │
│  │  Background audio via interrupt-driven updates                    │   │
│  └─────────────────────────────────────────────────────────────────┘   │
└─────────────────────────────────────────────────────────────────────────┘
```

### Why Wavetable Synthesis?

```
Sound Generation Methods:
┌─────────────────────────────────────────────────────────────────────────┐
│                      SYNTHESIS TECHNIQUES                               │
│                                                                         │
│  1. SIMPLE WAVEFORMS (SID, AY-3-8910):                                 │
│     ┌──────────────────────────────────────────┐                       │
│     │  Square: ▄▀▄▀▄▀▄▀  Sawtooth: /|/|/|/|   │                       │
│     │  Triangle: /\/\/\  Noise: ░▒▓░▒▓░▒▓     │                       │
│     │                                          │                       │
│     │  Pros: Simple hardware, infinite sustain │                       │
│     │  Cons: Sounds "electronic", not natural  │                       │
│     └──────────────────────────────────────────┘                       │
│                                                                         │
│  2. FM SYNTHESIS (Yamaha OPL/DX7):                                     │
│     ┌──────────────────────────────────────────┐                       │
│     │  Modulate one oscillator with another    │                       │
│     │  Complex harmonics from simple waves      │                       │
│     │                                          │                       │
│     │  Pros: Rich sounds, no memory needed     │                       │
│     │  Cons: Hard to program, still synthetic  │                       │
│     └──────────────────────────────────────────┘                       │
│                                                                         │
│  3. WAVETABLE/SAMPLE PLAYBACK (DOC 5503):                              │
│     ┌──────────────────────────────────────────┐                       │
│     │  Store actual recorded sound samples     │                       │
│     │  Play back at different speeds = pitch   │                       │
│     │                                          │                       │
│     │  Piano sample ──► Pitch shift ──► Piano! │                       │
│     │                                          │                       │
│     │  Pros: Natural sound, any instrument     │                       │
│     │  Cons: Needs RAM, looping artifacts      │                       │
│     └──────────────────────────────────────────┘                       │
│                                                                         │
│  The DOC 5503 made the IIGS sound like a $10,000 sampler on a         │
│  $999 home computer - this was revolutionary in 1986.                   │
└─────────────────────────────────────────────────────────────────────────┘
```

### The Note Synthesizer's Role

The Note Synthesizer provides a high-level musical interface atop the DOC chip:

```
Abstraction Layers:
┌─────────────────────────────────────────────────────────────────────────┐
│                        SOFTWARE ARCHITECTURE                            │
│                                                                         │
│  ┌─────────────────────────────────────────────────────────────────┐   │
│  │                    APPLICATION LAYER                             │   │
│  │   "Play middle C on piano at velocity 100"                       │   │
│  │   NoteOn(generator, key=60, velocity=100, instrument=Piano)     │   │
│  └─────────────────────────────────────────────────────────────────┘   │
│                              │                                          │
│                              ▼                                          │
│  ┌─────────────────────────────────────────────────────────────────┐   │
│  │                  NOTE SYNTHESIZER ($19)                          │   │
│  │  • MIDI note number → DOC frequency calculation                  │   │
│  │  • Velocity → volume scaling                                     │   │
│  │  • Instrument → waveform selection + envelope                    │   │
│  │  • Generator allocation with priority stealing                   │   │
│  │  • Envelope processing at 200Hz (ADSR)                          │   │
│  └─────────────────────────────────────────────────────────────────┘   │
│                              │                                          │
│                              ▼                                          │
│  ┌─────────────────────────────────────────────────────────────────┐   │
│  │                    SOUND MANAGER ($08)                           │   │
│  │  • DOC register access                                           │   │
│  │  • DOC RAM read/write                                            │   │
│  │  • Oscillator control                                            │   │
│  │  • Interrupt handling                                            │   │
│  └─────────────────────────────────────────────────────────────────┘   │
│                              │                                          │
│                              ▼                                          │
│  ┌─────────────────────────────────────────────────────────────────┐   │
│  │                    ENSONIQ DOC 5503                              │   │
│  │  • 32 oscillators (16 stereo pairs)                              │   │
│  │  • 64KB wavetable RAM                                            │   │
│  │  • 8-bit samples at up to 32 KHz                                 │   │
│  │  • Hardware envelope? No - software only                         │   │
│  └─────────────────────────────────────────────────────────────────┘   │
│                              │                                          │
│                              ▼                                          │
│  ┌─────────────────────────────────────────────────────────────────┐   │
│  │                      ANALOG OUTPUT                               │   │
│  │  Stereo DAC → Amplifier → Speakers                               │   │
│  └─────────────────────────────────────────────────────────────────┘   │
└─────────────────────────────────────────────────────────────────────────┘
```

## Purpose

The Note Synthesizer provides high-level music synthesis for the Apple IIGS Ensoniq DOC chip:
- MIDI-style note on/off commands with velocity
- Automatic generator (voice) allocation with priority-based stealing
- Frequency calculation from MIDI note numbers (0-127)
- Multi-segment envelope control (attack, decay, sustain, release)
- Waveform and instrument management
- User update callbacks for custom synthesis
- Default update rate: 200Hz (5ms intervals)

## Architecture

### Generator Management

The DOC has 32 oscillators, but they work in pairs for stereo, leaving 15 usable "generators":

```
Generator to Oscillator Mapping:
┌─────────────────────────────────────────────────────────────────────────┐
│                        DOC 5503 OSCILLATORS                             │
│                                                                         │
│  Generator  Osc A (L)  Osc B (R)   Purpose                             │
│  ─────────  ─────────  ─────────   ───────────────────────────         │
│     0          0          1        Available for notes                  │
│     1          2          3        Available for notes                  │
│     2          4          5        Available for notes                  │
│     3          6          7        Available for notes                  │
│     4          8          9        Available for notes                  │
│     5         10         11        Available for notes                  │
│     6         12         13        Available for notes                  │
│     7         14         15        Available for notes                  │
│     8         16         17        Available for notes                  │
│     9         18         19        Available for notes                  │
│    10         20         21        Available for notes                  │
│    11         22         23        Available for notes                  │
│    12         24         25        Available for notes                  │
│    13         26         27        Available for notes                  │
│    14         28         29        RESERVED - timing interrupts         │
│   (15)       (30)       (31)       (Not used by Note Synth)            │
│                                                                         │
│  Each generator provides stereo output via paired oscillators           │
└─────────────────────────────────────────────────────────────────────────┘
```

### Priority-Based Voice Stealing

When all generators are in use, lower-priority notes are stolen:

```
Voice Stealing Algorithm:
┌─────────────────────────────────────────────────────────────────────────┐
│                      ALLOC_GEN DECISION TREE                           │
│                                                                         │
│                    ┌─────────────────┐                                  │
│                    │ AllocGen called │                                  │
│                    │ with priority P │                                  │
│                    └────────┬────────┘                                  │
│                             │                                           │
│                             ▼                                           │
│              ┌──────────────────────────────┐                          │
│              │ Any generators free?         │                          │
│              └──────────────┬───────────────┘                          │
│                    YES │         │ NO                                   │
│                        ▼         ▼                                      │
│              ┌──────────┐   ┌──────────────────────────┐               │
│              │ Allocate │   │ Find lowest priority gen │               │
│              │ free gen │   │ currently playing        │               │
│              └──────────┘   └────────────┬─────────────┘               │
│                                          │                              │
│                                          ▼                              │
│                          ┌───────────────────────────────┐             │
│                          │ Lowest priority < P?          │             │
│                          └───────────────┬───────────────┘             │
│                               YES │           │ NO                      │
│                                   ▼           ▼                         │
│                          ┌───────────┐   ┌───────────────┐             │
│                          │ Steal it! │   │ Return error: │             │
│                          │ Cut note, │   │ nsNoneAvail   │             │
│                          │ reuse gen │   └───────────────┘             │
│                          └───────────┘                                  │
│                                                                         │
│  Priority increases over time (priority_inc from instrument)           │
│  This makes older notes more likely to be stolen                       │
└─────────────────────────────────────────────────────────────────────────┘
```

### Envelope Processing

Unlike hardware ADSR (Attack-Decay-Sustain-Release), the Note Synthesizer uses software envelopes processed at 200Hz:

```
Multi-Segment Envelope System:
┌─────────────────────────────────────────────────────────────────────────┐
│                         ENVELOPE STRUCTURE                              │
│                                                                         │
│  Volume                                                                 │
│    ▲                                                                    │
│  127│         ┌───┐                                                     │
│    │        /│   │                                                      │
│    │       / │   │\                                                     │
│    │      /  │   │ \                                                    │
│    │     /   │   │  \     ┌────────┐                                   │
│    │    /    │   │   \    │        │\                                  │
│    │   /     │   │    \   │        │ \                                 │
│    │  /      │   │     \──┤ Sustain│  \                                │
│    │ /       │   │        │        │   \                               │
│   0│/────────┴───┴────────┴────────┴────\──────▶ Time                  │
│    │  Seg 0  │Seg1│ Seg 2 │  Seg 3 │Seg4│                              │
│    │ Attack  │Decay│ Decay2│ Sustain│Release                           │
│                                          │                              │
│                                    NoteOff called here                  │
│                                                                         │
│  Each segment: 3 bytes                                                  │
│  ┌───────────────────────────────────────────────────────────────┐     │
│  │  Byte 0: Target volume (0-127)                                │     │
│  │  Byte 1: Rate high byte (how fast to reach target)            │     │
│  │  Byte 2: Rate low byte                                        │     │
│  └───────────────────────────────────────────────────────────────┘     │
│                                                                         │
│  8 segments max (24 bytes), release_seg marks where NoteOff jumps      │
└─────────────────────────────────────────────────────────────────────────┘
```

### Instrument Structure

```
Instrument Data Layout (32 bytes):
┌─────────────────────────────────────────────────────────────────────────┐
│  Offset  Size  Name         Description                                 │
├─────────────────────────────────────────────────────────────────────────┤
│  $00     24    envelope     8 envelope segments × 3 bytes each          │
│                             ┌─────────────────────────────────────────┐│
│                             │ Seg 0: $00=target, $01=rate_hi, $02=lo ││
│                             │ Seg 1: $03=target, $04=rate_hi, $05=lo ││
│                             │ ...                                     ││
│                             │ Seg 7: $15=target, $16=rate_hi, $17=lo ││
│                             └─────────────────────────────────────────┘│
│  $18     1     release_seg  Which segment to jump to on NoteOff (0-7)  │
│  $19     1     priority_inc Priority increment per update tick         │
│  $1A     1     pb_range     Pitch bend range in semitones              │
│  $1B     1     vib_depth    Vibrato depth (pitch modulation)           │
│  $1C     1     vib_inc      Vibrato rate (LFO speed)                   │
│  $1D     1     spare        Reserved                                    │
│  $1E     1     Awavecount   Number of Wave A entries                   │
│  $1F     1     Bwavecount   Number of Wave B entries                   │
├─────────────────────────────────────────────────────────────────────────┤
│  $20+    var   WaveA[]      Wave A parameter blocks (6 bytes each)     │
│  ...     var   WaveB[]      Wave B parameter blocks (6 bytes each)     │
└─────────────────────────────────────────────────────────────────────────┘

Wave Parameter Block (6 bytes):
┌─────────────────────────────────────────────────────────────────────────┐
│  Offset  Size  Name     Description                                     │
├─────────────────────────────────────────────────────────────────────────┤
│  $00     1     topkey   Highest MIDI key that uses this wave (0-127)   │
│  $01     1     addr     DOC RAM address (page number, ×256)            │
│  $02     1     size     Waveform size code (0-7, see below)            │
│  $03     1     ctrl     DOC control register value                      │
│  $04     2     pitch    Base pitch value (frequency reference)         │
└─────────────────────────────────────────────────────────────────────────┘

Wave Size Codes:
  0 = 256 bytes    3 = 2048 bytes   6 = 16384 bytes
  1 = 512 bytes    4 = 4096 bytes   7 = 32768 bytes
  2 = 1024 bytes   5 = 8192 bytes
```

### Voice Control Block (VCB)

Per-generator runtime state:

```
VCB Structure (32 bytes per generator):
┌─────────────────────────────────────────────────────────────────────────┐
│  Offset  Size  Name          Description                                │
├─────────────────────────────────────────────────────────────────────────┤
│  $00     24    envelope      Current envelope state (copied from inst)  │
│  $18     1     release_seg   Release segment index                      │
│  $19     1     priority      Current priority value (increases w/time) │
│  $1A     2     current_seg   Current envelope segment (0-7)            │
│  $1C     2     Apitch        Oscillator A current pitch                 │
│  $1E     2     Bpitch        Oscillator B current pitch                 │
└─────────────────────────────────────────────────────────────────────────┘
```

## Entry Points

| Address | Name | Purpose |
|---------|------|---------|
| $E11900 | NS_DISPATCH | Note Synthesizer dispatch vector |

## Function Reference

### Standard Tool Functions

| Function | Number | Description |
|----------|--------|-------------|
| NSBootInit | $0119 | Boot-time initialization |
| NSStartUp | $0219 | Start Note Synthesizer |
| NSShutDown | $0319 | Shut down Note Synthesizer |
| NSVersion | $0419 | Get version number |
| NSReset | $0519 | Reset Note Synthesizer |
| NSStatus | $0619 | Get status |

### NSStartUp ($0219) - Initialize Note Synthesizer

```
Stack Frame (NSStartUp $0219):
┌─────────────────────────────────────────────────────────────────────────┐
│  Previous Contents                                                      │
├─────────────────────────────────────────────────────────────────────────┤
│  User Update Routine (Long) │ SP+10  │ Callback address or 0           │
├─────────────────────────────────────────────────────────────────────────┤
│  Update Rate (Word)         │ SP+08  │ Ticks per update (500 = 200Hz) │
├─────────────────────────────────────────────────────────────────────────┤
│  Return Address (3 bytes)   │ SP+03  │                                  │
├─────────────────────────────────────────────────────────────────────────┤
│  ► SP points here                                                       │
└─────────────────────────────────────────────────────────────────────────┘

Update Rate Values:
  500  = 200 Hz (default, 5ms between updates)
  1000 = 100 Hz (10ms - lower CPU usage)
  250  = 400 Hz (2.5ms - smoother envelopes)

Note: Requires Sound Manager ($08) to be started first!
```

### Generator Management Functions

#### AllocGen ($0919) - Allocate Generator

```
Stack Frame (AllocGen $0919):
┌─────────────────────────────────────────────────────────────────────────┐
│  Previous Contents                                                      │
├─────────────────────────────────────────────────────────────────────────┤
│  Result: Generator (Word)   │ SP+08  │ ◄ OUTPUT: generator number 0-13 │
├─────────────────────────────────────────────────────────────────────────┤
│  Priority (Word)            │ SP+06  │ Initial priority (0-255)        │
├─────────────────────────────────────────────────────────────────────────┤
│  Return Address (3 bytes)   │ SP+03  │                                  │
├─────────────────────────────────────────────────────────────────────────┤
│  ► SP points here                                                       │
└─────────────────────────────────────────────────────────────────────────┘

Priority Guidelines:
  $00-$3F = Low priority (background music, ambient)
  $40-$7F = Normal priority (melody, most notes)
  $80-$BF = High priority (percussion, accents)
  $C0-$FF = Critical (never steal these)
```

#### DeallocGen ($0A19) - Release Generator

```
Stack Frame (DeallocGen $0A19):
┌─────────────────────────────────────────────────────────────────────────┐
│  Previous Contents                                                      │
├─────────────────────────────────────────────────────────────────────────┤
│  Generator (Word)           │ SP+06  │ Generator to release (0-13)     │
├─────────────────────────────────────────────────────────────────────────┤
│  Return Address (3 bytes)   │ SP+03  │                                  │
├─────────────────────────────────────────────────────────────────────────┤
│  ► SP points here                                                       │
└─────────────────────────────────────────────────────────────────────────┘
```

### Note Control Functions

#### NoteOn ($0B19) - Start Playing Note

```
Stack Frame (NoteOn $0B19):
┌─────────────────────────────────────────────────────────────────────────┐
│  Previous Contents                                                      │
├─────────────────────────────────────────────────────────────────────────┤
│  Instrument Ptr (Long)      │ SP+12  │ Pointer to instrument data      │
├─────────────────────────────────────────────────────────────────────────┤
│  Velocity (Word)            │ SP+10  │ Note velocity (0-127)           │
├─────────────────────────────────────────────────────────────────────────┤
│  Key (Word)                 │ SP+08  │ MIDI note number (0-127)        │
├─────────────────────────────────────────────────────────────────────────┤
│  Generator (Word)           │ SP+06  │ Generator from AllocGen          │
├─────────────────────────────────────────────────────────────────────────┤
│  Return Address (3 bytes)   │ SP+03  │                                  │
├─────────────────────────────────────────────────────────────────────────┤
│  ► SP points here                                                       │
└─────────────────────────────────────────────────────────────────────────┘

MIDI Note Numbers:
┌─────────────────────────────────────────────────────────────────────────┐
│  Note  C   C#  D   D#  E   F   F#  G   G#  A   A#  B                   │
│  Oct 0  0   1   2   3   4   5   6   7   8   9  10  11                  │
│  Oct 1 12  13  14  15  16  17  18  19  20  21  22  23                  │
│  Oct 2 24  25  26  27  28  29  30  31  32  33  34  35                  │
│  Oct 3 36  37  38  39  40  41  42  43  44  45  46  47                  │
│  Oct 4 48  49  50  51  52  53  54  55  56  57  58  59                  │
│  Oct 5 60* 61  62  63  64  65  66  67  68  69  70  71                  │
│  Oct 6 72  73  74  75  76  77  78  79  80  81  82  83                  │
│                                                                         │
│  * Middle C = 60                                                        │
└─────────────────────────────────────────────────────────────────────────┘
```

#### NoteOff ($0C19) - Release Note

```
Stack Frame (NoteOff $0C19):
┌─────────────────────────────────────────────────────────────────────────┐
│  Previous Contents                                                      │
├─────────────────────────────────────────────────────────────────────────┤
│  Generator (Word)           │ SP+06  │ Generator playing the note      │
├─────────────────────────────────────────────────────────────────────────┤
│  Return Address (3 bytes)   │ SP+03  │                                  │
├─────────────────────────────────────────────────────────────────────────┤
│  ► SP points here                                                       │
└─────────────────────────────────────────────────────────────────────────┘

Behavior: Jumps envelope to release_seg, note fades naturally
          Generator NOT freed until envelope completes
```

#### AllNotesOff ($0D19) - Silence All Generators

```
Input:  None
Output: A = Error code

Immediately stops all playing notes and frees all generators.
Use for panic button or transport stop.
```

### Configuration Functions

#### NSSetUpdateRate ($0E19) - Change Update Frequency

```
Stack Frame (NSSetUpdateRate $0E19):
┌─────────────────────────────────────────────────────────────────────────┐
│  Previous Contents                                                      │
├─────────────────────────────────────────────────────────────────────────┤
│  Rate (Word)                │ SP+06  │ New update rate value           │
├─────────────────────────────────────────────────────────────────────────┤
│  Return Address (3 bytes)   │ SP+03  │                                  │
├─────────────────────────────────────────────────────────────────────────┤
│  ► SP points here                                                       │
└─────────────────────────────────────────────────────────────────────────┘
```

#### NSSetUserUpdateRtn ($0F19) - Set Custom Update Callback

```
Stack Frame (NSSetUserUpdateRtn $0F19):
┌─────────────────────────────────────────────────────────────────────────┐
│  Previous Contents                                                      │
├─────────────────────────────────────────────────────────────────────────┤
│  Routine (Long)             │ SP+06  │ Callback address or 0 to clear  │
├─────────────────────────────────────────────────────────────────────────┤
│  Return Address (3 bytes)   │ SP+03  │                                  │
├─────────────────────────────────────────────────────────────────────────┤
│  ► SP points here                                                       │
└─────────────────────────────────────────────────────────────────────────┘

User routine is called at each update tick (200Hz default).
Use for custom modulation, LFOs, or sequencing.
```

## MIDI Note to DOC Frequency Conversion

```
Frequency Calculation:
┌─────────────────────────────────────────────────────────────────────────┐
│                    PITCH CALCULATION FORMULA                            │
│                                                                         │
│  DOC Frequency Register = Base_Pitch × 2^((MIDI_Note - Base_Note) / 12)│
│                                                                         │
│  The Note Synthesizer uses lookup tables for speed:                     │
│  ┌─────────────────────────────────────────────────────────────────┐   │
│  │  The code contains:                                             │   │
│  │  - Octave multiplier table (powers of 2)                         │   │
│  │  - Semitone offset table (12th roots of 2)                       │   │
│  │  - Combined for fast pitch calculation                           │   │
│  └─────────────────────────────────────────────────────────────────┘   │
│                                                                         │
│  DOC Frequency = (Base_Pitch × OctaveMult[oct]) × SemitoneMult[semi]   │
│                                                                         │
│  Where: oct = MIDI_Note / 12                                           │
│         semi = MIDI_Note % 12                                          │
│         Base_Pitch = from instrument's wave parameter block            │
└─────────────────────────────────────────────────────────────────────────┘
```

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $0000 | noError | Success |
| $1901 | nsStarted | Note Synthesizer already started |
| $1902 | soundNotInit | Sound Manager not started |
| $1921 | nsNoneAvail | No generators available (all in use, none stealable) |
| $1922 | nsBadGenNum | Invalid generator number (must be 0-13) |
| $1923 | nsNotStarted | Note Synthesizer not started |
| $1924 | nsAlreadyOn | Generator already playing a note |
| $1925 | nsSoundWrongVer | Sound Tools version incompatible |

## Version

Note Synthesizer version $0104 (1.04). Requires Sound Manager version $0204 (2.04) or higher. The update interrupt uses generator 14 ($0E) for timing.

## Usage Example

### Complete Music Playback Example

```asm
;=============================================================================
; Initialize Note Synthesizer and play a chord
;=============================================================================
InitMusic:
        ; First, start Sound Manager (required)
        PushWord MyUserID
        _SoundStartUp
        bcs @error

        ; Start Note Synthesizer
        PushLong #0                     ; No user update routine
        PushWord #500                   ; 200Hz update rate
        _NSStartUp
        bcs @error

        ; Load instrument waveforms into DOC RAM
        ; (typically done via Sound Manager or Resource Manager)
        jsr LoadPianoWaves
        rts

@error: ; Handle initialization error
        rts

;=============================================================================
; Play a C major chord (C4, E4, G4)
;=============================================================================
PlayChord:
        ; Allocate 3 generators
        pha                             ; Space for gen 1
        PushWord #$60                   ; Normal priority
        _AllocGen
        pla
        sta Gen1
        bcs @error

        pha                             ; Space for gen 2
        PushWord #$60
        _AllocGen
        pla
        sta Gen2
        bcs @error

        pha                             ; Space for gen 3
        PushWord #$60
        _AllocGen
        pla
        sta Gen3
        bcs @error

        ; Play C4 (MIDI 60)
        PushLong #PianoInstrument       ; Instrument data
        PushWord #100                   ; Velocity
        PushWord #60                    ; Key (middle C)
        PushWord Gen1                   ; Generator
        _NoteOn
        bcs @error

        ; Play E4 (MIDI 64)
        PushLong #PianoInstrument
        PushWord #90                    ; Slightly softer
        PushWord #64                    ; Key (E above middle C)
        PushWord Gen2
        _NoteOn
        bcs @error

        ; Play G4 (MIDI 67)
        PushLong #PianoInstrument
        PushWord #85
        PushWord #67                    ; Key (G)
        PushWord Gen3
        _NoteOn
        bcs @error

        rts

@error: rts

;=============================================================================
; Release the chord (begin envelope release phase)
;=============================================================================
ReleaseChord:
        PushWord Gen1
        _NoteOff

        PushWord Gen2
        _NoteOff

        PushWord Gen3
        _NoteOff
        rts

;=============================================================================
; Shutdown music system
;=============================================================================
ShutdownMusic:
        _AllNotesOff                    ; Stop all notes immediately
        _NSShutDown                     ; Shut down Note Synthesizer
        _SoundShutDown                  ; Shut down Sound Manager
        rts

;=============================================================================
; Data
;=============================================================================
Gen1:   ds 2
Gen2:   ds 2
Gen3:   ds 2

; Piano instrument definition (simplified)
PianoInstrument:
        ; Envelope: 8 segments × 3 bytes = 24 bytes
        ; Seg 0 (Attack): target=127, rate=fast
        db $7F, $FF, $00
        ; Seg 1 (Decay): target=100, rate=medium
        db $64, $40, $00
        ; Seg 2 (Sustain): target=100, rate=0 (hold)
        db $64, $00, $00
        ; Seg 3-7: padding
        ds 15

        db 2                            ; release_seg (jump to seg 2 area)
        db 1                            ; priority_inc
        db 2                            ; pb_range (pitch bend = 2 semitones)
        db 0                            ; vib_depth (no vibrato)
        db 0                            ; vib_inc
        db 0                            ; spare
        db 1                            ; Awavecount (1 wave)
        db 1                            ; Bwavecount (1 wave)

        ; Wave A parameter block
        db 127                          ; topkey (all notes)
        db $10                          ; addr (DOC RAM page $1000)
        db 3                            ; size (2048 bytes)
        db $00                          ; ctrl (one-shot)
        dw $1000                        ; pitch (base frequency)

        ; Wave B parameter block (same for stereo)
        db 127
        db $18                          ; addr (DOC RAM page $1800)
        db 3
        db $00
        dw $1000
```

## Cross-References

### Tools Used

| Target | Purpose |
|--------|---------|
| Sound Manager ($08) | DOC chip access, shared direct page, interrupt handling |
| Memory Manager ($02) | VCB allocation, priority table allocation |

### Related Tools

- **Note Sequencer ($1A)** - Plays sequences using Note Synthesizer
- **Sound Manager ($08)** - Low-level DOC control, FFStartSound
- **MIDI Tools ($20)** - MIDI input/output, MIDI event conversion

### Interaction Flow

```
Application
    │
    ▼
Note Sequencer ($1A) ──────────────────────────┐
    │                                          │
    │ (plays sequences)                        │ (or direct calls)
    ▼                                          │
Note Synthesizer ($19) ◄───────────────────────┘
    │
    │ NoteOn/NoteOff, AllocGen, etc.
    ▼
Sound Manager ($08)
    │
    │ WriteRamBlock, ReadRegister, etc.
    ▼
DOC Hardware ($E1C000-$E1FFFF)
```

---
*Documentation Version: 2.0*
