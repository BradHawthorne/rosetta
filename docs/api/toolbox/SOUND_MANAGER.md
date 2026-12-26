# Sound Manager ($08) - Complete Technical Reference

## Overview

| Property | Value |
|----------|-------|
| Component | Sound Manager |
| Tool Number | $08 |
| Location | Bank $FC, Offset $A800 |
| Address Range | $FCA800 - $FCBFFF |
| Size | 6,144 bytes (6KB) |
| ROM Versions | ROM01, ROM3 |

## Historical Context: The Ensoniq DOC

### Why the IIGS Had Advanced Sound

When Apple designed the IIGS in 1985-1986, they made a surprising choice: instead of
using a simple beeper or basic tone generator like the Apple II series, they licensed
the **Ensoniq DOC (Digital Oscillator Chip)** - the same wavetable synthesis chip used
in professional synthesizers like the Ensoniq Mirage and ESQ-1.

```
Timeline: Computer Sound in the Mid-1980s
═══════════════════════════════════════════════════════════════════════════

    IBM PC (1981)           Commodore 64 (1982)     Apple IIGS (1986)
    ┌──────────────┐        ┌──────────────┐        ┌──────────────┐
    │  PC Speaker  │        │   SID Chip   │        │  Ensoniq DOC │
    │  1 channel   │        │  3 channels  │        │ 32 channels  │
    │  Square wave │        │  4 waveforms │        │  Wavetable   │
    │  Beeps only  │        │  Filters     │        │  64KB RAM    │
    └──────────────┘        └──────────────┘        └──────────────┘

    The IIGS had professional synthesizer capabilities in a home computer!
```

### Why Wavetable Synthesis?

Before wavetable synthesis, sound chips generated tones using:
- **Square waves**: Simple on/off patterns (PC speaker)
- **Subtractive synthesis**: Filtered sawtooth/pulse waves (SID chip)

The DOC used a fundamentally different approach - **wavetable synthesis**:

```
Traditional Tone Generation               Wavetable Synthesis
═════════════════════════════════        ═════════════════════════════════

    Square Wave                               Stored Waveform Sample
    ┌──┐  ┌──┐  ┌──┐                        ┌──────────────────────────┐
    │  │  │  │  │  │                        │ $FF ╭──╮      ╭──╮      │
    │  │  │  │  │  │                        │     │  │╲    ╱│  │╲     │
────┘  └──┘  └──┘  └──                      │     │  │ ╲──╱ │  │ ╲─── │
                                            │ $00 ╰──╯      ╰──╯      │
    Same pattern forever                    └──────────────────────────┘

    Frequency = how fast we                   Any waveform can be stored!
    toggle on/off                             Piano, strings, drums, voice...
```

With wavetable synthesis, you store an actual waveform sample in RAM, then the
oscillator reads through it repeatedly. By storing real instrument samples or
custom waveforms, you can create any sound imaginable.

## DOC Chip Architecture

### The 5503 DOC (Digital Oscillator Chip)

The Ensoniq 5503 DOC is a remarkable piece of 1980s digital audio engineering:

```
Ensoniq 5503 DOC Block Diagram
═══════════════════════════════════════════════════════════════════════════

                         ┌─────────────────────────────────────────────┐
                         │            DOC CHIP (ES5503)                │
                         │                                             │
    Waveform RAM ◄───────┤  ┌─────────────────────────────────────┐   │
    64KB (via GLU)       │  │      32 Digital Oscillators          │   │
         │               │  │  ┌───┬───┬───┬───┬───┬─────┬───┐    │   │
         ▼               │  │  │ 0 │ 1 │ 2 │ 3 │ 4 │ ... │31 │    │   │
    ┌─────────┐          │  │  └─┬─┴─┬─┴─┬─┴─┬─┴─┬─┴─────┴─┬─┘    │   │
    │  Bank   │◄─────────┤  │    │   │   │   │   │         │      │   │
    │ Pointer │          │  │    ▼   ▼   ▼   ▼   ▼         ▼      │   │
    │  Logic  │          │  │  ┌─────────────────────────────┐    │   │
    └─────────┘          │  │  │      8-Channel Mixer        │    │   │
                         │  │  └──────────┬─────┬────────────┘    │   │
                         │  │             │     │                  │   │
                         │  └─────────────│─────│──────────────────┘   │
                         │                │     │                       │
                         │                ▼     ▼                       │
                         │            ┌─────────────┐                   │
                         │            │   Stereo    │                   │
                         │            │     DAC     │                   │
                         │            └──────┬──────┘                   │
                         └───────────────────│─────────────────────────┘
                                             │
                                        ┌────┴────┐
                                        │  Audio  │
                                        │  Output │
                                        └─────────┘
                                       Left  Right
```

