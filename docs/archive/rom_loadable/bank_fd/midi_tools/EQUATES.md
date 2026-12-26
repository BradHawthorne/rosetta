# MIDI Tools Equates (Tool #32/$20)

| Property | Value |
|----------|-------|
| Component | MIDI Tools Equates (Tool #32/$20) |
| Tool Number | $20 (32) |
| ROM Versions | 1.03 |
| Source Files | `GSToolbox/Midi/` |


Source: `GSToolbox/Midi/`
Version: 1.03
Tool Number: $20 (32)

## Constants

| Name | Value | Description |
|------|-------|-------------|
| MidiToolNum | $20 | Tool set number (32) |
| MidiVerNum | $0103 | Version 1.03 |
| MidiMode | 4 | DOC generator mode |
| DefClkFreq | 13160 | Default clock (76 microseconds) |

## Buffer Configuration

| Name | Value | Description |
|------|-------|-------------|
| InBufSizeDflt | 8192 | Default input buffer |
| OutBufSizeDflt | 8192 | Default output buffer |
| MaxBufSize | 32767 | Maximum buffer size |
| AveDataSize | 10 | Average MIDI record size |

## Hardware Registers

| Address | Name | Description |
|---------|------|-------------|
| $E1C03C | SGctrl | Sound GLU control |
| $E1C03D | SGdata | Sound GLU data |
| $E1C03E | SGadrl | Sound GLU address low |
| $E100CA | IRQ_Volume | DOC volume save |
| $E1C02D | SltROMSel | Slot ROM select |
| $E1C036 | CYAREG | Speed control |

## Direct Page 1 (Code/Driver)

| Offset | Name | Description |
|--------|------|-------------|
| $01 | MidiBufJml | JML BufDispatcher |
| $05 | MidiIntGlue | Interrupt handler glue |
| var | TimerIntGlue | DOC timer interrupt |
| var | PollInput | Poll MIDI input |
| var | MVPinst | MVP block move |
| var | ProdosCall | ProDOS call glue |
| $7E | PollBranch | Polling enable branch |
| $80+ | (driver) | Device driver use |

## Direct Page 2 (Variables)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | UserId | 2 | Memory manager ID |
| $02 | DataBank | 1 | Application data bank |
| $03 | DirPage1 | 2 | Direct page 1 address |
| $05 | DirPage3 | 2 | Direct page 3 address |

### Input Buffer Variables

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $07 | InBufHandle | 4 | Input buffer handle |
| $0B | InBufAddr | 4 | Input buffer address |
| $0F | InBufSize | 2 | Input buffer size |
| $11 | InBufHead | 2 | Head index |
| $13 | InBufTail | 2 | Tail index |
| $15 | InBufEnd | 2 | Wrap index |
| $17 | InBufError | 2 | Input error code |
| $19 | InBufMaxChars | 2 | Maximum characters |
| $1B | InBufFull | 2 | Buffer overflow flag |
| $1D | InputEnabled | 2 | Input enabled flag |
| $1F | InputMode | 2 | Raw/packet/standard |

### Output Buffer Variables

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| var | OutBufHandle | 4 | Output buffer handle |
| var | OutBufAddr | 4 | Output buffer address |
| var | OutBufSize | 2 | Output buffer size |
| var | OutputEnabled | 2 | Output enabled flag |
| var | OutputMode | 2 | Raw/packet/standard |
| var | OutputStat | 2 | Running status enable |

### Timing Variables

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| var | MidiGenerator | 2 | DOC generator for timer |
| var | MidiOsc | 1 | DOC oscillator |
| var | Timer | 4 | Time stamp clock |
| var | TimerEnabled | 2 | Clock enabled flag |
| var | TicksPerSec | 2 | Clock frequency |

### Vectors

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| var | RealTimeVec | 3 | Real-time MIDI vector |
| var | ErrorVec | 3 | Error vector |
| var | InputVec | 3 | Input packet vector |
| var | OutputVec | 3 | Output packet vector |

## Direct Page 3 (Note Tracking)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | NotePad | 256 | Note on/off status |

## Device Driver Table

| Entry | Name | Description |
|-------|------|-------------|
| dt_init | Initialize | Initialization routine |
| dt_shutdown | Shutdown | Shutdown routine |
| dt_reset | Reset | Reset routine |
| dt_inthandler | IntHandler | Interrupt handler |
| dt_pollrecv | PollRecv | Poll receiver |
| dt_recvinton | RecvIntOn | Enable receive ints |
| dt_recvintoff | RecvIntOff | Disable receive ints |
| dt_pollxmit | PollXmit | Poll transmitter |
| dt_xmitinton | XmitIntOn | Enable transmit ints |
| dt_xmitintoff | XmitIntOff | Disable transmit ints |
| dt_reserved1 | Reserved | Reserved |
| dt_reserved2 | Reserved | Reserved |

## MIDI Message Constants

| Value | Name | Description |
|-------|------|-------------|
| $F0 | StartSysExcl | Start System Exclusive |
| $F7 | EndSysExcl | End System Exclusive |
| $80 | NoteOff | Note Off (channel 0) |
| $90 | NoteOn | Note On (channel 0) |
| $A0 | PolyPressure | Polyphonic pressure |
| $B0 | ControlChange | Control change |
| $C0 | ProgramChange | Program change |
| $D0 | ChannelPressure | Channel pressure |
| $E0 | PitchBend | Pitch bend |
| $F8 | TimingClock | Timing clock |
| $FA | Start | Start |
| $FB | Continue | Continue |
| $FC | Stop | Stop |
| $FE | ActiveSensing | Active sensing |
| $FF | SystemReset | System reset |

## Input Modes

| Value | Name | Description |
|-------|------|-------------|
| 0 | midiRaw | Pass bytes unchanged |
| 1 | midiPacket | Parse into messages |
| 2 | midiStandard | Standard MIDI format |

## Output Modes

| Value | Name | Description |
|-------|------|-------------|
| 0 | midiRaw | Send bytes unchanged |
| 1 | midiPacket | Format as messages |
| 2 | midiStandard | Standard with timing |

## Error Codes ($20xx)

| Value | Name | Description |
|-------|------|-------------|
| $2001 | midiNoDevice | No MIDI device |
| $2002 | midiNotStarted | Not initialized |
| $2003 | midiBufferErr | Buffer error |
| $2004 | midiOverrun | Input overrun |

## Available Drivers

| Name | Description |
|------|-------------|
| Apple.Midi | Apple MIDI Interface |
| Card6850.Midi | Generic 6850 UART |

## References

- GSToolbox/Midi/
- Apple IIGS Toolbox Reference Volume 3