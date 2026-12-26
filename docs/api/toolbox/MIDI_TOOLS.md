# MIDI Tools ($20)

## Overview

| Property | Value |
|----------|-------|
| Tool Number | $20 (32 decimal) |
| Tool Name | MIDI Tools |
| Version | $0103 (System 6.0.1) |
| Introduced | System 5.0 |
| Memory | Loadable Tool |

## Purpose

The MIDI Tools provide device-independent input and output of MIDI (Musical Instrument Digital Interface) data on the Apple IIGS. This tool set enables applications to communicate with MIDI-compatible musical instruments, synthesizers, and other devices through a standardized API that abstracts the underlying hardware.

## Historical Context

MIDI Tools was developed by Don Marsh at Apple in 1987 as a complete MIDI implementation for the Apple IIGS. The tool provides a sophisticated framework for MIDI communication including:

- Device driver abstraction for various MIDI interfaces
- Input/output buffering with interrupt-driven I/O
- Time-stamped MIDI recording and playback
- MIDI file format conversion

Key development history:
- **August 1987**: Initial development
- **November 1987**: Major rewrite with three direct pages, many new calls
- **January 1988**: AppleTalk compatibility fixes
- **October 1988**: TicksPerSec initialization to 13160
- **May 1989**: Version 1.3 release for System 5.0

## Architecture

```
┌─────────────────────────────────────────────────────────────────┐
│                      Application                                 │
│      MidiReadPacket() / MidiWritePacket() / MidiControl()       │
├─────────────────────────────────────────────────────────────────┤
│                      MIDI Tools ($20)                            │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │                   Packet Layer                            │   │
│  │  Packet mode, Standard mode, Raw mode                     │   │
│  │  Running status optimization, System Exclusive handling   │   │
│  └──────────────────────────────────────────────────────────┘   │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │                   Buffer Layer                            │   │
│  │  Input buffer (default 8KB), Output buffer (default 8KB) │   │
│  │  Interrupt-driven I/O, Time stamping                      │   │
│  └──────────────────────────────────────────────────────────┘   │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │                   Clock Layer                             │   │
│  │  DOC oscillator-based timing (76 microsecond resolution) │   │
│  │  Configurable tick frequency (default 13160 Hz)          │   │
│  └──────────────────────────────────────────────────────────┘   │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │                   Driver Layer                            │   │
│  │  Loadable device drivers for different MIDI interfaces   │   │
│  │  Apple MIDI Interface, 6850-based cards                   │   │
│  └──────────────────────────────────────────────────────────┘   │
├─────────────────────────────────────────────────────────────────┤
│                    Sound Manager ($08)                           │
│              DOC (Ensoniq 5503) Interrupts                       │
└─────────────────────────────────────────────────────────────────┘
```

## Data Structures

### MIDI Tools Direct Page Layout

MIDI Tools requires 3 consecutive page-aligned direct pages (768 bytes):