### Memory Map

```
Apple IIGS Sound Subsystem: Sound GLU Registers
═══════════════════════════════════════════════════════════════════════════

    $C03C ─── Sound GLU control/status register
              Bit 7:    busy (read)
              Bit 6:    1 = access DOC RAM, 0 = access DOC registers
              Bit 5:    1 = auto-increment the address after each access
              Bits 3-0: system volume (0-15)

    $C03D ─── Sound GLU data register
              Reads or writes the DOC register or DOC RAM byte at the
              current address

    $C03E ─── Address low byte
    $C03F ─── Address high byte (DOC RAM accesses use both bytes)

    (The Sound Tool Set addresses these as $E1C03C-$E1C03F.)

    DOC RAM (64KB, private to the sound subsystem):
    ═══════════════════════════════════════════════════════════════════════
    DOC RAM is NOT mapped into the 65816 address space. It is reached only
    through the GLU: set bit 6 of $C03C, load the 16-bit DOC address into
    $C03E/$C03F, then read or write $C03D (with bit 5 set, the address
    advances after each byte). $E10000-$E1FFFF is bank $E1 (system RAM, with
    I/O at $E1C000-$E1CFFF; the tool dispatch vectors start at $E10000), not DOC RAM.

    DOC address $0000 ┌──────────────────────────────────────────────────┐
                      │            Waveform Sample Storage               │
                      │                                                  │
                      │    ┌──────────────────┐  ┌──────────────────┐    │
                      │    │  Waveform 0      │  │  Waveform 1      │    │
                      │    │  (e.g., Piano)   │  │  (e.g., Strings) │    │
                      │    │  256-32K bytes   │  │  256-32K bytes   │    │
                      │    └──────────────────┘  └──────────────────┘    │
                      │                                                  │
                      │    Each waveform is a contiguous block of 8-bit  │
                      │    samples. Size must be power of 2 (256 to 32K).│
                      │                                                  │
    DOC address $FFFF └──────────────────────────────────────────────────┘
```

### Oscillator Registers

Each of the 32 oscillators has a set of control registers:

```
DOC Oscillator Register Map (per oscillator)
═══════════════════════════════════════════════════════════════════════════

    Register        Address         Description
    ────────────────────────────────────────────────────────────────────────
    Frequency Lo    $00 + osc*1     Low byte of 16-bit frequency
    Frequency Hi    $20 + osc*1     High byte of 16-bit frequency
    Volume          $40 + osc*1     8-bit volume (0=silent, $FF=max)
    Waveform Data   $60 + osc*1     Current sample value (read-only)
    Waveform Ptr Lo $80 + osc*1     Low byte of waveform pointer
    Waveform Ptr Hi $A0 + osc*1     High byte (+ control bits)
    Control         $C0 + osc*1     Channel assignment, IRQ enable, halt
    Table Size      $E0 + osc*1     Waveform size + resolution

    Frequency calculation:
    ───────────────────────────────────────────────────────────────────────
    Output_Frequency = (Frequency_Register × Oscillator_Clock) / 2^17

    Where Oscillator_Clock depends on how many oscillators are active:
    - 32 oscillators: 26.32 kHz per oscillator
    - 16 oscillators: 52.64 kHz per oscillator
    - 8 oscillators: 105.28 kHz per oscillator

    Fewer oscillators = higher quality per voice but fewer simultaneous sounds
```

## Sound Manager Architecture

### Purpose

The Sound Manager provides a high-level interface to the DOC chip, handling:
1. **DOC Initialization**: Setting up oscillators and RAM
2. **Free-Form Sound**: Playing arbitrary waveform data
3. **Generator Allocation**: Managing the 32 oscillators
4. **Interrupt Handling**: Sound completion and periodic callbacks
5. **Volume Control**: System-wide volume setting

