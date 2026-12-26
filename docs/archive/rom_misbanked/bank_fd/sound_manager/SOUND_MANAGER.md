# Sound Manager Documentation (Tool #08)

| Property | Value |
|----------|-------|
| Component | Sound Manager Documentation (Tool #08) |
| Tool Number | $08 |
| Location | Banks $FD-$FE (Toolbox) |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/Sound/` |


Source: `GSToolbox/Sound/`
ROM Location: Banks $FD-$FE (Toolbox)
Version: 3.0
Tool Number: $08

## Overview

The Sound Manager provides audio synthesis and playback services for the Apple IIGS, utilizing the Ensoniq DOC (Digital Oscillator Chip). It supports free-form synthesis, waveform playback, and multiple simultaneous generators.

### Key Features

1. **Ensoniq DOC access** - 32 oscillators for sound synthesis
2. **Free-form synthesis** - Waveform playback from RAM
3. **Multiple generators** - 15 logical generators (0-14)
4. **Interrupt-driven** - Sound generation via oscillator interrupts
5. **Volume control** - Per-generator and system volume
6. **DOC RAM access** - Read/write waveform data

## Hardware Architecture

### Ensoniq DOC Chip

```
DOC Architecture:
  ┌─────────────────────────────────────────────────────────────┐
  │                    Ensoniq DOC 5503                          │
  ├─────────────────────────────────────────────────────────────┤
  │  32 Oscillators (0-31)                                       │
  │    - Each has frequency, volume, waveform registers          │
  │    - Oscillator 31 reserved for duration timer               │
  │    - Pairs can be sync'd or swapped                          │
  ├─────────────────────────────────────────────────────────────┤
  │  64KB Waveform RAM (two 32KB banks)                          │
  │    - Accessed through Sound GLU                              │
  │    - Stores waveform samples                                 │
  ├─────────────────────────────────────────────────────────────┤
  │  Interrupt Logic                                             │
  │    - Generates IRQ on oscillator events                      │
  │    - OIR register identifies source                          │
  └─────────────────────────────────────────────────────────────┘
```

### Sound GLU Interface

```
Sound GLU Registers ($C03C-$C03F):
  SGCtrl  ($C03C) - Control/status
  SGData  ($C03D) - Data transfer
  SGAdrl  ($C03E) - Address low
  SGAdrH  ($C03F) - Address high

Access Protocol:
  1. Wait for GBusy clear
  2. Set address (SGAdrl, SGAdrH)
  3. Select RAM or Register (via SGCtrl)
  4. Read/write data via SGData
```

### Oscillator Modes

| Mode | M2:M1 | Description |
|------|-------|-------------|
| Free-run | 00 | Loop waveform continuously |
| One-shot | 01 | Play once, halt at end |
| Sync | 10 | Synchronize with paired oscillator |
| Swap | 11 | Alternate between oscillators |

## Generator Architecture

### Logical Generators

```
15 Generators (0-14):
  - Each maps to one or more DOC oscillators
  - Managed via Generator Control Block (GCB)
  - Support streaming from system RAM

Generator to Oscillator Mapping:
  Generator 0  → Oscillator 0-1 (pair)
  Generator 1  → Oscillator 2-3
  ...
  Generator 14 → Oscillator 28-29
  Oscillator 31 = Duration timer (reserved)
```

### Generator Control Block

```
GCB Structure (16 bytes):
  ┌────────────────────────────────────────┐
  │ gcb_mode (1)     - Synth mode          │
  │ gcb_gen (1)      - Generator number    │
  │ gcb_wave_pos (3) - RAM wave position   │
  │ gcb_wave_count(2)- RAM wave count      │
  │ gcbp_ptr (3)     - Parameter pointer   │
  │ gcb_o0_start (2) - DOC start point     │
  │ gcb_doc_count(2) - DOC wave size       │
  │ gcb_doc_volume(1)- DOC volume          │
  │ gcb_new_wave (1) - New wave flag       │
  └────────────────────────────────────────┘
```

## Free-Form Synthesis

### Parameter Block

```
FFSynth Parameter Block:
  wave_start (4)     - System RAM address
  wave_size (2)      - Size in bytes
  wave_freq (2)      - Playback frequency
  Doc_buff_start (2) - DOC buffer address
  Doc_buff_size (2)  - DOC buffer size
  next_wave_ptr (4)  - Link to next block
  doc_volume (2)     - Volume (0-255)
```

### Playback Flow

```
FFSynth Flow:
  1. Load parameter block
  2. Copy initial wave data to DOC RAM
  3. Start oscillator
  4. On interrupt:
     a. Copy next chunk to DOC
     b. Follow next_wave_ptr if end
     c. Halt if no more data
```

## Interrupt Handling

### Sound Interrupt

```
Sound Interrupt Processing:
  1. DOC generates interrupt
  2. Vector at $E1002D called
  3. Read OIR to find oscillator
  4. Call generator's service routine
  5. Load next waveform chunk
  6. Clear interrupt
  7. Return from interrupt
```

### Duration Timer

```
Duration Timer (Oscillator 31):
  - Used for timed sound events
  - Generates periodic interrupts
  - Controlled via DurFreql/DurFreqh
```

## Tool Calls

### Initialization

| Call | Number | Description |
|------|--------|-------------|
| SoundBootInit | $0108 | Boot initialization |
| SoundStartUp | $0208 | Application startup |
| SoundShutDown | $0308 | Application shutdown |
| SoundVersion | $0408 | Get version number |
| SoundReset | $0508 | Reset |
| SoundStatus | $0608 | Check if active |

### Sound Playback

| Call | Number | Description |
|------|--------|-------------|
| FFStartSound | $0908 | Start free-form sound |
| FFStopSound | $0A08 | Stop sound on generator |
| FFSoundStatus | $0B08 | Get generator status |
| FFGeneratorStatus | $0B08 | Get generator status |

### Volume Control

| Call | Number | Description |
|------|--------|-------------|
| GetSoundVol | $0C08 | Get generator volume |
| SetSoundVol | $0D08 | Set generator volume |

### DOC Access

| Call | Number | Description |
|------|--------|-------------|
| ReadRamBlock | $0E08 | Read from DOC RAM |
| WriteRamBlock | $0F08 | Write to DOC RAM |
| ReadRegister | $1008 | Read DOC register |
| WriteRegister | $1108 | Write DOC register |

### Advanced

| Call | Number | Description |
|------|--------|-------------|
| SetSoundMIRQV | $1208 | Set master IRQ vector |
| SetUserSoundIRQV | $1308 | Set user IRQ vector |

## Bank E1 Variables

```
Sound Manager E1 RAM ($E11DB0-$E11DCF):
  sysvolloc    ($E11DB0) - System volume (8-bit)
  soundon      ($E11DB1) - Sound enabled flag
  active_oscs  ($E11DB2) - Active generators bitmap
  off_bits     ($E11DB4) - Generators to stop
  wap_installed($E11DB6) - Work area installed
  wap_addr     ($E11DB7) - Work area pointer
  mirq_defined ($E11DB9) - Master IRQ defined
  new_wave     ($E11DBC) - New wave flag
  user_irq     ($E11DBD) - User IRQ flag
  user_irq_vect($E11DBE) - User IRQ vector
  start_stat   ($E11DC1) - Startup status
```

## Startup Sequence

```
SoundStartUp(userID):
  1. Check DOC present (DOCFlag)
  2. Allocate work area
  3. Initialize GCB table
  4. Install interrupt handler
  5. Enable DOC interrupts
  6. Set system volume
  7. Register with Tool Locator
```

## Source Files

| File | Description |
|------|-------------|
| SOUND.AII | Main Sound Manager source |
| Snd.Equ.aii | Sound equates and structures |
| StartUP.aii | Startup/shutdown routines |
| StartSound.aii | Start sound routines |
| StopSound.aii | Stop sound routines |
| StartPlaying.aii | Playback initiation |
| ServeGen.aii | Generator service routines |
| SetUpDOC.aii | DOC initialization |
| SetGCB.aii | GCB management |
| fsynth_irq.aii | Free-form synth IRQ handler |
| tables.aii | Frequency/volume tables |
| EndCall.aii | Call termination |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| Note Synthesizer | Musical note support |
| Note Sequencer | Music sequencing |
| MIDI Tools | MIDI protocol |
| Misc Tools | Interrupt vectors |

## References

- GSToolbox/Sound/*.aii
- Apple IIGS Toolbox Reference Volume 3
- Ensoniq 5503 DOC Technical Reference