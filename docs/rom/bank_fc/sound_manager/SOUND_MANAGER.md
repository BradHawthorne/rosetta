# Sound Manager - Bank $FC Technical Reference

| Property | Value |
|----------|-------|
| Component | Sound Manager - Bank $FC Technical Reference |
| Tool Number | $08 |
| Address Range | $FCA800 - $FCBFFF |
| Size | 6,144 bytes |
| ROM Versions | ROM 01/03/04 compatible |
| Source Files | `GSToolbox/Sound/SOUND.AII`, `GSToolbox/Sound/Snd.Equ.aii` |


Source: `GSToolbox/Sound/SOUND.AII`, `GSToolbox/Sound/Snd.Equ.aii`
ROM Address: $FCA800 - $FCBFFF (6KB)
Tool Number: $08
Version: ROM 01/03/04 compatible

## Overview

The Sound Manager provides high-level access to the Apple IIGS's Ensoniq DOC (Digital Oscillator Chip), enabling wavetable synthesis, sampled audio playback, and sophisticated sound generation.

**Key Capabilities:**
- 32-channel wavetable synthesis via Ensoniq ES5503
- 64KB dedicated sound RAM ($E10000-$E1FFFF)
- Stereo output with per-oscillator panning
- Direct hardware access for advanced applications
- Background sound playback via interrupt handlers

## Historical Context: The Ensoniq DOC Revolution

### Why the IIGS Had Professional-Grade Sound (1986)

While the IBM PC had a single-channel PC speaker and the Commodore 64 had the capable but limited SID chip, Apple licensed the **Ensoniq ES5503 DOC** - the same wavetable synthesis chip used in professional synthesizers like the Ensoniq Mirage and ESQ-1.

```
Sound Chip Comparison (Mid-1980s)
════════════════════════════════════════════════════════════════════
 PC Speaker (1981)   SID Chip (1982)    Ensoniq DOC (1986)
    1 channel          3 channels         32 channels
    Square wave only   4 waveforms        Wavetable (any wave)
    No volume ctrl     16 volume levels   256 volume levels
    Mono               Mono               Stereo
    No RAM             No RAM             64KB dedicated RAM
════════════════════════════════════════════════════════════════════
The IIGS had professional synthesizer capabilities in a home computer.
```

### Wavetable Synthesis Explained

Traditional sound chips generate tones algorithmically. The DOC stores actual waveform samples:

```
Traditional (Square Wave):           Wavetable:
┌──┐  ┌──┐  ┌──┐                    ╭──╮      ╭──╮
│  │  │  │  │  │                    │  │╲    ╱│  │╲
│  └──┘  └──┘  └──                  │  │ ╲──╯ │  │ ╲──
Same pattern, only pitch varies     Any waveform stored in RAM!
                                    Piano, strings, drums, voice...
```

## DOC Chip Architecture (ES5503)

### Hardware Overview

```
┌────────────────────────────────────────────────────────────────┐
│                    ENSONIQ ES5503 DOC                          │
├────────────────────────────────────────────────────────────────┤
│  32 Digital Oscillators                                        │
│  ┌────┬────┬────┬────┬────┬────┬────┬────┐                    │
│  │ 0  │ 1  │ 2  │ 3  │ 4  │ ...│ 30 │ 31 │                    │
│  └──┬─┴──┬─┴──┬─┴──┬─┴──┬─┴────┴──┬─┴──┬─┘                    │
│     │    │    │    │    │         │    │                       │
│  ┌──▼────▼────▼────▼────▼─────────▼────▼──┐                   │
│  │         8-Channel Stereo Mixer          │                   │
│  └────────────────────┬───────────────────┘                    │
│                       │                                        │
│  ┌────────────────────▼───────────────────┐                   │
│  │      12-bit Stereo DAC @ 26.32kHz       │                   │
│  └─────────────────────────────────────────┘                   │
└────────────────────────────────────────────────────────────────┘
         │                                │
    Left Output                      Right Output
```

### Per-Oscillator Registers

Each of the 32 oscillators has 8 control registers:

| Register | Function | Description |
|----------|----------|-------------|
| Freq Lo  | Pitch    | Frequency low byte (increment value) |
| Freq Hi  | Pitch    | Frequency high byte |
| Volume   | Level    | 8-bit volume (0=silent, $FF=max) |
| Data     | Sample   | Current waveform data value (read-only) |
| WavPtr   | Position | Current wave table pointer |
| Control  | Mode     | Enable, interrupt, halt flags |
| WavSize  | Length   | Wave table size (256 to 32K) |
| WavBank  | Memory   | Wave table location in sound RAM |