```
Sound Manager Call Flow
═══════════════════════════════════════════════════════════════════════════

    Application                Sound Manager              DOC Hardware
        │                           │                          │
        │  FFStartSound()           │                          │
        ├──────────────────────────►│                          │
        │  (ParamBlock pointer)     │                          │
        │                           │  Allocate oscillators    │
        │                           ├─────────────────────────►│
        │                           │                          │
        │                           │  Copy waveform to RAM    │
        │                           ├─────────────────────────►│
        │                           │                          │
        │                           │  Set frequency/volume    │
        │                           ├─────────────────────────►│
        │                           │                          │
        │                           │  Start oscillators       │
        │                           ├─────────────────────────►│
        │                           │                          │
        │  Return (sound playing)   │                 ♪ ♫ ♪ ♫  │
        │◄──────────────────────────┤                          │
        │                           │                          │
        │          ...              │    (oscillators run      │
        │                           │     autonomously)        │
        │                           │                          │
        │                           │  IRQ: Sound complete     │
        │                           │◄─────────────────────────┤
        │  Callback (if requested)  │                          │
        │◄──────────────────────────┤                          │
```

### Free-Form Sound Parameter Block

```
FFSound Parameter Block Structure (26 bytes)
═══════════════════════════════════════════════════════════════════════════

    Offset  Size    Field           Description
    ──────────────────────────────────────────────────────────────────────
    $00     2       waveStart       Pointer to waveform data (low)
    $02     2       waveStart+2     Pointer to waveform data (high)
    $04     4       waveSize        Size of waveform data in bytes
    $08     2       freqOffset      Frequency offset (semitones × 256)
    $0A     2       docBuffer       DOC RAM address for waveform
    $0C     2       bufferSize      Size of DOC buffer
    $0E     2       nextWavePtr     Pointer to next waveform (for chains)
    $10     2       nextWavePtr+2   Pointer high word
    $12     2       volSetting      Volume (0-255 typically)
    $14     4       userPayload     User data for callback
    $18     2       reserved        Reserved (must be 0)

    Memory Layout:
    ┌──────────────────────────────────────────────────────────────────────┐
    │ $00: waveStart                    $04: waveSize                      │
    │ ┌─────────────────────────────┐  ┌─────────────────────────────────┐│
    │ │ $xx $xx │ $xx $xx           │  │ $xx $xx $xx $xx                 ││
    │ │  Lo 16   │  Hi 16  (ptr)    │  │ Long size                       ││
    │ └─────────────────────────────┘  └─────────────────────────────────┘│
    │                                                                      │
    │ $08: freqOffset                   $0A: docBuffer                     │
    │ ┌───────────────────────┐        ┌───────────────────────────────┐  │
    │ │ Semitones × 256       │        │ DOC RAM offset                │  │
    │ │ $0000 = original      │        │ Where to load waveform        │  │
    │ │ $0100 = +1 semitone   │        └───────────────────────────────┘  │
    │ │ $FF00 = -1 semitone   │                                            │
    │ └───────────────────────┘                                            │
    └──────────────────────────────────────────────────────────────────────┘
```

## Function Reference

### Initialization Functions

#### SoundBootInit ($0108)

```
SoundBootInit - Initialize Sound Manager at Boot
═══════════════════════════════════════════════════════════════════════════

Call Number: $0108
Category:    Initialization (Boot)

Purpose:
    Called by the system during boot to initialize the Sound Manager's
    internal data structures and prepare the DOC chip.

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │ ◄─ SP   │   Return Addr   │ ◄─ SP
    └─────────────────┘         └─────────────────┘

    No parameters, no return values.

Side Effects:
    - Initializes internal generator tables
    - Resets DOC chip to known state
    - Sets system volume to default

Called By:
    System startup only. Applications should not call this function.
```

#### SoundStartup ($0208)

```
SoundStartup - Start Sound Manager for Application
═══════════════════════════════════════════════════════════════════════════

Call Number: $0208
Category:    Initialization

Purpose:
    Initializes the Sound Manager for use by an application. Must be called
    before any other Sound Manager functions (except version check).

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │   User ID       │ ◄─ SP
    └─────────────────┘

Parameters:
    User ID (2 bytes) - Memory Manager user ID for allocation

Returns:
    Accumulator contains error code (0 = success)

Errors:
    $0801 - Sound Manager already started
    $0810 - Unable to allocate memory

Example:
    PushWord  myUserID      ; Push user ID
    _SoundStartup           ; Start sound manager
    BCS   errorHandler      ; Handle any errors
```

#### SoundShutDown ($0308)