```
Direct Page 1 ($00-$FF): Code Fragments + Driver Variables
┌─────────────────────────────────────────────────────────────────┐
│ Offset │ Size │ Name           │ Description                    │
├────────┼──────┼────────────────┼────────────────────────────────┤
│ $01    │  4   │ MidiBufJml     │ JML BufDispatcher              │
│ $05    │ ~32  │ MidiIntGlue    │ Interrupt service glue code    │
│ $25    │ ~48  │ TimerIntGlue   │ DOC timer interrupt handler    │
│ $55    │ ~16  │ PollInput      │ MIDI input polling routine     │
│ $65    │  5   │ MVPinst        │ Block move instruction         │
│ $6A    │  8   │ ProdosCall     │ ProDOS call glue               │
│ $72    │  4   │ PollBranch     │ BRA instruction patches        │
│ $80    │ 128  │ Driver Area    │ Reserved for device drivers    │
└─────────────────────────────────────────────────────────────────┘

Direct Page 2 ($00-$FF): MIDI Tool Variables
┌─────────────────────────────────────────────────────────────────┐
│ Offset │ Size │ Name           │ Description                    │
├────────┼──────┼────────────────┼────────────────────────────────┤
│ $00    │  2   │ UserId         │ Memory Manager user ID         │
│ $02    │  1   │ DataBank       │ Application's data bank        │
│ $03    │  2   │ DirPage1       │ Address of direct page 1       │
│ $05    │  2   │ DirPage3       │ Address of direct page 3       │
├────────┼──────┼────────────────┼────────────────────────────────┤
│ $07    │  4   │ InBufHandle    │ Input buffer handle            │
│ $0B    │  4   │ InBufAddr      │ Input buffer address           │
│ $0F    │  2   │ InBufSize      │ Input buffer size              │
│ $11    │  2   │ InBufHead      │ Input queue head index         │
│ $13    │  2   │ InBufTail      │ Input queue tail index         │
│ $15    │  2   │ InBufEnd       │ Buffer wrap index              │
│ $17    │  2   │ InBufError     │ Input error code               │
│ $19    │  2   │ InBufMaxChars  │ Max chars in input buffer      │
│ $1B    │  2   │ InputEnabled   │ Input enable flag              │
│ $1D    │  2   │ InputMode      │ Input mode (raw/packet/std)    │
├────────┼──────┼────────────────┼────────────────────────────────┤
│ $1F    │  4   │ OutBufHandle   │ Output buffer handle           │
│ $23    │  4   │ OutBufAddr     │ Output buffer address          │
│ $27    │  2   │ OutBufSize     │ Output buffer size             │
│ $29    │  2   │ OutBufHead     │ Output queue head index        │
│ $2B    │  2   │ OutBufTail     │ Output queue tail index        │
│ $2D    │  2   │ OutBufEnd      │ Buffer wrap index              │
│ $2F    │  2   │ OutBufMaxChars │ Max chars in output buffer     │
│ $31    │  2   │ OutputEnabled  │ Output enable flag             │
│ $33    │  2   │ OutputMode     │ Output mode (raw/packet/std)   │
│ $35    │  2   │ OutputStat     │ Running status optimization    │
│ $37    │  2   │ OutputDelay    │ Delay between output packets   │
├────────┼──────┼────────────────┼────────────────────────────────┤
│ $39    │  3   │ RealTimeVec    │ Real-time message vector       │
│ $3C    │  3   │ ErrorVec       │ Error handler vector           │
│ $3F    │  3   │ InputVec       │ Input interrupt vector         │
│ $42    │  3   │ OutputVec      │ Output interrupt vector        │
├────────┼──────┼────────────────┼────────────────────────────────┤
│ $45    │  2   │ MidiGenerator  │ DOC generator for timer        │
│ $47    │  1   │ MidiOsc        │ DOC oscillator for timer       │
│ $48    │  1   │ TimerData      │ DOC waveform sample register   │
│ $49    │  4   │ Timer          │ Time stamp clock value         │
│ $4D    │  2   │ TimerEnabled   │ Clock running flag             │
│ $4F    │  2   │ TicksPerSec    │ Clock frequency                │
├────────┼──────┼────────────────┼────────────────────────────────┤
│ ...    │ ~48  │ DriverTable    │ Copy of device driver vectors  │
└─────────────────────────────────────────────────────────────────┘

Direct Page 3 ($00-$FF): Note Tracking
┌─────────────────────────────────────────────────────────────────┐
│ Offset │ Size │ Name           │ Description                    │
├────────┼──────┼────────────────┼────────────────────────────────┤
│ $00    │ 256  │ NotePad        │ Note on/off status array       │
│        │      │                │ Used for automatic note-off    │
└─────────────────────────────────────────────────────────────────┘
```

### MIDI Input Polling Vector

```
MidiInputPoll ($E101B2):
  Contains RTL initially, modified to JSL to driver polling routine
  when a device driver is loaded. Used for non-interrupt MIDI input.
```

### I/O Modes

| Value | Name | Description |
|-------|------|-------------|
| 0 | miRawMode | Raw byte-by-byte I/O |
| 1 | miPacketMode | MIDI packets with length prefix |
| 2 | miStandardMode | Standard MIDI file format |

### Device Driver Interface

Device drivers must export a table of entry points:

```
Driver Table (dt_size bytes):
┌─────────────────────────────────────────────────────────────────┐
│ Offset │ Size │ Name           │ Description                    │
├────────┼──────┼────────────────┼────────────────────────────────┤
│ $00    │  4   │ dt_init        │ Initialization routine - 1     │
│ $04    │  4   │ dt_shutdown    │ Shutdown routine - 1           │
│ $08    │  4   │ dt_reset       │ Reset routine - 1              │
│ $0C    │  4   │ dt_inthandler  │ Interrupt handler - 1          │
│ $10    │  4   │ dt_pollrecv    │ Poll receiver routine - 1      │
│ $14    │  4   │ dt_recvinton   │ Enable receive interrupts - 1  │
│ $18    │  4   │ dt_recvintoff  │ Disable receive interrupts - 1 │
│ $1C    │  4   │ dt_pollxmit    │ Poll transmitter routine - 1   │
│ $20    │  4   │ dt_xmitinton   │ Enable transmit interrupts - 1 │
│ $24    │  4   │ dt_xmitintoff  │ Disable transmit interrupts - 1│
│ $28    │  4   │ dt_reserved1   │ Reserved                       │
│ $2C    │  4   │ dt_reserved2   │ Reserved                       │
└─────────────────────────────────────────────────────────────────┘

Driver file type: $BB, Aux type: $0300
```

## Entry Points

### Tool Call Table

| Number | Function | Description |
|--------|----------|-------------|
| $0120 | MidiBoot | Initialize at boot |
| $0220 | MidiStartUp | Start MIDI tool |
| $0320 | MidiShutDown | Shut down MIDI tool |
| $0420 | MidiVersion | Return version number |
| $0520 | MidiReset | Reset MIDI state |
| $0620 | MidiStatus | Return status |
| $0720 | Reserved | Not implemented |
| $0820 | Reserved | Not implemented |
| $0920 | MidiControl | Various control functions |
| $0A20 | MidiDevice | Device driver functions |
| $0B20 | MidiClock | Time stamp clock functions |
| $0C20 | MidiInfo | Various information queries |
| $0D20 | MidiReadPacket | Read one MIDI packet |
| $0E20 | MidiWritePacket | Write one MIDI packet |
| $0F20 | MidiRecordSeq | Record a MIDI sequence |
| $1020 | MidiStopRecord | Stop recording |
| $1120 | MidiPlaySeq | Play a MIDI sequence |
| $1220 | MidiStopPlay | Stop playback |
| $1320 | MidiConvert | Convert MIDI packets/files |

## Function Reference

### Lifecycle Functions

#### MidiBoot ($0120)
```
MidiBoot()

Inputs:  None
Outputs: A = 0 (no error)
         Carry clear

Called when MIDI Tools is first loaded. Initializes the
MIDI input polling vector to RTL.
```

#### MidiStartUp ($0220)
```
MidiStartUp(userId, directPages)

Inputs:  userId     - Word: Memory Manager user ID
         directPages - Word: Address of 3 page-aligned direct pages
Outputs: A = error code
         Carry set if error

Starts the MIDI Tools with specified workspace. Allocates
a DOC oscillator for the time stamp clock and initializes
all internal variables.
```

#### MidiShutDown ($0320)
```
MidiShutDown()

Inputs:  None
Outputs: A = 0 (no error)
         Carry clear

Shuts down MIDI Tools: stops the clock, unloads the
device driver, disposes of buffers, and restores the
DOC interrupt vector.
```

#### MidiVersion ($0420)
```
MidiVersion(): version

Inputs:  None
Outputs: A = version number ($0103)

Returns the MIDI Tools version number.
```

#### MidiReset ($0520)
```
MidiReset()

Inputs:  None
Outputs: A = 0 (no error)
         Carry clear

Resets MIDI Tools state. Called on system reset.
```

#### MidiStatus ($0620)
```
MidiStatus(): status

Inputs:  None
Outputs: A = status ($FFFF if active, $0000 if inactive)

Returns whether MIDI Tools is currently started.
```

### Control Functions

