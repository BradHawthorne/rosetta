# Sound Manager Function Map (Tool #08)

| Property | Value |
|----------|-------|
| Component | Sound Manager Function Map (Tool #08) |
| Tool Number | $08 |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/Sound/SOUND.AII` |


Source: `GSToolbox/Sound/SOUND.AII`
Tool Number: $08
Version: 3.0

## Sound Manager Call Table

### Initialization ($01-$08)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 1 | $0108 | SoundBootInit | Boot-time initialization |
| 2 | $0208 | SoundStartUp | Application startup |
| 3 | $0308 | SoundShutDown | Application shutdown |
| 4 | $0408 | SoundVersion | Get version number ($0300) |
| 5 | $0508 | SoundReset | Reset |
| 6 | $0608 | SoundStatus | Check if active |
| 7 | $0708 | SoundToolStatus | Tool status (extended) |
| 8 | $0808 | (spare) | Not implemented |

### Sound Playback ($09-$0B)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 9 | $0908 | FFStartSound | Start free-form sound |
| 10 | $0A08 | FFStopSound | Stop sound on generator |
| 11 | $0B08 | FFSoundStatus | Get generator status |

### Volume Control ($0C-$0D)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 12 | $0C08 | GetSoundVol | Get generator volume |
| 13 | $0D08 | SetSoundVol | Set generator volume |

### DOC RAM Access ($0E-$0F)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 14 | $0E08 | ReadRamBlock | Read from DOC RAM |
| 15 | $0F08 | WriteRamBlock | Write to DOC RAM |

### DOC Registers ($10-$11)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 16 | $1008 | ReadRegister | Read DOC register |
| 17 | $1108 | WriteRegister | Write DOC register |

### IRQ Management ($12-$13)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 18 | $1208 | SetSoundMIRQV | Set master IRQ vector |
| 19 | $1308 | SetUserSoundIRQV | Set user IRQ vector |

## Internal Functions

### Initialization

| Label | Description |
|-------|-------------|
| init_gcbs | Initialize Generator Control Blocks |
| setup_doc | Configure DOC chip |
| install_irq | Install sound interrupt handler |

### Playback

| Label | Description |
|-------|-------------|
| start_gen | Start generator playback |
| stop_gen | Stop generator playback |
| check_gen | Check generator status |

### Interrupt Handlers

| Label | Description |
|-------|-------------|
| sound_irq | Main sound interrupt handler |
| fsynth_irq | Free-form synth interrupt |
| serve_gen | Service generator request |

### DOC Access

| Label | Description |
|-------|-------------|
| read_doc_ram | Read DOC RAM block |
| write_doc_ram | Write DOC RAM block |
| read_doc_reg | Read DOC register |
| write_doc_reg | Write DOC register |

## Call Conventions

### SoundStartUp

```
Input:
  Push UserID (word) - Memory manager ID
```

### FFStartSound

```
Input:
  Push GenNum (word) - Generator number (0-14)
  Push ParamPtr (long) - Parameter block pointer

Parameter Block:
  wave_start (4)     - RAM wave address
  wave_size (2)      - Wave size
  wave_freq (2)      - Frequency
  Doc_buff_start (2) - DOC buffer start
  Doc_buff_size (2)  - DOC buffer size
  next_wave_ptr (4)  - Next wave block
  doc_volume (2)     - Volume (0-255)
```

### FFStopSound

```
Input:
  Push GenNum (word) - Generator number (0-14)
```

### FFSoundStatus

```
Input:
  Push result space (2 bytes)
  Push GenNum (word) - Generator number

Output:
  Pop Status (word) - Generator status
```

### GetSoundVol

```
Input:
  Push result space (2 bytes)
  Push GenNum (word) - Generator number

Output:
  Pop Volume (word) - Current volume (0-255)
```

### SetSoundVol

```
Input:
  Push Volume (word) - Volume (0-255)
  Push GenNum (word) - Generator number
```

### ReadRamBlock

```
Input:
  Push DestPtr (long) - Destination in system RAM
  Push DocAddr (word) - DOC RAM address
  Push Count (word) - Bytes to read
```

### WriteRamBlock

```
Input:
  Push SrcPtr (long) - Source in system RAM
  Push DocAddr (word) - DOC RAM address
  Push Count (word) - Bytes to write
```

### ReadRegister

```
Input:
  Push result space (2 bytes)
  Push RegNum (word) - DOC register number

Output:
  Pop Value (word) - Register value
```

### WriteRegister

```
Input:
  Push Value (word) - Value to write
  Push RegNum (word) - DOC register number
```

### SetSoundMIRQV

```
Input:
  Push VectorPtr (long) - Master IRQ vector
```

### SetUserSoundIRQV

```
Input:
  Push VectorPtr (long) - User IRQ vector
```

## Generator Status Values

| Value | Meaning |
|-------|---------|
| $0000 | Generator idle |
| $0001 | Generator playing |
| $0002 | Generator stopping |
| $FFFF | Generator error |

## DOC Register Offsets

```
Per-Oscillator Registers (add oscillator number 0-31):
  $00 = Frequency Low
  $20 = Frequency High
  $40 = Volume
  $60 = Waveform Data
  $80 = Waveform Page
  $A0 = Control (OCR)
  $C0 = Bank/Table/Resolution (BTR)

Global Registers:
  $E0 = Oscillator Interrupt Register (OIR)
  $E1 = Oscillator Enable Register
  $E2 = A/D Converter
```

## Interrupt Processing

```
Sound Interrupt Flow:
  1. Save registers
  2. Read OIR to identify oscillator
  3. Index into GCB table
  4. Call generator service routine
  5. Copy next data chunk if needed
  6. Update GCB state
  7. Clear interrupt
  8. Restore registers
  9. RTI
```

## Notes

1. **Generator numbers** are 0-14 (15 generators).

2. **Oscillator 31** is reserved for duration timer.

3. **DOC RAM** is 64KB in two 32KB banks.

4. **Volume** range is 0 (silent) to 255 (maximum).

5. **Frequency** is in DOC frequency units.

6. **Linked waves** use next_wave_ptr for streaming.

7. **Master IRQ** handles all sound interrupts.

## References

- GSToolbox/Sound/SOUND.AII
- GSToolbox/Sound/Snd.Equ.aii
- Apple IIGS Toolbox Reference Volume 3