```
SoundShutDown - Shut Down Sound Manager
═══════════════════════════════════════════════════════════════════════════

Call Number: $0308
Category:    Initialization

Purpose:
    Shuts down the Sound Manager and releases all resources. Stops any
    playing sounds and frees allocated memory.

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │ ◄─ SP   │   Return Addr   │ ◄─ SP
    └─────────────────┘         └─────────────────┘

Side Effects:
    - Stops all playing sounds
    - Releases DOC RAM allocations
    - Frees memory associated with user ID

Example:
    _SoundShutDown          ; Shut down sound
    ; Check for errors if needed
```

### Free-Form Sound Functions

#### FFStartSound ($0C08)

```
FFStartSound - Start Playing Free-Form Sound
═══════════════════════════════════════════════════════════════════════════

Call Number: $0C08
Category:    Playback

Purpose:
    Starts playing a free-form (arbitrary waveform) sound. The waveform
    data is copied to DOC RAM and oscillators are configured to play it.

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │  GenMask (hi)   │
    ├─────────────────┤
    │  GenMask (lo)   │
    ├─────────────────┤
    │  PBlkPtr (hi)   │
    ├─────────────────┤
    │  PBlkPtr (lo)   │ ◄─ SP
    └─────────────────┘

Parameters:
    PBlkPtr (4 bytes) - Pointer to FFSound parameter block
    GenMask (4 bytes) - Generator mask (which oscillators to use)
                        Bit 0 = generator 0, Bit 31 = generator 31
                        Set bits indicate generators to allocate

Returns:
    Accumulator contains error code (0 = success)
    Parameter block updated with actual DOC buffer address

Generator Mask Examples:
    $0000_0001 - Use generator 0 only (mono, one voice)
    $0000_0003 - Use generators 0-1 (stereo pair)
    $0000_000F - Use generators 0-3 (4-voice)
    $FFFF_FFFF - Use all 32 generators (full polyphony)

Errors:
    $0802 - Sound Manager not started
    $0803 - No generators available
    $0804 - Invalid parameter block
    $0805 - DOC RAM full
```

#### FFStopSound ($0D08)

```
FFStopSound - Stop Playing Sound
═══════════════════════════════════════════════════════════════════════════

Call Number: $0D08
Category:    Playback

Purpose:
    Stops a currently playing free-form sound and releases its generators.

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │  GenMask (hi)   │
    ├─────────────────┤
    │  GenMask (lo)   │ ◄─ SP
    └─────────────────┘

Parameters:
    GenMask (4 bytes) - Generators to stop (same format as FFStartSound)

Returns:
    Accumulator contains error code (0 = success)
```

#### FFSoundStatus ($0B08)

```
FFSoundStatus - Get Sound Playback Status
═══════════════════════════════════════════════════════════════════════════

Call Number: $0B08
Category:    Status

Purpose:
    Returns the current status of free-form sound playback, including
    which generators are currently active.

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │
    ├─────────────────┤         ├─────────────────┤
    │   Space (hi)    │         │  ActiveGen (hi) │
    ├─────────────────┤         ├─────────────────┤
    │   Space (lo)    │ ◄─ SP   │  ActiveGen (lo) │ ◄─ SP
    └─────────────────┘         └─────────────────┘

Parameters:
    Space for result (4 bytes)

Returns:
    ActiveGen (4 bytes) - Mask of currently active generators
```

### Volume Control

#### GetSoundVolume ($0E08)

```
GetSoundVolume - Get System Sound Volume
═══════════════════════════════════════════════════════════════════════════

Call Number: $0E08
Category:    Volume

Purpose:
    Returns the current system sound volume level.

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │
    ├─────────────────┤         ├─────────────────┤
    │   Space         │ ◄─ SP   │   Volume        │ ◄─ SP
    └─────────────────┘         └─────────────────┘

Returns:
    Volume (2 bytes) - Current volume (0-15)
                       0 = muted, 15 = maximum

Hardware Note:
    The volume value directly corresponds to the low nibble of the
    Sound Control Register at $E1C03C.
```

#### SetSoundVolume ($1208)

```
SetSoundVolume - Set System Sound Volume
═══════════════════════════════════════════════════════════════════════════

Call Number: $1208
Category:    Volume

Purpose:
    Sets the system-wide sound volume. Affects all sound output.

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │   Volume        │ ◄─ SP
    └─────────────────┘

Parameters:
    Volume (2 bytes) - Desired volume (0-15)

Example:
    PushWord  #8            ; Set to half volume
    _SetSoundVolume
```

