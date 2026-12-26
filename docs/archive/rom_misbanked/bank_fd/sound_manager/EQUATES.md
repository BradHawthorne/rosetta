# Sound Manager Equates (Tool #08)

| Property | Value |
|----------|-------|
| Component | Sound Manager Equates (Tool #08) |
| Tool Number | $08 |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/Sound/Snd.Equ.aii` |


Source: `GSToolbox/Sound/Snd.Equ.aii`
Version: 3.0
Tool Number: $08

## Constants

| Name | Value | Description |
|------|-------|-------------|
| MyToolNum | $08 | Sound Tool number |
| Version | $0300 | Version 3.0 (new ROM) |
| Version_patch | $0303 | Patch version |
| ffsynth_mode | $01 | Free-form synthesizer mode |

## Sound GLU Registers

| Address | Name | Description |
|---------|------|-------------|
| $C03C | SGCtrl | Sound GLU control register |
| $C03D | SGData | Sound GLU data register |
| $C03E | SGAdrl | Sound GLU address low |
| $C03F | SGAdrH | Sound GLU address high |

### GLU Status Bits

| Value | Name | Description |
|-------|------|-------------|
| $0F | Gvol | Volume bits 0-3 |
| $20 | GPtrInc | Pointer auto-increment enable |
| $00 | GPtrNoInc | No auto-increment |
| $40 | GRAMSel | Select DOC RAM |
| $00 | GRegSel | Select DOC registers |
| $80 | GBusy | GLU busy flag |
| $20 | auto_incr | Sound GLU auto-increment enable |

## Ensoniq DOC Registers

| Offset | Name | Description |
|--------|------|-------------|
| $00+osc | EFreqLo | Frequency low byte (per oscillator) |
| $20+osc | EFreqHi | Frequency high byte |
| $40+osc | EVol | Volume (0-255) |
| $60+osc | EWavDat | Waveform sample data |
| $80+osc | EWavPage | Waveform table start page |
| $A0+osc | EOCR | Oscillator control register |
| $C0+osc | EBTR | Bank/table size/resolution |
| $E0 | EOIR | Oscillator interrupt register |
| $E1 | EOEnb | Oscillator enable register |
| $E2 | EAtoD | A/D converter data |

## Oscillator Control Register (OCR)

| Bits | Value | Name | Description |
|------|-------|------|-------------|
| 7-4 | $F0 | EOCRChnl | Channel assignment (0-15) |
| 3 | $08 | EOCRIE | Interrupt enable |
| 3 | $F7 | EOCRID | Interrupt disable (mask) |
| 2 | $04 | EOCRM2 | Mode bit 2 |
| 1 | $02 | EOCRM1 | Mode bit 1 |
| 0 | $01 | EOCRHlt | Halt bit |

### Oscillator Modes (M2:M1)

| M2:M1 | Mode | Description |
|-------|------|-------------|
| 00 | Free run | Loop continuously |
| 01 | One-shot | Halt at end |
| 10 | Sync | Synchronize oscillators |
| 11 | Swap | Alternate oscillators |

## Bank/Table/Resolution Register (BTR)

| Bits | Value | Name | Description |
|------|-------|------|-------------|
| 6 | $40 | EBTRBnk | Bank select (0/1) |
| 5-3 | $38 | EBTRTbl | Table size bits |
| 2-0 | $07 | EBTRRes | Resolution bits |

### Table Sizes

| Value | Size | Bytes |
|-------|------|-------|
| 0 | 256 | $100 |
| 1 | 512 | $200 |
| 2 | 1024 | $400 |
| 3 | 2048 | $800 |
| 4 | 4096 | $1000 |
| 5 | 8192 | $2000 |
| 6 | 16384 | $4000 |
| 7 | 32768 | $8000 |

## Oscillator Interrupt Register (OIR)

| Bits | Value | Name | Description |
|------|-------|------|-------------|
| 7 | $80 | EOIRIrq | IRQ active (0=active) |
| 5-1 | $3E | EOIROsc | Interrupting oscillator number |

## Duration Timer

| Name | Offset | Description |
|------|--------|-------------|
| DurVal | EWavDat+31 | Duration oscillator value |
| DurEOCR | EOCR+31 | Duration oscillator control |
| DurFreql | EFreqLo+31 | Duration frequency low |
| DurFreqh | EFreqHi+31 | Duration frequency high |

## Generator Control Block (GCB)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | gcb_mode | 1 | Synthesizer mode |
| $01 | gcb_gen | 1 | Generator/channel number |
| $02 | gcb_wave_pos | 3 | System RAM wave position |
| $05 | gcb_wave_count | 2 | System RAM wave count |
| $07 | gcbp_ptr | 3 | Parameter table pointer |
| $0A | gcb_o0_start | 2 | DOC start point |
| $0C | gcb_doc_count | 2 | DOC wave size |
| $0E | gcb_doc_volume | 1 | DOC volume |
| $0F | gcb_new_wave | 1 | New wave marker/counter |

Total GCB size: $10 (16 bytes per generator)

## Free-Form Synth Parameter Block

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | wave_start | 4 | Wave start address in RAM |
| $04 | wave_size | 2 | Wave size in bytes |
| $06 | wave_freq | 2 | Sample frequency |
| $08 | Doc_buff_start | 2 | DOC buffer start address |
| $0A | Doc_buff_size | 2 | DOC buffer size |
| $0C | next_wave_ptr | 4 | Pointer to next wave block |
| $10 | doc_volume | 2 | DOC volume setting |

## Bank E1 Sound RAM Variables

| Address | Name | Size | Description |
|---------|------|------|-------------|
| $E11DB0 | sysvolloc | 1 | 8-bit system volume |
| $E11DB1 | soundon | 1 | Sound on status flag |
| $E11DB2 | active_oscs | 2 | Active generators (16 bits) |
| $E11DB4 | off_bits | 2 | Generators to shut off |
| $E11DB6 | wap_installed | 1 | Work area installed marker |
| $E11DB7 | wap_addr | 2 | Work area pointer address |
| $E11DB9 | mirq_defined | 1 | Master IRQ defined error |
| $E11DBA | temp_3 | 2 | Temporary |
| $E11DBC | new_wave | 1 | New wave marker |
| $E11DBD | user_irq | 1 | User IRQ flag |
| $E11DBE | user_irq_vect | 3 | User IRQ vector |
| $E11DC1 | start_stat | 1 | Startup call status |

## Sound Flags

| Value | Name | Description |
|-------|------|-------------|
| $8000 | OneOscFlg | Set if one oscillator only |
| $7FFF | ClrOneOscFlg | Clear one oscillator flag |
| $4000 | StartGenFlg | Set to start generator |
| $BFFF | ClrStartGenFlg | Clear start generator flag |

## External References

| Address | Name | Description |
|---------|------|-------------|
| $E10000 | Dispatch | Tool dispatcher |
| $E1002D | SIntAddr | Sound interrupt vector |
| $E100D6 | DOCFlag | DOC present if zero |
| $E100CA | IRQ_Volume | 4-bit volume byte |
| $E100CC | osc_no_irq | Oscillator generating IRQ |
| $E10148 | asnd_vect | Apple reserved oscillator IRQ vectors |
| $E101B2 | MidiInputPoll | MIDI input poll vector |

## Misc Tools References

| Value | Name | Description |
|-------|------|-------------|
| $4200 | Sound_id_tag | Sound ID tag for Misc Tools |
| $000B | Sound_vect_ref | Interrupt vector reference |

## Error Codes ($08xx)

| Value | Name | Description |
|-------|------|-------------|
| $0810 | NoDOCErr | DOC/RAM not installed |
| $0811 | RangeErr | Address wrapped in DOC RAM |
| $0812 | NotInitted | Not started |
| $0813 | BadGen | Invalid generator number (0-14) |
| $0814 | IllMode | Illegal synthesizer mode |
| $0815 | gen_busy_error | Generator already busy |
| $0816 | buff_siz_error | DOC buffer size error |
| $0817 | mirq_error | Master IRQ error |
| $0818 | start_err | Sound Tools already started |
| $08FF | uncsndirq | Unclaimed sound interrupt |

## Volume Register

| Address | Value | Description |
|---------|-------|-------------|
| $20 | sys_vol_reg | System volume register offset |

## References

- GSToolbox/Sound/Snd.Equ.aii
- Apple IIGS Toolbox Reference Volume 3