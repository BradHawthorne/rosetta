# ACE Tools ($1D)

## Overview

| Property | Value |
|----------|-------|
| Tool Number | $1D (29 decimal) |
| Tool Name | ACE (Audio Compression/Expansion) |
| Version | $0103 (System 6.0.1) |
| Introduced | System 5.0 |
| Memory | Loadable Tool |
## Purpose

ACE (Audio Compression/Expansion) provides lossy audio compression and decompression for the Apple IIGS. It implements an ADPCM (Adaptive Differential Pulse Code Modulation) algorithm that can compress 8-bit audio samples to 3 or 4 bits per sample, achieving compression ratios of 2:1 to 2.67:1 while maintaining reasonable audio quality.

## Historical Context

ACE was developed by Jim Merritt at Apple in 1988 for use with the IIGS sound system. The tool was designed to reduce memory requirements for storing audio samples, which was critical given the limited RAM available on the IIGS.

Key development history:
- **April 1988**: Version 1.1P - Initial release
- **May 1988**: Bug fixes for compression overlap errors
- **February 1990**: Version 1.2 - Major speed enhancements (3x faster expansion)
- **September 1990**: Added GetACEExpState/SetACEExpState for state preservation
- **February 1992**: Version 1.3 final ($0103)

## Architecture

```
┌─────────────────────────────────────────────────────────────────┐
│                      Application                                 │
│           ACECompress() / ACEExpand()                           │
├─────────────────────────────────────────────────────────────────┤
│                      ACE Tool ($1D)                              │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │                   Compression                             │   │
│  │  8-bit PCM → 3-bit or 4-bit ADPCM                        │   │
│  │  Adaptive quantization, delta encoding                    │   │
│  └──────────────────────────────────────────────────────────┘   │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │                   Expansion                               │   │
│  │  3-bit or 4-bit ADPCM → 8-bit PCM                        │   │
│  │  Table-driven state machine (optimized in v1.2)           │   │
│  └──────────────────────────────────────────────────────────┘   │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │               State Management                            │   │
│  │  ExpIPoint • ExpMAEDA • Direct Page workspace             │   │
│  └──────────────────────────────────────────────────────────┘   │
├─────────────────────────────────────────────────────────────────┤
│                    Sound Manager ($08)                           │
└─────────────────────────────────────────────────────────────────┘
```

## Data Structures

### ACE Direct Page Layout

ACE requires 256 bytes of direct page workspace:

```
ACE Direct Page:
┌─────────────────────────────────────────────────────────────────┐
│ Offset │ Size │ Name        │ Description                      │
├────────┼──────┼─────────────┼──────────────────────────────────┤
│ $00    │ 16   │ Saxel Info  │ State information (v1.2+)        │
│   $00  │  2   │ ExpIPoint   │ Expansion interpolation point    │
│   $02  │  2   │ ExpMAEDA    │ Expansion accumulated delta      │
├────────┼──────┼─────────────┼──────────────────────────────────┤
│ $10    │  2   │ OldDP       │ Caller's direct page             │
│ $12    │  2   │ DPToolNum   │ Tool number                      │
│ $14    │  2   │ OldBank     │ Data bank on entry               │
│ $16    │  2   │ ErrSP       │ Stack pointer for error recovery │
│ $18    │  2   │ ErrCode     │ Current error code               │
│ $1A    │  4   │ IQUNWPtr    │ Quantization table pointer       │
│ $1E    │  4   │ IPShiftPtr  │ Index point shift table pointer  │
│ $22    │  4   │ SrcPtr      │ Source data pointer              │
│ $26    │  4   │ DestPtr     │ Destination data pointer         │
│ $2A    │  2   │ NumBits     │ Bits per sample (3 or 4)         │
│ $2C    │  2   │ NumBlks     │ Number of blocks to process      │
│ $2E    │  2   │ CompIPoint  │ Compression interpolation point  │
│ $30    │  2   │ CompMAEDA   │ Compression accumulated delta    │
├────────┼──────┼─────────────┼──────────────────────────────────┤
│ $80    │ 128  │ LocalArea   │ Call-local workspace             │
└─────────────────────────────────────────────────────────────────┘
```

### Saxel (State Information)

The "saxel" is a 16-byte block containing expansion state that can be saved and restored:

```
Saxel (16 bytes):
┌─────────────────────────────────────────────────────────────────┐
│ Offset │ Size │ Name        │ Description                      │
├────────┼──────┼─────────────┼──────────────────────────────────┤
│ $00    │  2   │ ExpIPoint   │ Current interpolation point      │
│ $02    │  2   │ ExpMAEDA    │ Moving average estimated delta   │
│ $04    │ 12   │ Reserved    │ Reserved (zeroed)                │
└─────────────────────────────────────────────────────────────────┘
```