### DOC RAM Access

#### ReadRamBlock ($1008)

```
ReadRamBlock - Read from DOC RAM
═══════════════════════════════════════════════════════════════════════════

Call Number: $1008
Category:    DOC Access

Purpose:
    Reads a block of data from DOC waveform RAM. Used for examining
    waveforms or backing up DOC state.

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │   Size (hi)     │
    ├─────────────────┤
    │   Size (lo)     │
    ├─────────────────┤
    │   DOC Addr (hi) │
    ├─────────────────┤
    │   DOC Addr (lo) │
    ├─────────────────┤
    │   DestPtr (hi)  │
    ├─────────────────┤
    │   DestPtr (lo)  │ ◄─ SP
    └─────────────────┘

Parameters:
    DestPtr (4 bytes) - Destination buffer pointer
    DOC Addr (4 bytes) - DOC RAM address (0-$FFFF)
    Size (4 bytes) - Number of bytes to read
```

#### WriteRamBlock ($1408)

```
WriteRamBlock - Write to DOC RAM
═══════════════════════════════════════════════════════════════════════════

Call Number: $1408
Category:    DOC Access

Purpose:
    Writes a block of data to DOC waveform RAM. Used for loading
    waveforms directly without going through FFStartSound.

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │   Size (hi)     │
    ├─────────────────┤
    │   Size (lo)     │
    ├─────────────────┤
    │   DOC Addr (hi) │
    ├─────────────────┤
    │   DOC Addr (lo) │
    ├─────────────────┤
    │   SrcPtr (hi)   │
    ├─────────────────┤
    │   SrcPtr (lo)   │ ◄─ SP
    └─────────────────┘

Parameters:
    SrcPtr (4 bytes) - Source data pointer
    DOC Addr (4 bytes) - DOC RAM destination address
    Size (4 bytes) - Number of bytes to write
```

### Interrupt Handling

#### SetSoundMIRQV ($1108)

```
SetSoundMIRQV - Set Sound Manager IRQ Vector
═══════════════════════════════════════════════════════════════════════════

Call Number: $1108
Category:    Interrupts

Purpose:
    Sets the interrupt handler for Sound Manager interrupts (oscillator
    completion, etc.).

Stack Frame:
    Before:                      After:
    ┌─────────────────┐         ┌─────────────────┐
    │   Return Addr   │         │   Return Addr   │ ◄─ SP
    ├─────────────────┤         └─────────────────┘
    │   Vector (hi)   │
    ├─────────────────┤
    │   Vector (lo)   │ ◄─ SP
    └─────────────────┘

Parameters:
    Vector (4 bytes) - Pointer to IRQ handler
                       NULL to use default handler
```

## Error Codes

```
Sound Manager Error Codes
═══════════════════════════════════════════════════════════════════════════

    Code    Name                    Description
    ──────────────────────────────────────────────────────────────────────
    $0801   smAlreadyStarted        Sound Manager already started
    $0802   smNotStarted            Sound Manager not started
    $0803   smNoGenerators          No generators available
    $0804   smBadParamBlock         Invalid parameter block
    $0805   smDocRamFull            DOC RAM allocation failed
    $0806   smBadGenerator          Invalid generator number
    $0807   smGeneratorBusy         Generator already in use
    $0808   smBadChannel            Invalid channel number
    $0809   smBadVolume             Volume out of range
```

## Usage Examples

### Example 1: Simple Sound Playback

```asm
;═══════════════════════════════════════════════════════════════════════════
; Play a simple beep sound
;═══════════════════════════════════════════════════════════════════════════

PlayBeep        ENTRY
                ; Startup sound manager
                PushWord  myUserID
                _SoundStartup
                BCS   @error

                ; Build parameter block
                LDA   #<SineWave      ; Waveform address
                STA   paramBlock
                LDA   #>SineWave
                STA   paramBlock+2

                LDA   #256            ; Waveform size
                STA   paramBlock+4
                STZ   paramBlock+6

                LDA   #$0000          ; No frequency offset (original pitch)
                STA   paramBlock+8

                LDA   #$0000          ; DOC RAM address (auto-assign)
                STA   paramBlock+10

                LDA   #256            ; Buffer size
                STA   paramBlock+12

                STZ   paramBlock+14   ; No chain
                STZ   paramBlock+16

                LDA   #$8000          ; Half volume
                STA   paramBlock+18

                ; Start the sound
                PushLong #paramBlock  ; Parameter block pointer
                PushLong #$00000001   ; Generator 0 only
                _FFStartSound
                BCS   @error

                ; Wait for completion
@wait           PushLong #$00000000   ; Space for result
                _FFSoundStatus
                PLA                   ; Get active generators
                PLX
                ORA   1,S             ; Check if any active
                BNE   @wait
                PLA

                ; Shutdown
                _SoundShutDown
                CLC
                RTL

@error          SEC
                RTL

; 256-byte sine wave (one cycle)
SineWave        DC.B  $80,$83,$86,$89,$8C,$8F,$92,$95
                DC.B  $98,$9B,$9E,$A1,$A4,$A7,$AA,$AD
                ; ... (full 256 bytes of sine wave data)
```

