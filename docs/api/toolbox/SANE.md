# SANE Component Documentation

## Overview

| Property | Value |
|----------|-------|
| Component | SANE (Standard Apple Numerics Environment) |
| Tool Number | $0A |
| Location | Bank $FC |
| ROM Versions | ROM01, ROM3 |

## Historical Context: IEEE 754 and Apple's Numeric Vision

### The Floating-Point Crisis

```
Before IEEE 754 (pre-1985):
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   Every computer had DIFFERENT floating-point formats:             │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   IBM 360:    Hexadecimal floating-point (base 16!)         │   │
│   │   PDP-11:     Two different formats (F and D)               │   │
│   │   VAX:        Yet another format                            │   │
│   │   CDC:        60-bit words, unique representation           │   │
│   │   8087:       Intel's proposed standard                     │   │
│   │                                                             │   │
│   │   PROBLEMS:                                                 │   │
│   │   • Same program, different results on different computers  │   │
│   │   • Scientific software was non-portable                    │   │
│   │   • No standard for handling errors (NaN, infinity)         │   │
│   │   • No standard for rounding                                │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   William Kahan (UC Berkeley) + Jerome Coonen + Harold Stone:       │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │  Created IEEE 754 standard (1985)                           │   │
│   │  • Binary representation (base 2)                           │   │
│   │  • Defined single (32-bit), double (64-bit), extended       │   │
│   │  • Standard rounding modes                                  │   │
│   │  • NaN (Not a Number) and Infinity handling                 │   │
│   │  • Exception flags for error detection                      │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

### Apple's Early Adoption

```
Apple's Numerics Vision:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   Apple II had NO floating-point in ROM!                            │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │  Applesoft BASIC: Slow interpreted FP in RAM                │   │
│   │  Wozniak's Integer BASIC: No FP at all                      │   │
│   │  Result: Apple II unsuitable for science/business           │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   Macintosh (1984): SANE in ROM!                                    │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │  Jerome Coonen implemented SANE for Mac                     │   │
│   │  First mass-market IEEE-754 compliant system                │   │
│   │  Could do accurate financial and scientific math            │   │
│   │                                                             │   │
│   │  FP68K package for 68000 (software)                         │   │
│   │  FP881 package for 68881/68882 (hardware FPU)               │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   Apple IIGS (1986): SANE in Toolbox!                               │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │  Same API as Macintosh (FP68K-compatible opcodes)           │   │
│   │  Implemented in 65816 assembly (no FPU)                     │   │
│   │  Software emulation of all operations                       │   │
│   │  92KB of code in sane.asm + 85KB in elems.asm!              │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

### Extended Precision: Why 80 Bits?

