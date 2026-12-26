# Sound Manager Function Address Map

| Property | Value |
|----------|-------|
| Component | Sound Manager Function Address Map |
| Tool Number | $08 |
| Address Range | $FCA800 - $FCBFFF |
| Size | 6,144 bytes |
| Source Files | Apple IIGS ROM (bank $FC toolbox) |


Source: Apple IIGS ROM (bank $FC toolbox)
ROM: Apple IIGS ROM
Tool Number: $08

## Dispatch Entry

| Address | Label | Description |
|---------|-------|-------------|
| $E10800 | SOUND_DISPATCH | Sound Manager toolbox dispatch |

## Boot/Startup Functions ($FCA800-$FCABFF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FCA800 | SoundBootInit | $0108 | Cold boot DOC initialization |
| $FCA840 | InitDOC | - | Configure DOC chip registers |
| $FCA880 | ClearSoundRAM | - | Zero all 64KB sound RAM |
| $FCA8C0 | SetupOscillators | - | Initialize all 32 oscillators |
| $FCA900 | SoundStartUp | $0208 | Initialize for application |
| $FCA940 | AllocSoundDP | - | Allocate sound direct page |
| $FCA980 | SoundShutDown | $0308 | Release resources |
| $FCA9C0 | FreeSoundDP | - | Free direct page allocation |
| $FCAA00 | SoundVersion | $0408 | Return version ($0300 = 3.0) |
| $FCAA20 | SoundReset | $0508 | Reset sound system |
| $FCAA40 | SoundStatus | $0608 | Get status (active/started) |

## Free-Form Sound ($FCAC00-$FCAFFF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FCAC00 | FFStartSound | $0908 | Start free-form playback |
| $FCAC40 | ParseFFParams | - | Validate param block |
| $FCAC80 | AllocOscillator | - | Find free oscillator |
| $FCACC0 | ConfigureOsc | - | Set oscillator registers |
| $FCAD00 | StartOscillator | - | Enable oscillator |
| $FCAD40 | FFStopSound | $0A08 | Stop free-form playback |
| $FCAD80 | StopOscillator | - | Disable oscillator |
| $FCADC0 | FFSoundStatus | $0B08 | Get FF sound status |
| $FCAE00 | GetOscStatus | - | Read oscillator state |
| $FCAE40 | FFGeneratorStatus | $1908 | Get generator status |
| $FCAE80 | ReadGenStatus | - | Read specific generator |

## Sound RAM Access ($FCB000-$FCB3FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FCB000 | ReadRamBlock | $0D08 | Read from sound RAM |
| $FCB040 | DoReadRAM | - | Perform RAM read |
| $FCB080 | WriteRamBlock | $0E08 | Write to sound RAM |
| $FCB0C0 | DoWriteRAM | - | Perform RAM write |
| $FCB100 | ValidateRAMAddr | - | Check address in range |
| $FCB140 | WaitDOCReady | - | Wait for DOC not busy |

## Volume Control ($FCB400-$FCB5FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FCB400 | GetSoundVolume | $0C08 | Get master volume |
| $FCB440 | ReadVolume | - | Read CYAREG volume bits |
| $FCB480 | SetSoundVolume | $0F08 | Set master volume |
| $FCB4C0 | WriteVolume | - | Write CYAREG volume bits |

## Interrupt Handling ($FCB600-$FCB9FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FCB600 | SetSoundMIRQV | $1208 | Set sound IRQ vector |
| $FCB640 | InstallIRQHandler | - | Install system handler |
| $FCB680 | SetUserSoundIRQV | $1308 | Set user IRQ vector |
| $FCB6C0 | InstallUserHandler | - | Chain user handler |
| $FCB700 | SoundIRQHandler | - | Main sound IRQ routine |
| $FCB740 | DispatchSoundIRQ | - | Route to appropriate handler |
| $FCB780 | ClearSoundIRQ | - | Acknowledge DOC interrupt |

## DOC Hardware Access ($FCBA00-$FCBDFF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FCBA00 | ReadDOCReg | - | Read DOC register |
| $FCBA40 | WriteDOCReg | - | Write DOC register |
| $FCBA80 | SelectOscillator | - | Set oscillator for access |
| $FCBAC0 | ReadOscReg | - | Read oscillator register |
| $FCBB00 | WriteOscReg | - | Write oscillator register |
| $FCBB40 | SetOscFreq | - | Set oscillator frequency |
| $FCBB80 | SetOscVolume | - | Set oscillator volume |
| $FCBBC0 | SetOscWavePtr | - | Set wave table pointer |
| $FCBC00 | SetOscControl | - | Set oscillator mode/control |
| $FCBC40 | SetOscWaveSize | - | Set wave table size |
| $FCBC80 | HaltAllOsc | - | Halt all oscillators |
| $FCBCC0 | EnableOsc | - | Enable single oscillator |

## Utility Functions ($FCBE00-$FCBFFF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FCBE00 | CalcSampleRate | - | Convert rate to divisor |
| $FCBE40 | CalcWaveSize | - | Encode wave size value |
| $FCBE80 | ValidateParams | - | Validate function parameters |
| $FCBEC0 | SetError | - | Set error code in A |
| $FCBF00 | SoundTables | - | Frequency/volume lookup tables |

## DOC Register Access Pattern

The Sound Manager uses a specific pattern to access DOC registers:

```asm
; Select oscillator and register
        LDA #osc_num<<1       ; Oscillator number in bits 5-1
        ORA #DOC_APTS         ; 0=address mode
        STA DOC_ADDR          ; Write to $C03C
        LDA #register_offset  ; $00=FreqLo, $20=FreqHi, etc.
        STA DOC_DATA          ; Write register address

; Write data
        LDA #DOC_APTS         ; 1=data mode
        STA DOC_ADDR
        LDA data_value
        STA DOC_DATA          ; Write register data
```

## Calling Convention

All Sound Manager functions use standard toolbox conventions:

1. Push parameters right-to-left
2. Push space for results (if any)
3. Load X with function number
4. `JSL $E10000` (toolbox dispatch)
5. Pull results
6. Check A for error, carry for success/failure

**Example - FFStartSound:**
```asm
        PushLong #ParamBlock  ; Pointer to FF param block
        LDX #$0908            ; _FFStartSound
        JSL $E10000
        BCS @Error            ; Carry set = error
```