### Default Quantization Table (IQUNW)

ACE uses an adaptive quantization table with 42 step sizes:

```
IQUNW Table (42 entries):
Index:  0   1   2   3   4   5   6   7   8   9  10  11  12  13
Value:  3   4   5   6   7   8   9  10  11  12  13  15  16  18

Index: 14  15  16  17  18  19  20  21  22  23  24  25  26  27
Value: 20  22  24  26  29  32  35  39  43  47  52  57  63  69

Index: 28  29  30  31  32  33  34  35  36  37  38  39  40  41
Value: 76  84  92 102 112 123 135 149 164 180 198 218 240 264
```

### Compression Methods

| Value | Name | Description |
|-------|------|-------------|
| 0 | Method3Bit | 3-bit compression (2.67:1 ratio) |
| 1 | Method4Bit | 4-bit compression (2:1 ratio) |

### Block Size

ACE processes audio in 512-byte blocks:
- Input: 512 bytes (512 8-bit samples)
- 3-bit output: 192 bytes (512 × 3 ÷ 8)
- 4-bit output: 256 bytes (512 × 4 ÷ 8)

## Entry Points

### Tool Call Table

| Number | Function | Description |
|--------|----------|-------------|
| $011D | ACEBootInit | Initialize at boot |
| $021D | ACEStartUp | Start ACE tool |
| $031D | ACEShutDown | Shut down ACE |
| $041D | ACEVersion | Return version number |
| $051D | ACEReset | Reset ACE state |
| $061D | ACEStatus | Return status |
| $071D | ACEInfo | Get ACE information |
| $081D | Reserved | Not implemented |
| $091D | ACECompress | Compress audio data |
| $0A1D | ACEExpand | Expand audio data |
| $0B1D | ACECompBegin | Initialize compression state |
| $0C1D | ACEExpBegin | Initialize expansion state |
| $0D1D | GetACEExpState | Get expansion state |
| $0E1D | SetACEExpState | Set expansion state |

## Function Reference

### Lifecycle Functions

#### ACEBootInit ($011D)
```
ACEBootInit()

Inputs:  None
Outputs: A = 0 (ACENoError)
         Carry clear

Initializes ACE at boot time. No operation required.
```

#### ACEStartUp ($021D)
```
ACEStartUp(directPage)

Inputs:  directPage - Word: Direct page address (256 bytes)
Outputs: A = error code
         Carry set if error

Starts the ACE tool with the specified direct page workspace.
The direct page must be 256 bytes and should be page-aligned.
```

#### ACEShutDown ($031D)
```
ACEShutDown()

Inputs:  None
Outputs: A = 0 (ACENoError)
         Carry clear

Shuts down ACE and releases the direct page.
```

#### ACEVersion ($041D)
```
ACEVersion(): version

Inputs:  None
Outputs: A = version number ($0103)

Returns the ACE version number.
```

#### ACEReset ($051D)
```
ACEReset()

Inputs:  None
Outputs: A = 0 (ACENoError)
         Carry clear

Resets ACE to initial state without releasing direct page.
```

#### ACEStatus ($061D)
```
ACEStatus(): status

Inputs:  None
Outputs: A = status (non-zero if active)

Returns ACE activation status.
```

#### ACEInfo ($071D)
```
ACEInfo(selector): info

Inputs:  selector - Word: Information selector
Outputs: A/X = requested information
         Carry set if invalid selector

Returns ACE tool information.
```

### Compression Functions

#### ACECompBegin ($0B1D)
```
ACECompBegin()

Inputs:  None
Outputs: A = error code
         Carry set if error

Initializes compression state. Must be called before the
first ACECompress call to reset the ADPCM predictor state.
```

#### ACECompress ($091D)
```
ACECompress(srcPtr, srcOffset, destPtr, destOffset, numBlocks, method)

Inputs:  srcPtr     - Long: Pointer to source audio data
         srcOffset  - Long: Offset into source
         destPtr    - Long: Pointer to destination buffer
         destOffset - Long: Offset into destination
         numBlocks  - Word: Number of 512-byte blocks
         method     - Word: Compression method (0=3-bit, 1=4-bit)
Outputs: A = error code
         Carry set if error

Compresses 8-bit PCM audio data using ADPCM encoding.

Source and destination must not overlap. For 3-bit compression,
destination needs 192 bytes per block. For 4-bit compression,
destination needs 256 bytes per block.
```

### Expansion Functions

#### ACEExpBegin ($0C1D)
```
ACEExpBegin()

Inputs:  None
Outputs: A = error code
         Carry set if error

Initializes expansion state. Must be called before the
first ACEExpand call to reset the ADPCM predictor state.
```

