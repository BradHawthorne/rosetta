# SANE (Standard Apple Numerics Environment) - Bank $FC Technical Reference

| Property | Value |
|----------|-------|
| Component | SANE (Standard Apple Numerics Environment) - Bank $FC Technical Reference |
| Tool Number | $0A |
| Address Range | $FC2000 - $FC4FFF |
| Size | 12,288 bytes |
| ROM Versions | ROM 01/03/04 compatible |
| Source Files | `GSToolbox/SANE/sane.asm` |


Source: `GSToolbox/SANE/sane.asm`
ROM Address: $FC4000 - $FC5FFF (8KB)
Tool Number: $0A
Version: ROM 01/03/04 compatible

## Overview

SANE provides IEEE 754-compliant floating-point arithmetic for the Apple IIGS, enabling applications to perform accurate mathematical computations without a hardware FPU.

**Key Capabilities:**
- IEEE 754 single (32-bit) and double (64-bit) precision
- Extended precision (80-bit) for intermediate calculations
- Transcendental functions (sin, cos, log, exp, etc.)
- Decimal-to-binary and binary-to-decimal conversion
- Exception handling (overflow, underflow, divide by zero)
- NaN (Not a Number) and infinity support

## Historical Context: Floating-Point Before FPUs (1985)

### The Problem: No Hardware Math

In 1985, hardware floating-point units cost as much as the computer itself:

```
Intel 8087 FPU (1980):     $150-$300 (IIGS cost ~$999)
Motorola 68881 FPU (1984): $200-$400

Alternative: Software floating-point
- Slower (100x-1000x vs hardware)
- But FREE and always available
- Apple's innovation: Make it ACCURATE
```

### Why IEEE 754 Mattered

Before IEEE 754 standardization (1985), every computer had different floating-point:

```
Pre-IEEE (chaos):                IEEE 754 (standard):
┌─────────────────────────┐      ┌─────────────────────────┐
│ VAX: DEC format         │      │ Same format everywhere  │
│ IBM: Hex floating       │      │ Predictable rounding    │
│ CDC: One's complement   │      │ Defined exceptions      │
│ Different results!      │      │ Portable programs!      │
└─────────────────────────┘      └─────────────────────────┘
```

Apple was one of the first companies to implement IEEE 754 in consumer products.

## IEEE 754 Number Formats

### Single Precision (32-bit)

```
 S EEEEEEEE MMMMMMMMMMMMMMMMMMMMMMM
 │ └──┬───┘ └──────────┬──────────┘
 │    │                │
 │    │                └── Mantissa (23 bits, implied leading 1)
 │    └─────────────────── Exponent (8 bits, bias 127)
 └──────────────────────── Sign (0=+, 1=-)

Range: ±1.18×10⁻³⁸ to ±3.40×10³⁸
Precision: ~7 decimal digits
```

### Double Precision (64-bit)

```
 S EEEEEEEEEEE MMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMM
 │ └────┬────┘ └─────────────────────────┬─────────────────────────┘
 │      │                                │
 │      │                                └── Mantissa (52 bits)
 │      └──────────────────────────────────── Exponent (11 bits, bias 1023)
 └─────────────────────────────────────────── Sign

Range: ±2.23×10⁻³⁰⁸ to ±1.80×10³⁰⁸
Precision: ~15 decimal digits
```

### Extended Precision (80-bit)

```
 S EEEEEEEEEEEEEEE MMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMM
 │ └──────┬──────┘ └───────────────────────────────┬────────────────────────────────┘
 │        │                                        │
 │        │                                        └── Mantissa (64 bits, explicit leading bit)
 │        └───────────────────────────────────────────── Exponent (15 bits, bias 16383)
 └────────────────────────────────────────────────────── Sign

Range: ±3.65×10⁻⁴⁹⁵¹ to ±1.19×10⁴⁹³²
Precision: ~19 decimal digits
Used for intermediate calculations to minimize rounding errors.
```

### Special Values

| Value | Exponent | Mantissa | Meaning |
|-------|----------|----------|---------|
| Zero | 0 | 0 | ±0.0 |
| Denormal | 0 | ≠0 | Very small number |
| Infinity | Max | 0 | ±∞ (overflow) |
| NaN | Max | ≠0 | Not a Number |

## SANE Architecture

### Internal Representation

SANE performs all calculations in 80-bit extended precision:

```
User Data                  SANE Internal              User Data
┌──────────┐              ┌──────────────┐           ┌──────────┐
│ Single   │──Convert──►  │   Extended   │──Convert─►│ Single   │
│ (32-bit) │              │   (80-bit)   │           │ (32-bit) │
└──────────┘              └──────┬───────┘           └──────────┘
                                 │
┌──────────┐                     │                   ┌──────────┐
│ Double   │──Convert──────►─────┴────────Convert───►│ Double   │
│ (64-bit) │                                         │ (64-bit) │
└──────────┘                                         └──────────┘
```

### Operation Flow

```asm
; Example: C = A + B (double precision)
                PushLong #A         ; Source operand 1
                PushLong #B         ; Source operand 2
                PushLong #C         ; Destination
                LDX #$0A0A          ; FADDD (add doubles)
                JSL $E10000

; SANE internally:
; 1. Load A → extend to 80-bit
; 2. Load B → extend to 80-bit
; 3. Perform 80-bit addition
; 4. Round result to 64-bit
; 5. Store to C
; 6. Set exception flags if needed
```