## Sound RAM Layout ($E10000-$E1FFFF)

```
$E10000 ┌────────────────────────────────────┐
        │ Direct Page (DOC control)          │ 256 bytes
$E10100 ├────────────────────────────────────┤
        │ System Use (buffers, tables)       │ 4KB
$E11000 ├────────────────────────────────────┤
        │ Available for waveforms            │ ~60KB
        │ (user wavetables, samples)         │
$E1FE00 ├────────────────────────────────────┤
        │ Interrupt vectors, status          │ 512 bytes
$E20000 └────────────────────────────────────┘
```

## DOC Hardware I/O

### Control Register ($C03C)

| Bit | Function | Description |
|-----|----------|-------------|
| 7   | Busy     | DOC is processing (read-only) |
| 6   | Halt     | Halt all oscillators |
| 5-1 | Osc Sel  | Selected oscillator for address |
| 0   | Addr/Data| 0=register select, 1=register data |

### Data Register ($C03D)

Read/write oscillator register data after selecting via $C03C.

### Interrupt Register ($C03E)

Oscillator interrupt status and control.

## Sound Manager API

### Initialization

#### SoundBootInit ($0108)
ROM-only cold boot initialization. Configures DOC hardware.
**Never call from applications.**

#### SoundStartUp ($0208)
Initialize Sound Manager for application use.
```
Input:  Stack - Direct Page address (word)
Output: A = error code
```

#### SoundShutDown ($0308)
Release Sound Manager resources.
```
Input:  None
Output: A = error code
```

### Waveform Management

#### FFStartSound ($0908)
Start playing a free-form sound.
```
Input:  Stack - Param block pointer (long)
Output: A = error code

Param block:
  +$00: Mode (word) - 0=one-shot, 1=loop
  +$02: Rate (word) - Sample rate divisor
  +$04: Wave start (long) - Pointer to waveform data
  +$08: Wave size (word) - Size in bytes
```

#### FFStopSound ($0A08)
Stop free-form sound playback.
```
Input:  Stack - Channel mask (word)
Output: A = error code
```

### Direct Hardware Access

#### ReadRamBlock ($0D08)
Read data from sound RAM.
```
Input:  Stack - Dest ptr (long), Sound RAM addr (long), Size (long)
Output: A = error code
```

#### WriteRamBlock ($0E08)
Write data to sound RAM.
```
Input:  Stack - Sound RAM addr (long), Source ptr (long), Size (long)
Output: A = error code
```

### Generator Control

#### FFGeneratorStatus ($1908)
Get oscillator status.
```
Input:  Stack - Generator number (word), space for result (word)
Output: Stack - Status (word)
```

#### SetSoundMIRQV ($1208)
Set sound interrupt vector for custom handlers.
```
Input:  Stack - Vector address (long)
Output: A = error code
```

## Common Usage Patterns

### Playing a Sample

```asm
; Load waveform into sound RAM
        PushLong #$E11000      ; Sound RAM destination
        PushLong #MySample     ; Source data
        PushLong #SampleSize   ; Byte count
        _WriteRamBlock

; Set up param block
        LDA #0                 ; One-shot mode
        STA ParamMode
        LDA #$0080             ; Sample rate (higher = slower)
        STA ParamRate
        LDA #$E11000           ; Wave start in sound RAM
        STA ParamWave
        STA ParamWave+2
        LDA #SampleSize
        STA ParamSize

; Start playback
        PushLong #ParamBlock
        _FFStartSound
```

### Setting Up a Wavetable Instrument

1. Load wavetable data into sound RAM
2. Configure oscillator bank pointer and size
3. Set frequency for desired pitch
4. Set volume for velocity
5. Enable oscillator via control register

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $0801 | sndBadParam | Invalid parameter |
| $0802 | sndBadOsc | Invalid oscillator number |
| $0803 | sndBusy | Sound hardware busy |
| $0804 | sndNotActive | Sound not currently playing |

## Historical Notes

The Ensoniq partnership gave the IIGS capabilities far beyond its contemporaries:
- The DOC was designed by Bob Yannes (creator of the C64 SID chip)
- Same chip used in Ensoniq Mirage ($1,695 professional sampler)
- Apple got it for ~$10/unit in the IIGS
- Enabled games like "The Bard's Tale III" to have orchestral music
- Made the IIGS a capable MIDI synthesizer with third-party software