```
The Extended Format Rationale:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   IEEE 754 defines "extended" for internal calculations:            │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   Problem with double (64-bit):                             │   │
│   │                                                             │   │
│   │   double a = 1.0 / 3.0;     // 0.333333...                  │   │
│   │   double b = a * 3.0;        // Should be 1.0               │   │
│   │   double c = 1.0 - b;        // SHOULD be 0.0               │   │
│   │   // But rounding errors accumulate!                        │   │
│   │   // c might be 0.0000000000000001                          │   │
│   │                                                             │   │
│   │   Solution: Use EXTRA precision for intermediate values     │   │
│   │                                                             │   │
│   │   Extended (80-bit):                                        │   │
│   │   ┌─────────────────────────────────────────────────────┐   │   │
│   │   │ Sign │    Exponent     │  Integer + Fraction (64b) │   │   │
│   │   │  1b  │      15b        │          64 bits          │   │   │
│   │   └─────────────────────────────────────────────────────┘   │   │
│   │                                                             │   │
│   │   • 64-bit significand vs 53-bit in double                  │   │
│   │   • 11 extra bits of precision for rounding                 │   │
│   │   • Result: double calculations exact within double         │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   SANE uses Extended as its NATIVE format for all calculations     │
│   Single/Double are just storage formats, converted on load/store   │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

## Purpose

SANE provides IEEE-754 compliant floating-point arithmetic:
- Extended precision (80-bit) floating-point
- Single and double precision support
- Transcendental functions (sin, cos, exp, log, etc.)
- Decimal/binary conversions
- Exception handling (overflow, underflow, invalid, etc.)
- Comparison and classification operations

## Architecture

### Numeric Formats

SANE supports multiple numeric formats:

| Format | Size | Precision | Range |
|--------|------|-----------|-------|
| Single | 32 bits | ~7 digits | 10^-38 to 10^38 |
| Double | 64 bits | ~15 digits | 10^-308 to 10^308 |
| Extended | 80 bits | ~19 digits | 10^-4932 to 10^4932 |
| Comp | 64 bits | 18 digits | Integer (signed 64-bit) |

### Extended Format (80-bit)

| Bits | Field | Description |
|------|-------|-------------|
| 79 | Sign | 0=positive, 1=negative |
| 64-78 | Exponent | Biased exponent (bias=16383) |
| 63 | Integer | Explicit integer bit |
| 0-62 | Fraction | Significand fraction |

### IEEE Exception Flags

| Flag | Bit | Description |
|------|-----|-------------|
| Invalid | 0 | Invalid operation |
| Underflow | 1 | Result underflowed |
| Overflow | 2 | Result overflowed |
| Div-by-Zero | 3 | Division by zero |
| Inexact | 4 | Result was rounded |

## Entry Points

| Address | Name | Purpose |
|---------|------|---------|
| $E10A00 | SANE_DISPATCH | SANE dispatch vector |

## Architecture: FP68K Opcode Interface

SANE uses an opcode-based interface inherited from the Macintosh FP68K package. Most floating-point operations are performed by pushing operand pointers and an opcode word, then calling one of three dispatch routines:

| Dispatcher | Call | Handles |
|------------|------|---------|
| Eight16 | $090A | Basic arithmetic, comparisons, conversions |
| DecStr | $0A0A | Decimal/string conversions |
| Elems816 | $0B0A | Transcendental and elementary functions |

### FP68K Opcode Format

```
Bits 0-4:   Operation code
Bits 5-7:   Not read by FP816
Bits 8-10:  Format of the non-Extended operand (the source of an arithmetic
            operation or of FOZ2X; the destination of FOX2Z)
Bits 12-14: Format of the Extended side (0 for every documented call)
```

Corrected 2026-10-22 (ledger LOOPA-01) from Apple's `Eight16`
(`GSToolbox/SANE/sane.asm`: `pla / sta opword / xba / tay / and #$7`) and ORCA's
`AInclude/E16.SANE`. This table previously put the formats in bits 5-8; the
runtime and the simulator followed it, and on the real SANE every conversion ran
as Extended.

### Operand Format Codes

| Code | Mask (E16.SANE) | Format |
|------|-----------------|--------|
| 0 | `FFEXT  $000` | Extended (80-bit) |
| 1 | `FFDBL  $100` | Double (64-bit) |
| 2 | `FFSGL  $200` | Single (32-bit) |
| 3 | `FFLNG  $300` | LongInt (32-bit integer) |
| 4 | `FFINT  $400` | Integer (16-bit integer) |
| 5 | `FFCOMP $500` | Comp (64-bit integer) |

So `FI2X` = `$040E`, `FX2L` = `$0310`, `FD2X` = `$010E` (ORCA `M16.SANE`).

## Function Reference

### Initialization

| Function | Number | Description |
|----------|--------|-------------|
| SANEBootInit | $010A | Boot-time initialization |
| SANEStartUp | $020A | Start SANE |
| SANEShutDown | $030A | Shut down SANE |
| SANEVersion | $040A | Get version number |
| SANEReset | $050A | Reset SANE |
| SANEStatus | $060A | Get SANE status |

### Core Arithmetic (via Eight16 $090A)