## API Reference

### Initialization

#### SANEBootInit ($010A) - ROM-only
Initialize SANE during cold boot.
**Never call from applications.**

#### SANEStartUp ($020A)
Initialize SANE for application use.
```
Input:  Stack - Direct page address (word)
Output: A = error code
```

#### SANEShutDown ($030A)
Release SANE resources.
```
Input:  None
Output: A = error code
```

### Basic Arithmetic (Single Precision)

| Function | Number | Description |
|----------|--------|-------------|
| FADDS | $0A0A | Add singles |
| FSUBS | $0B0A | Subtract singles |
| FMULS | $0C0A | Multiply singles |
| FDIVS | $0D0A | Divide singles |
| FNEGS | $0E0A | Negate single |
| FABSS | $0F0A | Absolute value |
| FCMPS | $100A | Compare singles |

### Basic Arithmetic (Double Precision)

| Function | Number | Description |
|----------|--------|-------------|
| FADDD | $110A | Add doubles |
| FSUBD | $120A | Subtract doubles |
| FMULD | $130A | Multiply doubles |
| FDIVD | $140A | Divide doubles |
| FNEGD | $150A | Negate double |
| FABSD | $160A | Absolute value |
| FCMPD | $170A | Compare doubles |

### Transcendental Functions

| Function | Number | Description |
|----------|--------|-------------|
| FSINX | $200A | Sine |
| FCOSX | $210A | Cosine |
| FTANX | $220A | Tangent |
| FATNX | $230A | Arctangent |
| FLOGX | $240A | Natural logarithm |
| FLOG2X | $250A | Base-2 logarithm |
| FLN1X | $260A | ln(1+x) |
| FLOG21X | $270A | log₂(1+x) |
| FEXPX | $280A | Exponential (eˣ) |
| FEXP2X | $290A | 2ˣ |
| FEXP1X | $2A0A | eˣ-1 |
| FEXP21X | $2B0A | 2ˣ-1 |
| FSQRTX | $2C0A | Square root |

### Conversion Functions

| Function | Number | Description |
|----------|--------|-------------|
| FL2X | $300A | Long integer to extended |
| FX2L | $310A | Extended to long integer |
| FI2X | $320A | Integer to extended |
| FX2I | $330A | Extended to integer |
| FS2X | $340A | Single to extended |
| FX2S | $350A | Extended to single |
| FD2X | $360A | Double to extended |
| FX2D | $370A | Extended to double |
| FP2X | $380A | Pascal string to extended |
| FX2P | $390A | Extended to Pascal string |

### Environment Control

| Function | Number | Description |
|----------|--------|-------------|
| FGETENV | $400A | Get environment word |
| FSETENV | $410A | Set environment word |
| FTESTXCP | $420A | Test exception flags |
| FSETXCP | $430A | Set exception flags |
| FPROCENTRY | $440A | Procedure entry |
| FPROCEXIT | $450A | Procedure exit |

## Exception Handling

### Environment Word

```
 15 14 13 12 11 10  9  8  7  6  5  4  3  2  1  0
┌──┬──┬──┬──┬──┬──┬──┬──┬──┬──┬──┬──┬──┬──┬──┬──┐
│IX│DZ│OF│UF│PM│  │  │  │IX│DZ│OF│UF│PM│  │RD│RD│
└──┴──┴──┴──┴──┴──┴──┴──┴──┴──┴──┴──┴──┴──┴──┴──┘
  Exception Flags     Exception Enables    Rounding
  (occurred)          (halt if set)         Mode
```

### Exception Types

| Bit | Name | Description |
|-----|------|-------------|
| 15/7 | IX | Inexact (result rounded) |
| 14/6 | DZ | Division by zero |
| 13/5 | OF | Overflow |
| 12/4 | UF | Underflow |
| 11/3 | PM | Invalid operation |

### Rounding Modes

| Value | Mode | Description |
|-------|------|-------------|
| 0 | TONEAREST | Round to nearest, ties to even |
| 1 | UPWARD | Round toward +∞ |
| 2 | DOWNWARD | Round toward -∞ |
| 3 | TOWARDZERO | Truncate toward zero |

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $0A01 | fpeInvalidOp | Invalid operation (0/0, ∞-∞) |
| $0A02 | fpeDivZero | Division by zero |
| $0A03 | fpeOverflow | Result too large |
| $0A04 | fpeUnderflow | Result too small |
| $0A05 | fpeInexact | Result was rounded |

## Historical Notes

SANE was developed primarily by Jerome Coonen, who was instrumental in creating the IEEE 754 standard itself:

1. **Origins**: Developed for Apple III (1980), refined for Macintosh (1984), ported to IIGS (1986)
2. **Quality**: SANE's accuracy was verified against mathematical tables to 19+ decimal digits
3. **Innovation**: First consumer implementation of IEEE 754 with full exception handling
4. **Performance**: ~100-500 cycles per operation (vs 3-10 cycles for hardware FPU)
5. **Legacy**: SANE concepts influenced later software floating-point libraries