### Example 2: Playing Stereo Sound

```asm
;═══════════════════════════════════════════════════════════════════════════
; Play stereo sound using generators 0 (left) and 1 (right)
;═══════════════════════════════════════════════════════════════════════════

PlayStereo      ENTRY
                ; Setup two parameter blocks - one for each channel
                ; Left channel
                LDA   #<LeftWaveform
                STA   leftParams
                LDA   #>LeftWaveform
                STA   leftParams+2
                ; ... fill rest of left params ...

                ; Right channel
                LDA   #<RightWaveform
                STA   rightParams
                LDA   #>RightWaveform
                STA   rightParams+2
                ; ... fill rest of right params ...

                ; Start left channel (generator 0 = left speaker)
                PushLong #leftParams
                PushLong #$00000001   ; Generator 0
                _FFStartSound
                BCS   @error

                ; Start right channel (generator 1 = right speaker)
                PushLong #rightParams
                PushLong #$00000002   ; Generator 1
                _FFStartSound
                BCS   @error

                ; Both channels now playing in stereo
                CLC
                RTL

@error          SEC
                RTL
```

### Example 3: Sound with Callback

```asm
;═══════════════════════════════════════════════════════════════════════════
; Play sound with completion callback
;═══════════════════════════════════════════════════════════════════════════

PlayWithCallback ENTRY
                ; Set up custom IRQ handler
                PushLong #SoundComplete
                _SetSoundMIRQV

                ; Start sound
                PushLong #paramBlock
                PushLong #$00000001
                _FFStartSound

                ; Sound plays asynchronously
                ; SoundComplete will be called when done
                RTL

;───────────────────────────────────────────────────────────────────────────
; IRQ handler called when sound completes
;───────────────────────────────────────────────────────────────────────────
SoundComplete
                PHP
                PHB
                PHD
                REP   #$30

                ; Check which generator completed
                ; Do any cleanup needed
                ; Maybe start next sound in sequence

                LDA   #1
                STA   >soundDoneFlag  ; Signal main loop

                PLD
                PLB
                PLP
                RTL
```

## Technical Notes

### DOC Oscillator Pairing

```
Stereo Channel Assignment
═══════════════════════════════════════════════════════════════════════════

The DOC routes oscillators to stereo channels based on their number:

    Oscillator      Channel         Output
    ──────────────────────────────────────────────────────────────────────
    0               Channel 0       Left
    1               Channel 1       Right
    2               Channel 2       Left
    3               Channel 3       Right
    ...             ...             ...
    30              Channel 6       Left
    31              Channel 7       Right

    Channels 0-7 are mixed to stereo output:
    - Channels 0, 2, 4, 6 → Left speaker
    - Channels 1, 3, 5, 7 → Right speaker

    For mono playback, use generator 0 (or any even+odd pair at equal volume)
    For stereo, use paired generators (0+1, 2+3, etc.)
```

### Waveform Size Requirements

```
DOC Waveform Size Constraints
═══════════════════════════════════════════════════════════════════════════

    Waveform sizes must be powers of 2:

    Size        Samples     Duration at 26kHz    Use Case
    ──────────────────────────────────────────────────────────────────────
    256         256         ~10ms               Short beeps, clicks
    512         512         ~20ms               Instrument attacks
    1024        1K          ~40ms               Simple tones
    2048        2K          ~80ms               Complex waveforms
    4096        4K          ~157ms              Short samples
    8192        8K          ~315ms              Medium samples
    16384       16K         ~630ms              Long samples
    32768       32K         ~1.26 sec           Maximum per oscillator

    For longer sounds, chain multiple waveforms using nextWavePtr.
```

---
*Documentation Version: 2.0*