| Opcode | Name | Description |
|--------|------|-------------|
| $00 | FOADD | Add (dest = dest + src) |
| $02 | FOSUB | Subtract (dest = dest - src) |
| $04 | FOMUL | Multiply (dest = dest * src) |
| $06 | FODIV | Divide (dest = dest / src) |
| $0C | FOREM | Remainder |
| $0D | FONEG | Negate |
| $0E | FOZ2X | Convert to extended |
| $0F | FOABS | Absolute value |
| $10 | FOX2Z | Convert from extended |
| $12 | FOSQRT | Square root |
| $14 | FORTI | Round to integral value |
| $16 | FOTTI | Truncate to integral value |
| $18 | FOSCALB | Binary scale |
| $1A | FOLOGB | Binary logarithm |
| $1C | FOCLASS | Classify number |

### Comparison Operations (via Eight16 $090A)

| Opcode | Name | Description |
|--------|------|-------------|
| $08 | FOCMP | Compare, no exception if unordered |
| $0A | FOCPX | Compare, signal exception if unordered |

### Transcendental Functions (via ELEMS816)

Transcendental functions are accessed through the Elems816 ($0B0A) dispatcher using opcodes:

| Function | Opcode | Description |
|----------|--------|-------------|
| FOLNX | $00 | Natural logarithm ln(x) |
| FOLOG2X | $02 | Base-2 logarithm log₂(x) |
| FOLN1X | $04 | ln(1+x) |
| FOLOG21X | $06 | Log₂(1+x) |
| FOEXPX | $08 | Exponential e^x |
| FOEXP2X | $0A | Power of 2 (2^x) |
| FOEXP1X | $0C | e^x - 1 |
| FOEXP21X | $0E | 2^x - 1 |
| FOXPWRI | $10 | Integer power x^i |
| FOXPWRY | $12 | General power x^y |
| FOCOMPOUND | $14 | Compound interest |
| FOANNUITY | $16 | Annuity calculation |
| FOATANX | $18 | Arctangent |
| FOSINX | $1A | Sine |
| FOCOSX | $1C | Cosine |
| FOTANX | $1E | Tangent |

The four rows above were one slot off until 2026-10-22 (ledger LOOPA-01): they
listed SINX $18, COSX $1A, TANX $1C, ATANX $1E. The order is Apple's `ELEMSTAB`
in `GSToolbox/SANE/elems.asm`, indexed by opcode/2, and ORCA's `E16.SANE`.
| FORANDOM | $20 | Random number |

### Conversion Operations

**Type Conversions (via Eight16 $090A):**

| Opcode | Name | Description |
|--------|------|-------------|
| $0E | FOZ2X | Convert to extended |
| $10 | FOX2Z | Convert from extended |

**Decimal/String Conversions (via DecStr $0A0A):**

| Opcode | Name | Description |
|--------|------|-------------|
| $00 | FOPSTR2DEC | Pascal string to decimal record |
| $01 | FODEC2STR | Decimal record to string |
| $02 | FOCSTR2DEC | C string to decimal record |

### Environment Control (via Eight16 $090A)

| Opcode | Name | Description |
|--------|------|-------------|
| $01 | FOSETENV | Set environment word |
| $03 | FOGETENV | Get environment word |
| $15 | FOSETXCP | Set exception flags |
| $1B | FOTESTXCP | Test exception flags |
| $17 | FOPROCENTRY | Procedure entry (save environment) |
| $19 | FOPROCEXIT | Procedure exit (restore environment) |

## Function Details

### SANEStartUp ($020A)

```
Input:  Stack - Direct page address (word)
Output: Accumulator - Error code
```

Starts SANE for an application. Initializes the floating-point environment.

ONE parameter word. Apple's `SaneStartup` (`GSToolbox/SANE/sane.asm`) reads
`lda ZPToUse,s` with `ZPToUse = RTL2+3 = 7` and returns through `oEndCall2`,
which removes two bytes. This entry previously listed a user-ID word as well;
`crt0.s` pushed both and the extra word stayed on the stack (ledger LOOPA-01).
The page is SANE's direct page, so it is bank-`$00` memory: allocate it with
NewHandle (attributes `$C015`, location `$00000000`), never as a label in the
program image, whose bank the loader chooses.