#### MidiControl ($0920)
```
MidiControl(function, ...)

Inputs:  function - Word: Control function code
         ...      - Additional parameters depend on function
Outputs: A = error code
         Carry set if error

Performs various control operations based on function code:

| Code | Name | Description |
|------|------|-------------|
| 0 | miSetRTVec | Set real-time message vector |
| 1 | miSetErrVec | Set error vector |
| 2 | miSetInBuf | Allocate input buffer |
| 3 | miSetOutBuf | Allocate output buffer |
| 4 | miStartInput | Enable MIDI input |
| 5 | miStartOutput | Enable MIDI output |
| 6 | miStopInput | Disable MIDI input |
| 7 | miStopOutput | Disable MIDI output |
| 8 | miFlushInput | Discard input buffer contents |
| 9 | miFlushOutput | Discard output buffer contents |
| 10 | miFlushPacket | Discard next input packet |
| 11 | miWaitOutput | Wait for output buffer to empty |
| 12 | miSetInMode | Set input mode (raw/packet/std) |
| 13 | miSetOutMode | Set output mode (raw/packet/std) |
| 14 | miClrNotePad | Clear notes-on tracking |
| 15 | miSetDelay | Set delay between output packets |
| 16 | miOutputStat | Enable/disable running status |
| 17 | miIgnoreSysEx | Ignore/buffer system exclusive |
```

#### MidiDevice ($0A20)
```
MidiDevice(function, ...)

Inputs:  function - Word: Device function code
         ...      - Additional parameters depend on function
Outputs: A = error code
         Carry set if error

Device driver management functions:

| Code | Name | Description |
|------|------|-------------|
| 0 | miSelectDrvr | Display driver selection dialog |
| 1 | miLoadDrvr | Load and initialize a device driver |
| 2 | miUnloadDrvr | Shutdown and unload device driver |
```

#### MidiClock ($0B20)
```
MidiClock(function, ...)

Inputs:  function - Word: Clock function code
         ...      - Additional parameters depend on function
Outputs: A = error code
         Carry set if error

Time stamp clock functions:

| Code | Name | Description |
|------|------|-------------|
| 0 | miSetClock | Set clock value |
| 1 | miStartClock | Start the clock |
| 2 | miStopClock | Stop the clock |
| 3 | miSetFreq | Set clock frequency |

The clock uses a DOC oscillator to generate ticks at
approximately 76 microsecond intervals (13160 ticks/second).
```

### Information Functions

#### MidiInfo ($0C20)
```
MidiInfo(selector): info

Inputs:  selector - Word: Information selector
Outputs: A/X = requested information

Returns various information:

| Code | Name | Description |
|------|------|-------------|
| 0 | miNextPktLen | Length of next input packet |
| 1 | miInputChars | Characters in input buffer |
| 2 | miOutputChars | Characters in output buffer |
| 3 | miMaxInChars | Max input buffer capacity |
| 4 | miMaxOutChars | Max output buffer capacity |
| 5 | miRecordAddr | Recording address |
| 6 | miPlayAddr | Playback address |
| 7 | miClockValue | Current clock value |
| 8 | miClockFreq | Clock ticks per second |
```

### I/O Functions

#### MidiReadPacket ($0D20)
```
MidiReadPacket(arrayPtr, poll): error

Inputs:  arrayPtr - Long: Pointer to packet array
         poll     - Word: Poll input during read
Outputs: A = error code
         Carry set if error

Reads one MIDI packet from the input buffer into the
specified array. The array receives the packet in the
format determined by the current input mode.
```

#### MidiWritePacket ($0E20)
```
MidiWritePacket(arrayPtr, poll): error

Inputs:  arrayPtr - Long: Pointer to packet array
         poll     - Word: Poll input during write
Outputs: A = error code
         Carry set if error

Writes one MIDI packet from the specified array to the
output buffer for transmission.
```

### Sequence Functions

#### MidiRecordSeq ($0F20)
```
MidiRecordSeq(recordPtr)

Inputs:  recordPtr - Long: Pointer to recording parameters
Outputs: A = error code
         Carry set if error

Starts recording MIDI input to memory or disk.
```

#### MidiStopRecord ($1020)
```
MidiStopRecord()

Inputs:  None
Outputs: A = error code
         Carry set if error

Stops an active recording session.
```

