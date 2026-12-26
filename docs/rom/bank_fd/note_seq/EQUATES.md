# Note Sequencer Equates (Tool #26/$1A)

| Property | Value |
|----------|-------|
| Component | Note Sequencer Equates (Tool #26/$1A) |
| Tool Number | $1A (26) |
| Address Range | $FDD800 - $FDDFFF |
| Size | 2,048 bytes |
| Source Files | `GSToolbox/NoteSeq/` |


Source: `GSToolbox/NoteSeq/`
Tool Number: $1A (26)

## Constants

| Name | Value | Description |
|------|-------|-------------|
| NSeqToolNum | $1A | Tool set number (26) |

## Direct Page Layout (First 10 bytes - Application Accessible)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | doneflag | 2 | Sequence completed flag |
| $02 | flag1-8 | 8 | User flags |
| $0A | inpattp | 2 | In pattern flag |
| $0C | mode | 2 | Sequencer mode |

## Internal Direct Page Variables

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $0E | tickfract | 2 | Fractional tick |
| $10 | tickcount | 2 | Tick count |
| $12 | increment | 2 | Fracts per count |
| $14 | d1-d3 | 12 | Scratch registers |
| $20 | seq | 4 | Current sequence pointer |
| $24 | curphrase | 2 | Current pattern in phrase |
| $26 | curpatt | 2 | Current seq item |
| $28 | level | 2 | Phrase table depth |
| $2A | delaytime | 2 | Restart tick count |
| $2C | complrout | 4 | Completion routine |
| $30 | mididp | 2 | MIDI tool DP |
| $32 | numinsts | 2 | Number of instruments |
| $34 | insttab | 4 | Instrument table |
| $38 | RelAddr | 2 | Relative address base |
| $3A | MyFlags | 2 | Internal flags |
| $3C | errhandlr | 4 | Error handler |
| $40 | databank | 2 | User data bank |
| $42 | SysExlDB | 2 | SysEx data bank |
| $44 | SeqItem | 4 | Current sequence item |
| $48 | maxduration | 2 | Maximum note duration |

## Phrase Table Entry (8 bytes)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | phrase_low | 2 | Phrase pointer low |
| $02 | phrase_hi | 2 | Phrase pointer high |
| $04 | index | 2 | Current position |
| $06 | scratch | 2 | Working storage |

## Generator Table Entry (5 bytes)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | duration | 2 | Note duration remaining |
| $02 | semitone | 2 | MIDI note number |
| $04 | track | 1 | Track number |

## Track Info Entry (8 bytes)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | priority | 2 | Voice priority |
| $02 | scratch | 2 | MIDI ch/flag |
| $04 | instrument | 4 | Instrument pointer |

## Generator Table Flags

| Value | Name | Description |
|-------|------|-------------|
| $8000 | ignoreint | Ignore interrupt |
| $7FFF | notignoreint | Clear ignore flag |
| $4000 | trytoquit | Attempt stop |
| $BFFF | nottrytoquit | Clear quit flag |

## MIDI Message Types

| Value | Name | Description |
|-------|------|-------------|
| $80 | NoteOff | Note Off |
| $90 | NoteOn | Note On |
| $B0 | ControlChange | Controller |
| $C0 | ProgramChange | Program |
| $E0 | PitchBend | Pitch wheel |
| $FA | Start | MIDI Start |
| $FB | Continue | MIDI Continue |
| $FC | Stop | MIDI Stop |
| $F8 | TimingClock | Clock tick |

## References

- GSToolbox/NoteSeq/
- Apple IIGS Toolbox Reference Volume 3