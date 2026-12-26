# SANE Equates

| Property | Value |
|----------|-------|
| Component | SANE Equates |
| Address Range | $FC2000 - $FC4FFF |
| Size | 12,288 bytes |


ROM Banks: $FC (Tool #0A)
Verified against: Apple IIGS ROM

## Tool Information

| Equate | Value | Description |
|--------|-------|-------------|
| SANETool | $0A | SANE tool number |
| SANE_DISPATCH | $E10A00 | Toolbox dispatch entry |

## Function Numbers

### Initialization

| Equate | Value | Function |
|--------|-------|----------|
| _SANEBootInit | $010A | Boot initialization (ROM only) |
| _SANEStartUp | $020A | Initialize for application |
| _SANEShutDown | $030A | Release resources |
| _SANEVersion | $040A | Get version |
| _SANEReset | $050A | Reset SANE |
| _SANEStatus | $060A | Get status |

### Single Precision Operations

| Equate | Value | Function |
|--------|-------|----------|
| _FADDS | $0A0A | Add singles |
| _FSUBS | $0B0A | Subtract singles |
| _FMULS | $0C0A | Multiply singles |
| _FDIVS | $0D0A | Divide singles |
| _FNEGS | $0E0A | Negate single |
| _FABSS | $0F0A | Absolute value |
| _FCMPS | $100A | Compare singles |
| _FSQRTS | $2C0A | Square root (single) |

### Double Precision Operations

| Equate | Value | Function |
|--------|-------|----------|
| _FADDD | $110A | Add doubles |
| _FSUBD | $120A | Subtract doubles |
| _FMULD | $130A | Multiply doubles |
| _FDIVD | $140A | Divide doubles |
| _FNEGD | $150A | Negate double |
| _FABSD | $160A | Absolute value |
| _FCMPD | $170A | Compare doubles |
| _FSQRTD | $2D0A | Square root (double) |

### Extended Precision Operations

| Equate | Value | Function |
|--------|-------|----------|
| _FADDX | $180A | Add extended |
| _FSUBX | $190A | Subtract extended |
| _FMULX | $1A0A | Multiply extended |
| _FDIVX | $1B0A | Divide extended |
| _FNEGX | $1C0A | Negate extended |
| _FABSX | $1D0A | Absolute value |
| _FCMPX | $1E0A | Compare extended |
| _FSQRTX | $2E0A | Square root (extended) |

### Transcendental Functions

| Equate | Value | Function |
|--------|-------|----------|
| _FSINX | $200A | Sine |
| _FCOSX | $210A | Cosine |
| _FTANX | $220A | Tangent |
| _FATNX | $230A | Arctangent |
| _FLOGX | $240A | Natural log (ln) |
| _FLOG2X | $250A | Base-2 log |
| _FLN1X | $260A | ln(1+x) |
| _FLOG21X | $270A | log₂(1+x) |
| _FEXPX | $280A | e^x |
| _FEXP2X | $290A | 2^x |
| _FEXP1X | $2A0A | e^x - 1 |
| _FEXP21X | $2B0A | 2^x - 1 |

### Conversion Functions

| Equate | Value | Function |
|--------|-------|----------|
| _FL2X | $300A | Long to extended |
| _FX2L | $310A | Extended to long |
| _FI2X | $320A | Integer to extended |
| _FX2I | $330A | Extended to integer |
| _FS2X | $340A | Single to extended |
| _FX2S | $350A | Extended to single |
| _FD2X | $360A | Double to extended |
| _FX2D | $370A | Extended to double |
| _FC2X | $380A | Comp to extended |
| _FX2C | $390A | Extended to comp |

### String Conversion

| Equate | Value | Function |
|--------|-------|----------|
| _FP2X | $3A0A | Pascal string to extended |
| _FX2P | $3B0A | Extended to Pascal string |
| _FDEC2X | $3C0A | Decimal record to extended |
| _FX2DEC | $3D0A | Extended to decimal record |

### Environment Control

| Equate | Value | Function |
|--------|-------|----------|
| _FGETENV | $400A | Get environment word |
| _FSETENV | $410A | Set environment word |
| _FTESTXCP | $420A | Test exception flags |
| _FSETXCP | $430A | Set exception flags |
| _FPROCENTRY | $440A | Procedure entry |
| _FPROCEXIT | $450A | Procedure exit |

## Data Type Sizes

| Equate | Value | Description |
|--------|-------|-------------|
| SINGLE_SIZE | 4 | Single precision (32-bit) |
| DOUBLE_SIZE | 8 | Double precision (64-bit) |
| EXTENDED_SIZE | 10 | Extended precision (80-bit) |
| COMP_SIZE | 8 | Computational (64-bit integer) |

## IEEE Format Bits

### Single Precision

| Equate | Value | Description |
|--------|-------|-------------|
| S_SIGN_BIT | $80000000 | Sign bit position |
| S_EXP_MASK | $7F800000 | Exponent mask |
| S_MANT_MASK | $007FFFFF | Mantissa mask |
| S_EXP_BIAS | 127 | Exponent bias |
| S_EXP_MAX | 255 | Maximum exponent (special) |

### Double Precision

| Equate | Value | Description |
|--------|-------|-------------|
| D_SIGN_BIT | $8000000000000000 | Sign bit |
| D_EXP_BIAS | 1023 | Exponent bias |
| D_EXP_MAX | 2047 | Maximum exponent |

### Extended Precision

| Equate | Value | Description |
|--------|-------|-------------|
| X_EXP_BIAS | 16383 | Exponent bias |
| X_EXP_MAX | 32767 | Maximum exponent |

## Environment Word Bits

| Equate | Value | Bit | Description |
|--------|-------|-----|-------------|
| ENV_IX_FLAG | $8000 | 15 | Inexact occurred |
| ENV_DZ_FLAG | $4000 | 14 | Divide by zero occurred |
| ENV_OF_FLAG | $2000 | 13 | Overflow occurred |
| ENV_UF_FLAG | $1000 | 12 | Underflow occurred |
| ENV_PM_FLAG | $0800 | 11 | Invalid operation occurred |
| ENV_IX_ENABLE | $0080 | 7 | Enable inexact exception |
| ENV_DZ_ENABLE | $0040 | 6 | Enable div zero exception |
| ENV_OF_ENABLE | $0020 | 5 | Enable overflow exception |
| ENV_UF_ENABLE | $0010 | 4 | Enable underflow exception |
| ENV_PM_ENABLE | $0008 | 3 | Enable invalid exception |
| ENV_RND_MASK | $0003 | 1-0 | Rounding mode mask |

## Rounding Modes

| Equate | Value | Description |
|--------|-------|-------------|
| RND_NEAREST | $00 | Round to nearest, ties to even |
| RND_UPWARD | $01 | Round toward +infinity |
| RND_DOWNWARD | $02 | Round toward -infinity |
| RND_TOZERO | $03 | Round toward zero (truncate) |

## Comparison Results

| Equate | Value | Description |
|--------|-------|-------------|
| CMP_EQUAL | $00 | A == B |
| CMP_LESS | $01 | A < B |
| CMP_GREATER | $02 | A > B |
| CMP_UNORDERED | $03 | A or B is NaN |

## Error Codes

| Equate | Value | Description |
|--------|-------|-------------|
| fpeInvalidOp | $0A01 | Invalid operation |
| fpeDivZero | $0A02 | Division by zero |
| fpeOverflow | $0A03 | Overflow |
| fpeUnderflow | $0A04 | Underflow |
| fpeInexact | $0A05 | Inexact result |
| fpeNotStarted | $0A06 | SANE not started |

## Decimal Record Structure

For string conversion functions:

| Equate | Offset | Size | Description |
|--------|--------|------|-------------|
| decSgn | $00 | 1 | Sign (0=+, 1=-) |
| decExp | $01 | 2 | Decimal exponent |
| decSig | $03 | 20 | Significand digits (ASCII) |
| decRecSize | $17 | - | Total size (23 bytes) |

## Mathematical Constants

| Equate | Value | Description |
|--------|-------|-------------|
| PI_EXTENDED | (10 bytes) | π = 3.14159... |
| E_EXTENDED | (10 bytes) | e = 2.71828... |
| LN2_EXTENDED | (10 bytes) | ln(2) = 0.69314... |
| LN10_EXTENDED | (10 bytes) | ln(10) = 2.30258... |