#### MidiPlaySeq ($1120)
```
MidiPlaySeq(playPtr)

Inputs:  playPtr - Long: Pointer to playback parameters
Outputs: A = error code
         Carry set if error

Starts playing a MIDI sequence from memory or disk.
```

#### MidiStopPlay ($1220)
```
MidiStopPlay()

Inputs:  None
Outputs: A = error code
         Carry set if error

Stops an active playback session.
```

#### MidiConvert ($1320)
```
MidiConvert(convertPtr)

Inputs:  convertPtr - Long: Pointer to conversion parameters
Outputs: A = error code
         Carry set if error

Converts between MIDI packet formats and MIDI file formats.
```

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $2000 | miStartUpErr | MIDI Tools not started |
| $2001 | miPacketErr | Incorrect packet length received |
| $2002 | miArrayErr | Array size incorrect |
| $2003 | miFullBufErr | Buffer full error |
| $2004 | miToolsErr | Required tools inactive/wrong version |
| $2005 | miOutOffErr | Output must be enabled for flush |
| $2007 | miNoBufErr | No buffer allocated |
| $2008 | miDriverErr | File not a MIDI device driver |
| $2009 | miBadFreqErr | Cannot set clock to requested frequency |
| $200A | miClockErr | Clock counter wrapped to zero |
| $200B | miConflictErr | Processes competing for MIDI input |
| $200C | miNoDevErr | No device driver loaded |

### Device Driver Errors

| Code | Name | Description |
|------|------|-------------|
| $2080 | miDevNotAvail | Device not available |
| $2081 | miDevSlotBusy | Given slot is already in use |
| $2082 | miDevBusy | Device is already in use |
| $2083 | miDevOverrun | Device overrun by incoming data |
| $2084 | miDevNoConnect | No connection to MIDI |
| $2085 | miDevReadErr | Framing error in received data |
| $2086 | miDevVersion | ROM/machine incompatible with driver |
| $2087 | miDevIntHndlr | Conflicting interrupt handler installed |

## Implementation Notes

### MIDI Protocol

MIDI data is transmitted at 31.25 Kbaud as 8-bit bytes with 1 start bit,
8 data bits, and 1 stop bit (no parity). The MIDI protocol uses:

- Status bytes ($80-$FF) indicate message type
- Data bytes ($00-$7F) contain parameter values
- Running status optimization reuses the last status byte
- System Exclusive messages ($F0-$F7) can be any length

### Timing Precision

The time stamp clock uses the DOC (Ensoniq 5503) oscillator to
generate interrupts at approximately 76 microseconds (13160 Hz).
This provides sufficient resolution for MIDI timing which requires
approximately 1ms precision for musical synchronization.

### Buffer Management

- Default input buffer: 8192 bytes
- Default output buffer: 8192 bytes
- Maximum buffer size: 32767 bytes (hard-coded limit)
- Buffers use circular queue management
- Average MIDI record size: ~10 bytes (3 bytes MIDI + 2 length + 4 time + 1 error)

### Interrupt Handling

MIDI Tools patches into the DOC oscillator interrupt chain:
1. Polls MIDI input to prevent data loss
2. Checks if the interrupt is from the timing oscillator
3. Increments time stamp clock if it's the MIDI timer
4. Passes other oscillator interrupts to Sound Manager

### Device Driver Loading

Device drivers are ProDOS files:
- File type: $BB
- Auxiliary type: $0300
- User ID for loading: $4100 + tool number ($4120)
- Buffer allocation user ID: $4200 + tool number ($4220)

## Version History

| Version | Date | Changes |
|---------|------|---------|
| $0100 | 1987 | Initial development |
| $0101 | 1987 | Three direct pages, new calls |
| $0102 | 1988 | AppleTalk compatibility, TicksPerSec |
| $0103 | 1989 | System 5.0 release |

## See Also

- MIDI Synth ($23) - MIDI synthesis with DOC chip
- Sound Manager ($08) - Audio playback
- Note Synthesizer ($19) - Music synthesis

---
*MIDI Tools Documentation*