#### ACEExpand ($0A1D)
```
ACEExpand(srcPtr, srcOffset, destPtr, destOffset, numBlocks, method)

Inputs:  srcPtr     - Long: Pointer to compressed data
         srcOffset  - Long: Offset into source
         destPtr    - Long: Pointer to destination buffer
         destOffset - Long: Offset into destination
         numBlocks  - Word: Number of blocks to expand
         method     - Word: Expansion method (0=3-bit, 1=4-bit)
Outputs: A = error code
         Carry set if error

Expands ADPCM-compressed audio data to 8-bit PCM.

Destination needs 512 bytes per block. Version 1.2 uses
optimized table-driven expansion that is approximately
3x faster than version 1.1.
```

### State Management

#### GetACEExpState ($0D1D)
```
GetACEExpState(statePtr)

Inputs:  statePtr - Long: Pointer to 16-byte buffer
Outputs: Buffer filled with current expansion state
         A = error code
         Carry set if error

Retrieves the current expansion state (saxel). This allows
saving state between expansion calls or between sessions.
Unused bytes in the saxel are zeroed.
```

#### SetACEExpState ($0E1D)
```
SetACEExpState(statePtr)

Inputs:  statePtr - Long: Pointer to 16-byte saxel
Outputs: A = error code
         Carry set if error

Restores expansion state from a previously saved saxel.
Use this to continue expansion from a known state.
```

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $0000 | ACENoError | No error |
| $1D01 | ACEIsActive | ACE already started |
| $1D02 | ACEBadDP | Invalid direct page address |
| $1D03 | ACENotActive | ACE not started |
| $1D04 | ACENoSuchParam | Invalid parameter |
| $1D05 | ACEBadMethod | Invalid compression method |
| $1D06 | ACEBadSrc | Invalid source pointer |
| $1D07 | ACEBadDest | Invalid destination pointer |
| $1D08 | ACEDataOverlap | Source and destination overlap |
| $1DFF | ACENotImplemented | Function not implemented |

## ADPCM Algorithm

### Overview

ACE uses a variant of ADPCM (Adaptive Differential Pulse Code Modulation):

1. **Differential encoding**: Instead of storing absolute sample values, ACE stores the difference between the predicted value and the actual value.

2. **Adaptive quantization**: The quantization step size adapts based on the signal characteristics. Large differences cause the step size to increase; small differences cause it to decrease.

3. **Index point tracking**: The current position in the quantization table (IPoint) adapts based on the encoded delta values.

### Compression Process

```
For each sample:
  1. Calculate delta = actual_sample - predicted_sample
  2. Quantize delta using current step size
  3. Encode quantized delta as 3 or 4 bits
  4. Update prediction using decoded delta
  5. Adjust step size based on encoded value
```

### Expansion Process

```
For each encoded sample:
  1. Decode 3 or 4 bit value
  2. Look up delta from quantization table
  3. Add delta to prediction
  4. Clip result to 8-bit range (1-255)
  5. Adjust step size for next sample
```

### Quality Considerations

- **3-bit mode**: Higher compression (2.67:1) but lower quality
- **4-bit mode**: Lower compression (2:1) but better quality
- Best suited for speech and sound effects
- Music may show noticeable artifacts

## Implementation Notes

### Performance

Version 1.2 achieved significant performance improvements through:
- Precomputed lookup tables for delta values
- Unrolled inner loops
- State machine architecture for expansion

Original v1.1 performance targets:
- Expansion should keep up with real-time playback
- Compression can be slower (typically offline)

### Memory Requirements

- Direct page: 256 bytes
- No additional memory allocation by the tool
- Caller provides source and destination buffers

### Buffer Alignment

- Source and destination pointers should be word-aligned
- Buffers must not overlap
- Block count determines total bytes processed

### State Continuity

For streaming audio:
1. Call ACEExpBegin once at start
2. Call ACEExpand for each block
3. State carries over between calls automatically
4. Use Get/SetACEExpState to save/restore state

## Version History

| Version | Date | Changes |
|---------|------|---------|
| $0101 | 1988 | Initial release (1.1P) |
| $0102 | 1990 | Speed enhancements (3x faster expansion) |
| $0103 | 1992 | Final System 6.0.1 release |

## See Also

- Sound Manager ($08) - Audio playback
- Note Synthesizer ($19) - Music synthesis
- Note Sequencer ($1A) - Music playback

## Source Files

| File | Description |
|------|-------------|
| `(toolbox source)` | Main implementation |
| `E16.ACE` | Equate definitions |
| `M16.ACE` | Macro definitions |
| `Release Notes.ACE` | Version history |

---
*Last Updated: 2026-02-01*
*ACE Tools Documentation*
