# MIDI Synthesizer Equates (Tool #35/$23)

| Property | Value |
|----------|-------|
| Component | MIDI Synthesizer Equates (Tool #35/$23) |
| Tool Number | $23 (35) |
| ROM Versions | 1.0 |
| Source Files | `GSToolbox/MIDISynth/` |


Source: `GSToolbox/MIDISynth/`
Version: 1.0
Tool Number: $23 (35)

## Constants

| Name | Value | Description |
|------|-------|-------------|
| MSToolNum | $23 | Tool set number (35) |
| MSVersion | $0100 | Version 1.0 |
| no_of_Gen | 7 | Stereo oscillator pairs |
| Timer_Osc | $1F | Timer oscillator |
| Metro_Osc | $1E | Metronome oscillator |
| BufLen | 1024 | Input buffer size |
| QueueSize | 128 | Event queue size |
| DPforNS | $400 | Direct page size |

## Envelope Record (16 bytes)

| Offset | Name | Range | Description |
|--------|------|-------|-------------|
| $00 | Vatk | 0-127 | Attack level |
| $01 | Atk | 0-31 | Attack rate |
| $02 | Vd1 | 0-127 | Decay 1 level |
| $03 | Dk1 | 0-31 | Decay 1 rate |
| $04 | Vd2 | 0-127 | Decay 2 level |
| $05 | Dk2 | 0-31 | Decay 2 rate |
| $06 | Sus | 0-127 | Sustain level |
| $07 | Dk3 | 0-31 | Sustain rate |
| $08 | Vr1 | 0-127 | Release 1 level |
| $09 | Rel1 | 0-31 | Release 1 rate |
| $0A | Vr2 | 0-127 | Release 2 level |
| $0B | Rel2 | 0-31 | Release 2 rate |
| $0C | Rel3 | 0-31 | Release 3 rate |
| $0D | DecayKbd | 0-9 | Key decay gain |
| $0E | Vsens | 0-10 | Velocity sensitivity |
| $0F | PBend | 0-11 | Pitch bend range |

## Oscillator Record (16 bytes)

| Offset | Name | Range | Description |
|--------|------|-------|-------------|
| $00 | TopKey | 0-127 | Top MIDI key |
| $01 | Alg | 0-5 | Algorithm code |
| $02 | Channel | 0-7 | DOC channel |
| $03 | Detune | 0-63 | Detune amount |
| $04 | AddrA | 0-255 | Osc A wave address |
| $05 | SizeA | 0-7 | Osc A wave size |
| $06 | iVolA | 0-127 | Osc A volume |
| $07 | OctA | 0-6 | Osc A octave |
| $08 | SemiA | 0-11 | Osc A semitone |
| $09 | FineA | 0-63 | Osc A fine tune |
| $0A | AddrB | 0-255 | Osc B wave address |
| $0B | SizeB | 0-5 | Osc B wave size |
| $0C | iVolB | 0-127 | Osc B volume |
| $0D | OctB | 0-6 | Osc B octave |
| $0E | SemiB | 0-11 | Osc B semitone |
| $0F | FineB | 0-63 | Osc B fine tune |

## Algorithm Codes

| Value | Description |
|-------|-------------|
| 0 | A loop, B loop |
| 1 | A 1-shot, B loop |
| 2 | A 1-shot, B 1-shot |
| 3 | A swap, B loop (halted) |
| 4 | A swap, B 1-shot (halted) |
| 5 | A swap, B swap (halted) |

## VCB Structure (64 bytes)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | I_Ptr | 4 | Instrument pointer |
| $04 | env_lim | 2 | Envelope breakpoint |
| $06 | next_seg | 2 | Next segment offset |
| $08 | env_inc | 2 | Envelope step |
| $0A | env_cur | 2 | Current envelope |
| $0C | volA | 2 | Osc A volume |
| $0E | volB | 2 | Osc B volume |
| $10 | vcbCH | 2 | Channel x 2 |
| $12 | sus_flag | 2 | Sustain flag |
| $20 | vfreqA | 2 | Frequency A |
| $22 | vfreqB | 2 | Frequency B |
| $28 | PBaddr | 2 | Pitch bend address |
| $2A | PBflag | 2 | Pitch bend flag |

## Sequencer Flags

| Value | Name | Description |
|-------|------|-------------|
| $0100 | F_Play | Playback active |
| $0200 | F_Record | Recording active |
| $0400 | F_clock | External clock |
| $0800 | F_Metro | Metronome enabled |
| $1000 | F_KStart | Key start mode |

## MIDI Status Bytes

| Value | Name | Description |
|-------|------|-------------|
| $80 | Midi_Note_Off | Note Off |
| $90 | Midi_Note_On | Note On |
| $B0 | Ctrl_Change | Controller |
| $C0 | Pgm_Change | Program |
| $E0 | Pitch_Bend | Pitch wheel |
| $F0 | SysEx | System Exclusive |
| $F7 | EOX | End SysEx |
| $F8 | MIDITiming | Clock |
| $FA | MIDIStart | Start |
| $FB | MIDICont | Continue |
| $FC | MIDIStop | Stop |

## MIDI Controllers

| Value | Name | Description |
|-------|------|-------------|
| $07 | Midi_Volume | Volume |
| $40 | Sus_Switch | Sustain pedal |

## Error Codes ($23xx)

| Value | Name | Description |
|-------|------|-------------|
| $2301 | errStarted | Already started |
| $2302 | errNotStarted | Not started |
| $2303 | NoDPError | No DP memory |
| $2304 | NoMemError | No memory |
| $2305 | MiscToolError | Misc tools error |
| $2306 | SoundError | Sound tools error |
| $2307 | GenError | Generator in use |
| $2308 | IllegalPort | Invalid port |
| $2309 | SlotBusy | Port busy |
| $230A | RangeError | Out of range |
| $230B | MQFull | MIDI queue full |
| $230C | RecBufFull | Record buffer full |
| $230D | MIDIoutOff | MIDI out disabled |
| $230E | MessageError | SysEx error |
| $230F | MIDIBufFull | Output buffer full |
| $2310 | noMIDIDriver | No driver |
| $2311 | DriverAlreadySet | Driver set |

## References

- GSToolbox/MIDISynth/
- Apple IIGS Toolbox Reference Volume 3