# MIDI Tools Documentation (Tool #32/$20)

| Property | Value |
|----------|-------|
| Component | MIDI Tools Documentation (Tool #32/$20) |
| Tool Number | $20 (32) |
| Location | Banks $FD-$FE (Toolbox) |
| ROM Versions | 1.03 |
| Source Files | `GSToolbox/Midi/` |


Source: `GSToolbox/Midi/`
ROM Location: Banks $FD-$FE (Toolbox)
Version: 1.03
Tool Number: $20 (32)

## Overview

The MIDI Tools provide comprehensive MIDI (Musical Instrument Digital Interface) support for the Apple IIGS. They handle MIDI input/output, timing, device drivers, and synchronization with the Ensoniq DOC sound chip.

### Key Features

1. **MIDI I/O** - Receive and transmit MIDI data
2. **Buffered I/O** - 8KB input/output buffers
3. **Timing** - High-resolution time stamping
4. **Device drivers** - Pluggable MIDI interface support
5. **Packet handling** - MIDI message parsing

## Architecture

### Buffer System

```
Buffer Configuration:
  Default size: 8192 bytes each
  Maximum size: 32767 bytes
  Circular buffer with head/tail pointers
  Overflow detection and error reporting
```

### Timer System

```
MIDI Timer:
  Uses DOC oscillator for timing
  Default: 13160 ticks/second (76 us)
  Time stamps on received messages
  Synchronized playback timing
```

### Driver Architecture

```
Device Driver Table:
  - Initialize/Shutdown
  - Interrupt handler
  - Poll receive/transmit
  - Enable/disable interrupts

Drivers are loadable modules
Installed in */System/Drivers/
```

## Tool Calls

### Initialization

| Call | Number | Description |
|------|--------|-------------|
| MidiBootInit | $0120 | Boot initialization |
| MidiStartUp | $0220 | Initialize MIDI |
| MidiShutDown | $0320 | Release MIDI |
| MidiVersion | $0420 | Returns $0103 |
| MidiStatus | $0520 | Returns active status |
| MidiReset | $0620 | Reset |

### Device Management

| Call | Number | Description |
|------|--------|-------------|
| MidiLoadDriver | $0920 | Load MIDI driver |
| MidiUnloadDriver | $0A20 | Unload driver |
| MidiInfo | $0B20 | Get MIDI info |

### Input Operations

| Call | Number | Description |
|------|--------|-------------|
| MidiInputPoll | $0C20 | Poll for input |
| MidiReadPacket | $0D20 | Read MIDI packet |
| MidiInputEnable | $0E20 | Enable/disable input |
| MidiSetInBuf | $0F20 | Set input buffer size |
| MidiClearInput | $1020 | Clear input buffer |

### Output Operations

| Call | Number | Description |
|------|--------|-------------|
| MidiWritePacket | $1120 | Write MIDI packet |
| MidiOutputEnable | $1220 | Enable/disable output |
| MidiSetOutBuf | $1320 | Set output buffer size |
| MidiFlush | $1420 | Flush output |

### Timing

| Call | Number | Description |
|------|--------|-------------|
| MidiClock | $1520 | Start/stop clock |
| MidiGetTime | $1620 | Get time stamp |
| MidiSetTime | $1720 | Set time stamp |

### Vectors

| Call | Number | Description |
|------|--------|-------------|
| MidiSetRecVec | $1820 | Set receive vector |
| MidiSetXmitVec | $1920 | Set transmit vector |
| MidiSetTimerVec | $1A20 | Set timer vector |

## MIDI Modes

### Input Modes

```
Raw Mode:
  - Bytes passed unchanged
  - No parsing or filtering
  - Application handles messages

Packet Mode:
  - Messages parsed into packets
  - Status bytes tracked
  - System messages separated

Standard Mode:
  - Full MIDI protocol
  - Running status handled
  - Time stamps added
```

### Output Modes

```
Raw Mode:
  - Bytes sent unchanged
  - No formatting

Packet Mode:
  - Messages formatted
  - Status bytes managed

Standard Mode:
  - Running status optimization
  - Timing synchronization
```

## Note Tracking

```
NotePad (256 bytes):
  - Tracks note on/off state
  - Used for flush operation
  - One bit per note per channel
  - MidiFlush sends note-offs
```

## Available Drivers

### Apple.Midi

```
Apple MIDI Interface:
  - Standard Apple MIDI card
  - Located in */System/Drivers/
  - Default driver
```

### Card6850.Midi

```
Generic 6850 UART:
  - Third-party MIDI cards
  - 6850 UART compatibility
  - Configurable base address
```

## Usage Patterns

### Basic MIDI Input

```
; Start MIDI
  pea   UserID
  _MidiStartUp

; Load driver
  pea   DriverPath|-16
  pea   DriverPath
  _MidiLoadDriver

; Enable input
  pea   1            ; Enable
  _MidiInputEnable

; Read packet
  pea   Buffer|-16
  pea   Buffer
  _MidiReadPacket
```

### Basic MIDI Output

```
; Enable output
  pea   1            ; Enable
  _MidiOutputEnable

; Write packet
  pea   Packet|-16
  pea   Packet
  pea   3            ; 3 bytes
  _MidiWritePacket
```

## Source Files

| File | Description |
|------|-------------|
| midi.equ.aii | MIDI equates |
| midi.buffer.aii | Buffer management |
| midi.clock.aii | Timing |
| midi.control.aii | Control |
| midi.device.aii | Device interface |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| Sound Manager | DOC access |
| Note Synthesizer | Note playback |
| Note Sequencer | MIDI sequencing |
| Misc Tools | Interrupt handling |

## References

- GSToolbox/Midi/
- Apple IIGS Toolbox Reference Volume 3