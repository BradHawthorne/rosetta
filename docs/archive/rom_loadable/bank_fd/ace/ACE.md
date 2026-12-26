# ACE Documentation (Tool #29/$1D)

| Property | Value |
|----------|-------|
| Component | ACE Documentation (Tool #29/$1D) |
| Tool Number | $1D (29) |
| Location | Banks $FD-$FE (Toolbox) |
| ROM Versions | 1.3 |
| Source Files | `GSToolbox/ACE/` |


Source: `GSToolbox/ACE/`
ROM Location: Banks $FD-$FE (Toolbox)
Version: 1.3
Tool Number: $1D (29)

## Overview

ACE (Audio Compression & Expansion) provides ADPCM-style audio compression and decompression for the Apple IIGS. It enables efficient storage and playback of sampled audio by compressing 8-bit samples to 3-bit or 4-bit encoded data, achieving compression ratios of approximately 2:1 to 2.7:1.

### Key Features

1. **Audio compression** - Compress 8-bit audio to 3-4 bits
2. **Audio expansion** - Decompress to 8-bit samples
3. **Streaming support** - Process blocks incrementally
4. **State preservation** - Maintain decoder state across calls
5. **High quality** - Adaptive differential encoding

## ADPCM Algorithm

### Encoding Process

```
Compression (per sample):
  1. Calculate delta = sample - MAEDA
  2. Determine sign bit
  3. Quantize delta magnitude to bits
  4. Update MAEDA from encoded value
  5. Adjust index based on magnitude
  6. Pack encoded bits to output
```

### Decoding Process

```
Expansion (per sample):
  1. Extract encoded bits from stream
  2. Look up delta from table [index, bits]
  3. Add/subtract delta from MAEDA
  4. Clamp result to 1-255 range
  5. Update index based on magnitude
  6. Output expanded sample
```

### State Variables

```
MAEDA (Moving Average Estimated Delta Accumulator):
  - Current predicted sample value
  - Initial value: $80 (zero crossing)

Index Point:
  - Current position in step table
  - Controls quantization granularity
```

## Tool Calls

### Initialization

| Call | Number | Description |
|------|--------|-------------|
| ACEBootInit | $011D | Boot initialization |
| ACEStartUp | $021D | Initialize with DP |
| ACEShutDown | $031D | Release resources |
| ACEVersion | $041D | Returns $0103 |
| ACEStatus | $051D | Returns active status |
| ACEInfo | $071D | Get DP size (256) |

### Compression

| Call | Number | Description |
|------|--------|-------------|
| ACECompBegin | $091D | Reset compression state |
| ACECompress | $0A1D | Compress audio data |

### Expansion

| Call | Number | Description |
|------|--------|-------------|
| ACEExpBegin | $0B1D | Reset expansion state |
| ACEExpand | $0C1D | Expand compressed data |

### State Management

| Call | Number | Description |
|------|--------|-------------|
| GetACEExpState | $0D1D | Get 16-byte expansion state |
| SetACEExpState | $0E1D | Set 16-byte expansion state |

## Compression Methods

### Method 1 (4-bit)

```
4-bit Encoding:
  - 1 sign bit + 3 magnitude bits
  - 512 input bytes -> 256 output bytes
  - 50% compression ratio
  - Higher quality
```

### Method 2 (3-bit)

```
3-bit Encoding:
  - 1 sign bit + 2 magnitude bits
  - 512 input bytes -> 192 output bytes
  - 37.5% compression ratio
  - More compression, less fidelity
```

## Usage Patterns

### Compress Audio

```
; Initialize
  pea   DirectPage|-16
  pea   DirectPage
  _ACEStartUp

; Reset compression
  _ACECompBegin

; Compress block
  pea   SrcHandle|-16
  pea   SrcHandle
  pea   SrcOffset
  pea   DestHandle|-16
  pea   DestHandle
  pea   DestOffset
  pea   NumBlocks
  pea   Method       ; 1 or 2
  _ACECompress
```

### Expand Audio

```
; Reset expansion
  _ACEExpBegin

; Expand block
  pea   SrcHandle|-16
  pea   SrcHandle
  pea   SrcOffset
  pea   DestHandle|-16
  pea   DestHandle
  pea   DestOffset
  pea   NumBlocks
  pea   Method       ; 1 or 2
  _ACEExpand
```

## Performance

```
Version 1.2 Optimizations:
  - Unrolled inner loops
  - Precomputed lookup tables
  - 3x faster than v1.1

Memory Requirements:
  - Direct page: 256 bytes
  - Lookup tables: ~5.5KB
```

## Source Files

| File | Description |
|------|-------------|
| ace.asm | Complete ACE implementation |
| E16.ACE | E16 equates |
| M16.ACE | M16 macros |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| Sound Manager | Audio playback |
| Memory Manager | Handle operations |
| HyperCard IIGS | Audio compression |

## References

- GSToolbox/ACE/
- Apple IIGS Toolbox Reference Volume 3