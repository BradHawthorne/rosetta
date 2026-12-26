# Note Synthesizer Equates (Tool #25/$19)

| Property | Value |
|----------|-------|
| Component | Note Synthesizer Equates (Tool #25/$19) |
| Tool Number | $19 (25) |
| Address Range | $FDC800 - $FDD7FF |
| Size | 4,096 bytes |
| ROM Versions | 1.04 |
| Source Files | `GSToolbox/NoteSynth/` |


Source: `GSToolbox/NoteSynth/`
Version: 1.04
Tool Number: $19 (25)

## Constants

| Name | Value | Description |
|------|-------|-------------|
| NSToolNum | $19 | Tool set number (25) |
| NSVersion | $0104 | Version 1.04 |
| num_of_gen | 14 | Number of generators (7 pairs) |
| vcb_size | 32 | Voice control block size |
| inst_size | 32 | Instrument definition size |

## Bank E1 Cubbyhole ($E11DC4)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | myram_ptr | 3 | Tool RAM area pointer |
| $03 | myflags | 1 | Status flags |
| $04 | mydp | 1 | DP high byte |
| $05 | old_vector | 3 | Previous IRQ vector |
| $08 | userjump | 1 | JML opcode |
| $09 | userUpdate | 3 | User callback address |

## Flag Bits (myflags)

| Bit | Value | Name | Description |
|-----|-------|------|-------------|
| 7 | $80 | busy_bit | Update routine running |
| 0 | $01 | awake_bit | Note Synth initialized |
| 1 | $02 | user_bit | User update vector set |

## Voice Control Block (32 bytes)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | vcb_envelope | 24 | Envelope segment data |
| $18 | vcb_release_seg | 1 | Release segment index |
| $19 | vcb_priority_inc | 1 | Priority increment |
| $1A | vcb_current_seg | 2 | Current envelope segment |
| $1C | vcb_Apitch | 2 | Oscillator A pitch |
| $1E | vcb_Bpitch | 2 | Oscillator B pitch |

## Instrument Definition (32 bytes)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | inst_envelope | 24 | Envelope data |
| $18 | inst_release_seg | 1 | Release segment offset |
| $19 | inst_priority_inc | 1 | Priority per tick |
| $1A | inst_pb_range | 1 | Pitch bend range |
| $1B | inst_vib_depth | 1 | Vibrato depth |
| $1C | inst_vib_inc | 1 | Vibrato rate |
| $1D | inst_spare | 1 | Reserved |
| $1E | inst_Awavecount | 1 | Wave A count |
| $1F | inst_Bwavecount | 1 | Wave B count |

## Wave Parameters (8 bytes per wave)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | wp_topkey | 1 | Top MIDI key |
| $01 | wp_addr | 1 | DOC RAM page |
| $02 | wp_size | 1 | Waveform size code |
| $03 | wp_ctrl | 1 | DOC control value |
| $04 | wp_pitch | 2 | Base pitch |

## Waveform Size Codes

| Value | Size | Description |
|-------|------|-------------|
| 0 | 256 | 256 bytes |
| 1 | 512 | 512 bytes |
| 2 | 1K | 1024 bytes |
| 3 | 2K | 2048 bytes |
| 4 | 4K | 4096 bytes |
| 5 | 8K | 8192 bytes |
| 6 | 16K | 16384 bytes |
| 7 | 32K | 32768 bytes |

## DOC Hardware Registers

| Address | Name | Description |
|---------|------|-------------|
| $E1C03C | GStatReg | Control/Status |
| $E1C03D | GDataReg | Data |
| $E1C03E | GAdrL | Address low |
| $E1C03F | GAdrH | Address high |

## DOC Register Banks (per oscillator)

| Offset | Name | Description |
|--------|------|-------------|
| $00 | doc_freqlo | Frequency low |
| $20 | doc_freqhi | Frequency high |
| $40 | doc_vol | Volume |
| $80 | doc_addr | Waveform address |
| $A0 | doc_ctrl | Control |
| $C0 | doc_size | Waveform size |

## DOC Control Bits

| Value | Name | Description |
|-------|------|-------------|
| $08 | doc_irq_bit | Interrupt enable |
| $01 | doc_halt_bit | Halt oscillator |
| $03 | doc_halt_reset | Reset mode |

## GLU Status Bits

| Value | Name | Description |
|-------|------|-------------|
| $0F | Gvol | Volume bits |
| $20 | GptrInc | Auto-increment |
| $40 | GRAMsel | Select DOC RAM |
| $80 | GBusy | DOC busy |

## Error Codes ($19xx)

| Value | Name | Description |
|-------|------|-------------|
| $1901 | errStarted | Already started |
| $1902 | soundNotInit | Sound tools not init |
| $1921 | errNoneAvail | No oscillators free |
| $1922 | errBadGennum | Invalid generator |
| $1923 | errNotStarted | Tool not started |
| $1924 | errAlreadyOn | Note already playing |
| $1925 | errSoundWrngVer | Wrong Sound Tools version |

## References

- GSToolbox/NoteSynth/
- Apple IIGS Toolbox Reference Volume 3