### FPAdd ($090A)

```
Input:  Stack - Source pointer (long) - extended format
              - Destination pointer (long) - extended format
Output: Destination updated with sum
        Accumulator - Error code
```

Adds source to destination: `dest = dest + src`

### FPMul ($0B0A)

```
Input:  Stack - Source pointer (long)
              - Destination pointer (long)
Output: Destination updated with product
        Accumulator - Error code
```

Multiplies destination by source: `dest = dest * src`

### FPDiv ($0C0A)

```
Input:  Stack - Source pointer (long) (divisor)
              - Destination pointer (long) (dividend)
Output: Destination updated with quotient
        Accumulator - Error code
```

Divides destination by source: `dest = dest / src`

### FPCmp ($0D0A)

```
Input:  Stack - Source1 pointer (long)
              - Source2 pointer (long)
Output: Stack - Comparison result (word)
        Accumulator - Error code
```

Compares two extended numbers, returns relation code.

**Relation Codes:**
| Code | Meaning |
|------|---------|
| -1 | Source1 < Source2 |
| 0 | Source1 = Source2 |
| 1 | Source1 > Source2 |
| 2 | Unordered (NaN) |

### FPSqrt ($120A)

```
Input:  Stack - Destination pointer (long)
Output: Destination updated with square root
        Accumulator - Error code
```

Computes square root of destination in place.

### Dec2Str (DecStr816 $0A0A, opcode FODEC2STR $0001)

```
Input:  Stack - DecForm pointer (long)          pushed first
              - Decimal record pointer (long)
              - String pointer (long)
              - OPWORD $0001                     pushed last
Output: String filled with the formatted number
```

Converts a decimal record to a Pascal string, as `Procedure Dec2Str (f : DecForm; d : decimal;
var y : DecStr)`.  The text is '-' for a negative number, otherwise a blank in FLOAT style and
nothing in FIXED; FLOAT is `d.ddd` then `e+n`/`e-n`; FIXED places the point by the exponent and
pads to `digits` places.  An invalid record or a result over 80 characters gives "?".

### Str2Dec (DecStr816 $0A0A, opcode FOPSTR2DEC $0000)

```
Input:  Stack - String pointer (long)           pushed first
              - Index pointer (long)            word, 1-based; updated
              - Decimal record pointer (long)
              - validPrefix pointer (long)      word (boolean)
              - OPWORD $0000                     pushed last
Output: Decimal record filled, index past the last character accepted
```

Parses a Pascal string into a decimal record.  FOCSTR2DEC ($0002) takes a C string.

Source: GSToolbox/SANE/sane.asm (the DecStr dispatch, `Dec2Str`, `Str2Dec`/`CStr2Dec`) and
A.U.G/Finder all.macros (`FOPRD`).  These entries said $180A/$190A, named no DecForm and gave
Str2Dec a word index on the stack; ledger P-sane-dec corrected them.

### GetEnv / SetEnv ($1C0A / $1D0A)

```
GetEnv:
Input:  Stack - Space for result (word)
Output: Stack - Environment word (word)

SetEnv:
Input:  Stack - Environment word (word)
Output: Accumulator - Error code
```

Gets/sets the SANE environment word controlling rounding mode and exceptions.

**Environment Word Format:**
| Bits | Field |
|------|-------|
| 0-4 | Exception flags |
| 5-12 | Reserved |
| 13-14 | Rounding mode |
| 15 | Reserved |

**Rounding Modes:**
| Value | Mode |
|-------|------|
| 0 | Round to nearest |
| 1 | Round toward zero |
| 2 | Round up (toward +∞) |
| 3 | Round down (toward -∞) |

### FPClass ($110A)

```
Input:  Stack - Number pointer (long)
Output: Stack - Class code (word)
        Accumulator - Error code
```

Classifies a floating-point number.

