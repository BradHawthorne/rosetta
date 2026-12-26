# Sound Manager Equates

| Property | Value |
|----------|-------|
| Component | Sound Manager Equates |
| Source Files | Apple IIGS ROM (bank $FC toolbox) |
| Address Range | $FCA800 - $FCBFFF |
| Size | 6,144 bytes |


Source: Apple IIGS ROM (bank $FC toolbox)
ROM Banks: $FC (Tool #08)
Verified against: Apple IIGS ROM

## Tool Information

| Equate | Value | Description |
|--------|-------|-------------|
| SoundTool | $08 | Sound Manager tool number |
| SOUND_DISPATCH | $E10800 | Toolbox dispatch entry |

## Function Numbers

| Equate | Value | Function |
|--------|-------|----------|
| _SoundBootInit | $0108 | Boot initialization (ROM only) |
| _SoundStartUp | $0208 | Initialize for application |
| _SoundShutDown | $0308 | Release resources |
| _SoundVersion | $0408 | Get version |
| _SoundReset | $0508 | Reset sound system |
| _SoundStatus | $0608 | Get status |
| _FFStartSound | $0908 | Start free-form sound |
| _FFStopSound | $0A08 | Stop free-form sound |
| _FFSoundStatus | $0B08 | Get FF sound status |
| _FFGeneratorStatus | $1908 | Get generator status |
| _ReadRamBlock | $0D08 | Read from sound RAM |
| _WriteRamBlock | $0E08 | Write to sound RAM |
| _SetSoundMIRQV | $1208 | Set sound interrupt vector |
| _SetUserSoundIRQV | $1308 | Set user IRQ vector |
| _GetSoundVolume | $0C08 | Get master volume |
| _SetSoundVolume | $0F08 | Set master volume |

## DOC Hardware Registers

### I/O Port Addresses

| Equate | Address | Description |
|--------|---------|-------------|
| DOC_ADDR | $C03C | DOC address/control register |
| DOC_DATA | $C03D | DOC data register |
| DOC_IRQ | $C03E | DOC interrupt register |
| DOC_CONTROL | $C03F | DOC global control |

### DOC Control Register Bits ($C03C)

| Equate | Value | Bit | Description |
|--------|-------|-----|-------------|
| DOC_BUSY | $80 | 7 | DOC busy (read-only) |
| DOC_HALT | $40 | 6 | Halt all oscillators |
| DOC_OSC_MASK | $3E | 5-1 | Oscillator select (0-31) |
| DOC_APTS | $01 | 0 | 0=address, 1=data |

### Per-Oscillator Registers

When oscillator selected via DOC_ADDR:

| Equate | Value | Description |
|--------|-------|-------------|
| OSC_FREQ_LO | $00 | Frequency low byte |
| OSC_FREQ_HI | $20 | Frequency high byte |
| OSC_VOLUME | $40 | Volume (0-255) |
| OSC_DATA | $60 | Current sample value |
| OSC_WAVPTR | $80 | Wave table pointer |
| OSC_CONTROL | $A0 | Control flags |
| OSC_WAVSIZE | $C0 | Wave table size |
| OSC_WAVBANK | $E0 | Wave bank pointer |

### Oscillator Control Bits

| Equate | Value | Description |
|--------|-------|-------------|
| OSC_ENABLE | $01 | Oscillator enabled |
| OSC_IRQ_EN | $08 | Interrupt enabled |
| OSC_MODE_FREE | $00 | Free-run mode |
| OSC_MODE_ONESHOT | $02 | One-shot mode |
| OSC_MODE_SYNC | $04 | Sync/AM mode |
| OSC_MODE_SWAP | $06 | Swap mode |

### Wave Size Encoding

| Equate | Value | Actual Size |
|--------|-------|-------------|
| WAVSIZE_256 | $00 | 256 bytes |
| WAVSIZE_512 | $01 | 512 bytes |
| WAVSIZE_1K | $02 | 1024 bytes |
| WAVSIZE_2K | $03 | 2048 bytes |
| WAVSIZE_4K | $04 | 4096 bytes |
| WAVSIZE_8K | $05 | 8192 bytes |
| WAVSIZE_16K | $06 | 16384 bytes |
| WAVSIZE_32K | $07 | 32768 bytes |

## Sound RAM

| Equate | Address | Description |
|--------|---------|-------------|
| SOUND_RAM | $E10000 | Sound RAM base |
| SOUND_RAM_SIZE | $10000 | 64KB total |
| SOUND_DP | $E10000 | DOC direct page (256 bytes) |
| SOUND_SYS | $E10100 | System use (4KB) |
| SOUND_USER | $E11000 | User waveform area |
| SOUND_IRQ | $E1FE00 | Interrupt vectors |

## FF Sound Parameter Block

| Equate | Offset | Size | Description |
|--------|--------|------|-------------|
| ffMode | $00 | 2 | Play mode (0=one-shot, 1=loop) |
| ffRate | $02 | 2 | Sample rate divisor |
| ffWavePtr | $04 | 4 | Waveform address in sound RAM |
| ffWaveSize | $08 | 2 | Waveform size in bytes |
| ffDocPtr | $0A | 4 | DOC generator base (optional) |
| ffVolume | $0E | 2 | Volume (0-255) |
| ffStereo | $10 | 2 | Stereo position (0=left, 255=right) |

## Error Codes

| Equate | Value | Description |
|--------|-------|-------------|
| sndBadParam | $0801 | Invalid parameter |
| sndBadOsc | $0802 | Invalid oscillator number (0-31) |
| sndBusy | $0803 | Sound hardware busy |
| sndNotActive | $0804 | Sound not playing |
| sndNoRAM | $0805 | Sound RAM not available |

## Sample Rate Constants

Base DOC clock: 894.886 kHz

| Equate | Value | Approx Rate |
|--------|-------|-------------|
| RATE_7KHZ | $0080 | 6.991 kHz |
| RATE_11KHZ | $0050 | 11.186 kHz |
| RATE_22KHZ | $0028 | 22.372 kHz |
| RATE_26KHZ | $0022 | 26.320 kHz (max) |

Formula: Rate = 894886 / (Divisor * 32)