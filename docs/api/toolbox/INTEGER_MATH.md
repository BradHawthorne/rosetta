# Integer Math Component Documentation

## Overview

| Property | Value |
|----------|-------|
| Component | Integer Math |
| Tool Number | $0B |
| Location | Bank $FC |
| ROM Versions | ROM01, ROM3 |
## Historical Context: Fixed-Point Graphics Before GPUs

### The Performance Problem

```
Floating-Point vs Integer Speed (1986):
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   65816 CPU has NO floating-point hardware:                         │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   Operation              │ Cycles (approximate)             │   │
│   │   ───────────────────────┼──────────────────────────────────│   │
│   │   Integer ADD (16-bit)   │        2-3 cycles                │   │
│   │   Integer MUL (16-bit)   │       50-100 cycles              │   │
│   │   SANE FP ADD (80-bit)   │     500-1000 cycles              │   │
│   │   SANE FP MUL (80-bit)   │    1000-2000 cycles              │   │
│   │   SANE sin/cos           │    5000-10000 cycles             │   │
│   │                                                             │   │
│   │   For games/graphics: FP is TOO SLOW!                       │   │
│   │   60 fps = 16.67ms per frame                                │   │
│   │   At 2.8 MHz, that's only 46,667 cycles per frame           │   │
│   │   One FP sine = 20% of frame budget!                        │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   SOLUTION: Fixed-point arithmetic                                  │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

### Fixed-Point: The Gaming Industry Secret

```
Fixed-Point Concept:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   Fixed-point = Treat integers as having implicit decimal point     │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   16.16 Fixed-Point (32 bits):                              │   │
│   │   ┌────────────────────┬────────────────────┐               │   │
│   │   │  Integer (16 bits) │  Fraction (16 bits)│               │   │
│   │   │     ±32767         │    .00001525...    │               │   │
│   │   └────────────────────┴────────────────────┘               │   │
│   │                ↑                                            │   │
│   │        Implicit decimal point                               │   │
│   │                                                             │   │
│   │   Examples:                                                 │   │
│   │   $00010000 = 1.0      (1 * 65536 = 65536)                 │   │
│   │   $00018000 = 1.5      (1.5 * 65536 = 98304)               │   │
│   │   $00008000 = 0.5      (0.5 * 65536 = 32768)               │   │
│   │   $FFFF0000 = -1.0     (two's complement)                  │   │
│   │                                                             │   │
│   │   Multiplication: result = (a * b) >> 16                    │   │
│   │   Division:       result = (a << 16) / b                    │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   Used EVERYWHERE in 1980s-1990s games:                             │
│   • DOOM (1993) - all 3D rendering                                  │
│   • Star Fox (1993) - Super FX chip uses fixed-point               │
│   • PlayStation 1 (1994) - no FPU, all fixed-point                 │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

### QuickDraw and Fixed-Point

```
QuickDraw II Coordinate System:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   QuickDraw uses Fixed-point for precision:                         │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   Screen Coordinates (640x200 max):                         │   │
│   │   • Integer part: pixel position (0-639, 0-199)             │   │
│   │   • Fraction part: sub-pixel precision for anti-aliasing    │   │
│   │                                                             │   │
│   │   Scaling Operations:                                       │   │
│   │   • Window to world coordinate transforms                   │   │
│   │   • Font scaling (12pt at 1.5x = 18pt)                     │   │
│   │   • Pattern scaling for fills                               │   │
│   │                                                             │   │
│   │   FixRatio usage:                                           │   │
│   │   newWidth = FixMul(oldWidth, FixRatio(640, 320))           │   │
│   │   // Scale from 320-mode to 640-mode                        │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   Animation uses Fract (2.30) for higher precision:                │
│   • 30 fractional bits = 1 billionth precision                     │
│   • Perfect for gradual velocity changes                           │
│   • sin/cos return Fract for smooth rotation                       │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

## Purpose

Integer Math provides fast integer and fixed-point arithmetic operations:
- 16-bit and 32-bit integer multiplication and division
- Fixed-point (16.16) arithmetic
- Fractional (2.30) arithmetic
- Trigonometric functions (sin, cos, atan2)
- Binary/decimal/hexadecimal conversions
- Word extraction utilities

## Architecture

### Numeric Formats

| Format | Size | Description |
|--------|------|-------------|
| Integer | 16 bits | Signed or unsigned word |
| LongInt | 32 bits | Signed or unsigned long |
| Fixed | 32 bits | 16.16 fixed-point (high word = integer, low word = fraction) |
| Fract | 32 bits | 2.30 fixed-point (2 integer bits, 30 fraction bits) |
| Extended | 80 bits | SANE extended precision floating-point |

### Fixed-Point Format (16.16)

```
Bit:  31        16 15         0
      [Integer   ] [Fraction   ]

Examples:
  $00010000 = 1.0
  $00018000 = 1.5
  $FFFF0000 = -1.0
```

### Fractional Format (2.30)

```
Bit:  31 30      0
      [I] [Fraction (30 bits)]

Range: -2.0 to +1.999... (approximately)
Examples:
  $40000000 = 1.0
  $20000000 = 0.5
  $C0000000 = -1.0
```

## Entry Points

| Address | Name | Purpose |
|---------|------|---------|
| $E10B00 | INTMATH_DISPATCH | Integer Math dispatch vector |

## Function Reference

### Initialization

| Function | Number | Description |
|----------|--------|-------------|
| IMBootInit | $010B | Boot-time initialization |
| IMStartUp | $020B | Start Integer Math |
| IMShutDown | $030B | Shut down Integer Math |
| IMVersion | $040B | Get version number |
| IMReset | $050B | Reset Integer Math |
| IMStatus | $060B | Get status (returns $FFFF if active) |

### Integer Arithmetic

| Function | Number | Description |
|----------|--------|-------------|
| Multiply | $080B | Multiply two 16-bit integers |
| SDivide | $090B | Signed 16-bit divide with remainder |
| UDivide | $0A0B | Unsigned 16-bit divide with remainder |
| LongMul | $0B0B | Multiply two 32-bit integers |
| LongDiv | $0C0B | Divide two 32-bit integers |

### Fixed-Point Arithmetic

| Function | Number | Description |
|----------|--------|-------------|
| FixRatio | $0D0B | Create fixed from numerator/denominator |
| FixMul | $0E0B | Multiply two fixed-point numbers |
| FixDiv | $100B | Divide two fixed-point numbers |
| FixRound | $120B | Round fixed to nearest integer |

### Fractional Arithmetic

| Function | Number | Description |
|----------|--------|-------------|
| FracMul | $0F0B | Multiply two fractional numbers |
| FracDiv | $110B | Divide two fractional numbers |
| FracSqrt | $130B | Square root of fractional |

### Trigonometric Functions

| Function | Number | Description |
|----------|--------|-------------|
| FracCos | $140B | Cosine (input: Fixed radians, output: Fract) |
| FracSin | $150B | Sine (input: Fixed radians, output: Fract) |
| FixATan2 | $160B | Arctangent of y/x (returns Fixed radians) |

### Word Extraction

| Function | Number | Description |
|----------|--------|-------------|
| HiWord | $170B | Extract high word from long |
| LoWord | $180B | Extract low word from long |

### Type Conversions

| Function | Number | Description |
|----------|--------|-------------|
| Long2Fix | $190B | Convert long integer to fixed |
| Fix2Long | $1A0B | Convert fixed to long integer |
| Fix2Frac | $1B0B | Convert fixed to fractional |
| Frac2Fix | $1C0B | Convert fractional to fixed |
| Fix2X | $1D0B | Convert fixed to Extended (80-bit) |
| Frac2X | $1E0B | Convert fractional to Extended |
| X2Fix | $1F0B | Convert Extended to fixed |
| X2Frac | $200B | Convert Extended to fractional |

### String Conversions

| Function | Number | Description |
|----------|--------|-------------|
| Int2Hex | $210B | Integer to hexadecimal string |
| Long2Hex | $220B | Long to hexadecimal string |
| Hex2Int | $230B | Hexadecimal string to integer |
| Hex2Long | $240B | Hexadecimal string to long |
| Int2Dec | $250B | Integer to decimal string |
| Long2Dec | $260B | Long to decimal string |
| Dec2Int | $270B | Decimal string to integer |
| Dec2Long | $280B | Decimal string to long |
| HexIt | $290B | Convert word to 4-byte hex ASCII |

## Function Details

### Multiply ($080B)

```
Input:  Stack - M1 (word) - first multiplicand
              - M2 (word) - second multiplicand
Output: Stack - Result (long) - 32-bit unsigned product
        Low word is signed result, full long is unsigned result
```

Multiplies two 16-bit values, returning a 32-bit result.

### SDivide ($090B)

```
Input:  Stack - Numerator (word) - signed
              - Denominator (word) - signed
Output: Stack - Quotient (word) - signed
              - Remainder (word) - same sign as numerator
        Accumulator - Error code
```

Signed division. Remainder has the same sign as the numerator.

### UDivide ($0A0B)

```
Input:  Stack - Numerator (word) - unsigned
              - Denominator (word) - unsigned
Output: Stack - Quotient (word)
              - Remainder (word)
        Accumulator - Error code
```

Unsigned division with remainder.

### LongMul ($0B0B)

```
Input:  Stack - M1 (long) - first multiplicand
              - M2 (long) - second multiplicand
Output: Stack - Result (8 bytes) - 64-bit product
        Accumulator - Error code
```

Multiplies two 32-bit values, returning a 64-bit result.

### LongDiv ($0C0B)

```
Input:  Stack - Numerator (long)
              - Denominator (long)
Output: Stack - Quotient (long)
              - Remainder (long)
        Accumulator - Error code
```

Divides two 32-bit values with 32-bit quotient and remainder.

### FixRatio ($0D0B)

```
Input:  Stack - Numerator (word)
              - Denominator (word)
Output: Stack - Result (Fixed)
        Accumulator - Error code
```

Creates a fixed-point number from a ratio: `Result = Numerator / Denominator`

The high word is `Numerator DIV Denominator`, the low word is the fractional remainder.

### FixMul ($0E0B)

```
Input:  Stack - X (Fixed) - multiplicand
              - Y (Fixed) - multiplier
Output: Stack - Result (Fixed) - product
        Accumulator - Error code
```

Multiplies two fixed-point numbers: `Result = X * Y`

### FixDiv ($100B)

```
Input:  Stack - X (Fixed) - dividend
              - Y (Fixed) - divisor
Output: Stack - Result (Fixed) - quotient
        Accumulator - Error code
```

Divides two fixed-point numbers: `Result = X / Y`

### FracMul ($0F0B) / FracDiv ($110B)

Same calling convention as FixMul/FixDiv but uses Fract format (2.30).

### FixRound ($120B)

```
Input:  Stack - F (Fixed) - value to round
Output: Stack - Result (word) - rounded integer
        Accumulator - Error code
```

Rounds a fixed-point number to the nearest integer.

### FracSqrt ($130B)

```
Input:  Stack - X (Fract) - value (treated as unsigned)
Output: Stack - Result (Fract) - square root
        Accumulator - Error code
```

Computes square root. The leading two bits are treated as integer (unsigned interpretation).

### FracCos ($140B) / FracSin ($150B)

```
Input:  Stack - X (Fixed) - angle in radians
Output: Stack - Result (Fract) - cosine or sine value
        Accumulator - Error code
```

Computes trigonometric functions. Input is a fixed-point angle in radians.

### FixATan2 ($160B)

```
Input:  Stack - X (Fract) - x coordinate
              - Y (Fract) - y coordinate
Output: Stack - Result (Fixed) - angle in radians [-PI to +PI]
        Accumulator - Error code
```

Computes the arctangent of y/x, handling all quadrants correctly.

### Int2Hex ($210B)

```
Input:  Stack - Value (word) - integer to convert
              - StrPtr (long) - pointer to output string
              - Length (word) - maximum string length
Output: String filled with hex representation
        Accumulator - Error code
```

Converts integer to hexadecimal string (e.g., $1234 -> "1234").

### Int2Dec ($250B)

```
Input:  Stack - Value (word) - integer to convert
              - StrPtr (long) - pointer to output string
              - Length (word) - maximum string length
              - Signed (word) - non-zero if signed conversion
Output: String filled with decimal representation
        Accumulator - Error code
```

Converts integer to decimal string. String is right-justified with leading spaces.

### Dec2Int ($270B)

```
Input:  Stack - StrPtr (long) - pointer to input string
              - Length (word) - string length
              - Signed (word) - non-zero if signed conversion
Output: Stack - Result (word) - converted value
        Accumulator - Error code
```

Parses a decimal string into an integer. Handles leading spaces, optional sign.

### HexIt ($290B)

```
Input:  Stack - Value (word) - value to convert
Output: Stack - Result (long) - 4 ASCII hex characters
        Accumulator - Error code
```

Returns 4 bytes representing the hex ASCII of the input word.

Example: Input $1234 -> Output $31323334 ("1234" as ASCII bytes)

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $0000 | noError | No error |
| $0B01 | imBadParam | Invalid parameter (divide by zero) |
| $0B02 | imBadChar | Invalid character in string |
| $0B03 | imOverflow | Result overflow |
| $0B04 | imShortStr | String too short for result |

## Source Correlation

### Source Files

| File | Content |
|------|---------|
| `(GS/OS toolbox source)` | Complete Integer Math implementation |
| `(GS/OS toolbox source)` | Patch file (fixes) |
| `(GS/OS toolbox source)` | System 6 patches |

### Version

Version: $0300 (3.0)

### Change History (from source)

- 30 Mar 89: Fixed bug in Long2Dec where conversion stopped when low 3 bytes were zero (reported by Dave Tribby)

## Usage Examples

### Basic Multiplication

```asm
; Multiply two integers
        PushWord #100           ; M1
        PushWord #50            ; M2
        _Multiply
        PullLong Product        ; 5000 as long
```

### Fixed-Point Math

```asm
; Calculate 2.5 * 1.5 = 3.75
        PushLong #$00028000     ; 2.5 as Fixed
        PushLong #$00018000     ; 1.5 as Fixed
        _FixMul
        PullLong Result         ; $0003C000 = 3.75

; Calculate ratio 3/4 = 0.75
        PushWord #3             ; Numerator
        PushWord #4             ; Denominator
        _FixRatio
        PullLong Result         ; $0000C000 = 0.75
```

### Trigonometry

```asm
; Calculate sin(PI/4) = 0.707...
        PushLong #$0000C910     ; PI/4 in Fixed radians
        _FracSin
        PullLong Result         ; ~$2D413CCD = 0.707...
```

### Number Formatting

```asm
; Convert integer to decimal string
        PushWord #12345         ; Value
        PushLong #StringBuffer  ; Output buffer
        PushWord #6             ; Buffer length
        PushWord #1             ; Signed
        _Int2Dec

; Convert hex string to long
        PushLong #HexString     ; "FF00"
        PushWord #4             ; String length
        _Hex2Long
        PullLong Value          ; $0000FF00
```

## Cross-References

### Calls Made (External)

| Target | Purpose |
|--------|---------|
| Tool Locator ($01) | Tool dispatch |

### Tools That Use Integer Math

- QuickDraw ($04) - Coordinate calculations
- Font Manager ($1B) - Font scaling
- Print Manager ($13) - Page calculations
- Animation Toolset ($22) - Sprite positioning
- Applications requiring fixed-point math

### Related Tools

- SANE ($0A) - Full IEEE-754 floating-point for higher precision needs

---
*Documentation Version: 2.0*
*Last Updated: 2026-01-26*