**Class Codes:**
| Code | Class |
|------|-------|
| 0 | Signaling NaN |
| 1 | Quiet NaN |
| 2 | Infinite |
| 3 | Zero |
| 4 | Normal |
| 5 | Denormal |

## Data Structures

### Extended Format (10 bytes)

```
Offset 0-7: Significand (64 bits, little-endian)
Offset 8-9: Sign (bit 15) + Exponent (bits 0-14)
```

### Decimal Record

| Offset | Size | Name | Description |
|--------|------|------|-------------|
| $00 | 1 | sgn | Sign (0=positive, 1=negative) |
| $01 | 1 | unused | Reserved |
| $02 | 2 | exp | Decimal exponent |
| $04 | 29 | sig | Significand string (Pascal string) |

### Environment Word

| Bit | Description |
|-----|-------------|
| 0 | Invalid exception |
| 1 | Underflow exception |
| 2 | Overflow exception |
| 3 | Division by zero |
| 4 | Inexact result |
| 13-14 | Rounding direction |

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $0000 | noError | No error |
| $0A01 | invalidOp | Invalid operation |
| $0A02 | divByZero | Division by zero |
| $0A03 | overflow | Overflow occurred |
| $0A04 | underflow | Underflow occurred |

## Version

SANE version $0300 (3.0).

## Usage Examples

### Basic Arithmetic

```asm
; Add two extended numbers
        PushLong #Value1        ; Source (addend)
        PushLong #Result        ; Destination (augend + result)
        _FPAdd
        BCS @error

; Multiply
        PushLong #Value2        ; Source (multiplier)
        PushLong #Result        ; Destination (multiplicand + result)
        _FPMul

; Compute square root
        PushLong #Result
        _FPSqrt
```

### Converting String to Number

```asm
; Parse a Pascal string to extended (the owned runtime's Str2Num, ledger P-sane-dec)
        PushLong #InputString   ; Pascal string
        PushLong #Index         ; word, set to 1 first
        PushLong #DecimalRec    ; decimal record (sgn, exp, sig[28])
        PushLong #ValidPrefix   ; word
        PEA     $0000           ; FOPSTR2DEC
        LDX     #$0A0A          ; DecStr816
        JSL     $E10000

        PushLong #DecimalRec
        PushLong #ExtendedNum
        PEA     $0009           ; FDEC2X = FFEXT+FOD2B
        LDX     #$090A          ; FP816
        JSL     $E10000
```

### Formatting Number as String

```asm
; Format an extended (the owned runtime's Num2Str)
        PushLong #DecForm       ; style, digits
        PushLong #ExtendedNum
        PushLong #DecimalRec
        PEA     $000B           ; FX2DEC = FFEXT+FOB2D
        LDX     #$090A          ; FP816
        JSL     $E10000

        PushLong #DecForm
        PushLong #DecimalRec
        PushLong #OutputString
        PEA     $0001           ; FODEC2STR
        LDX     #$0A0A          ; DecStr816
        JSL     $E10000
```

### Checking Exceptions

```asm
; Save environment, do calculation, check for errors
        PushWord #0
        _GetEnv
        PullWord SavedEnv

        ; Do calculation
        PushLong #A
        PushLong #B
        _FPDiv

        ; Check for division by zero
        PushWord #0
        _GetEnv
        PullWord CurrentEnv

        LDA CurrentEnv
        AND #%00001000          ; Div-by-zero flag
        BNE @divByZero
```

## Cross-References

### Calls Made (External)

| Target | Purpose |
|--------|---------|
| Memory Manager ($02) | Workspace allocation |

### Tools That Use SANE

- QuickDraw ($04) - Coordinate calculations
- Font Manager ($1B) - Font scaling
- All applications requiring floating-point math
- Spreadsheets, calculators, scientific applications

### Related Standards

- IEEE 754-1985 Standard for Binary Floating-Point Arithmetic
- Apple Numerics Manual (Second Edition)

---
*Documentation Version: 2.0*
