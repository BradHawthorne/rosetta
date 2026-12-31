# Integer Math Component Documentation

## Overview

| Property | Value |
|----------|-------|
| Component | Integer Math |
| Tool Number | $0B |
| ROM location | Bank $FE |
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

Call Integer Math through the [Tool Locator](TOOL_LOCATOR.md). Reserve
the result space first and push arguments in the order shown below.
Load X with the selector and call `JSL $E10000`. For example, `LDX #$0C0B`
selects `LongMul`. The low byte identifies the tool set (`$0B`), and the
high byte identifies the function (`$0C`).

## Function Reference

The stack signatures follow [sigdb.tsv](../../../data/sigdb.tsv) and
[sigdb_multi.tsv](../../../data/sigdb_multi.tsv). The suffix gives the size in
bytes. `W2` and `BOOL2` occupy one word, `L4` and `PTR4` occupy two, and
`REC4` and `REC8` are records of two and four words respectively. The first
word pulled goes at offset zero. `VOID` needs no result space.

### Initialization

| Function | Number | Stack signature | Description |
|----------|--------|-----------------|-------------|
| IMBootInit | $010B | `() -> VOID` | Boot-time initialization |
| IMStartUp | $020B | `() -> VOID` | Start Integer Math |
| IMShutDown | $030B | `() -> VOID` | Shut down Integer Math |
| IMVersion | $040B | `() -> W2` | Get version number |
| IMReset | $050B | `() -> VOID` | Reset Integer Math |
| IMStatus | $060B | `() -> BOOL2` | Get status (returns $FFFF if active) |

### Integer Arithmetic

| Function | Number | Stack signature | Description |
|----------|--------|-----------------|-------------|
| Multiply | $090B | `(W2, W2) -> REC4` | Multiply two unsigned 16-bit integers |
| SDivide | $0A0B | `(W2, W2) -> REC4` | Signed 16-bit divide with remainder |
| UDivide | $0B0B | `(W2, W2) -> REC4` | Unsigned 16-bit divide with remainder |
| LongMul | $0C0B | `(L4, L4) -> REC8` | Multiply two 32-bit integers |
| LongDivide | $0D0B | `(L4, L4) -> REC8` | Divide two 32-bit integers |

### Fixed-Point Arithmetic

| Function | Number | Stack signature | Description |
|----------|--------|-----------------|-------------|
| FixRatio | $0E0B | `(W2, W2) -> L4` | Create fixed from numerator/denominator |
| FixMul | $0F0B | `(L4, L4) -> L4` | Multiply two fixed-point numbers |
| FixDiv | $110B | `(REC4, REC4) -> L4` | Divide two fixed-point numbers |
| FixRound | $130B | `(L4) -> W2` | Round fixed to nearest integer |

### Fractional Arithmetic

| Function | Number | Stack signature | Description |
|----------|--------|-----------------|-------------|
| FracMul | $100B | `(L4, L4) -> L4` | Multiply two fractional numbers |
| FracDiv | $120B | `(REC4, REC4) -> L4` | Divide two fractional numbers |
| FracSqrt | $140B | `(L4) -> L4` | Square root of fractional |

### Trigonometric Functions

| Function | Number | Stack signature | Description |
|----------|--------|-----------------|-------------|
| FracCos | $150B | `(L4) -> L4` | Cosine (input: Fixed radians, output: Fract) |
| FracSin | $160B | `(L4) -> L4` | Sine (input: Fixed radians, output: Fract) |
| FixATan2 | $170B | `(REC4, REC4) -> L4` | Arctangent of y/x (returns Fixed radians) |

### Word Extraction

| Function | Number | Stack signature | Description |
|----------|--------|-----------------|-------------|
| HiWord | $180B | `(L4) -> W2` | Extract high word from long |
| LoWord | $190B | `(L4) -> W2` | Extract low word from long |

### Type Conversions

| Function | Number | Stack signature | Description |
|----------|--------|-----------------|-------------|
| Long2Fix | $1A0B | `(REC4) -> L4` | Convert long integer to fixed |
| Fix2Long | $1B0B | `(L4) -> REC4` | Convert fixed to long integer |
| Fix2Frac | $1C0B | `(L4) -> L4` | Convert fixed to fractional |
| Frac2Fix | $1D0B | `(L4) -> L4` | Convert fractional to fixed |
| Fix2X | $1E0B | `(L4, PTR4) -> VOID` | Write an 80-bit Extended value to the supplied address |
| Frac2X | $1F0B | `(L4, PTR4) -> VOID` | Write an Extended value to the supplied address |
| X2Fix | $200B | `(PTR4) -> L4` | Convert Extended to fixed |
| X2Frac | $210B | `(PTR4) -> L4` | Convert Extended to fractional |

### String Conversions

| Function | Number | Stack signature | Description |
|----------|--------|-----------------|-------------|
| Int2Hex | $220B | `(W2, PTR4, W2) -> VOID` | Integer to hexadecimal string |
| Long2Hex | $230B | `(L4, PTR4, W2) -> VOID` | Long to hexadecimal string |
| Hex2Int | $240B | `(PTR4, W2) -> W2` | Hexadecimal string to integer |
| Hex2Long | $250B | `(PTR4, W2) -> L4` | Hexadecimal string to long |
| Int2Dec | $260B | `(W2, PTR4, W2, BOOL2) -> VOID` | Integer to decimal string |
| Long2Dec | $270B | `(REC4, PTR4, W2, BOOL2) -> VOID` | Long to decimal string |
| Dec2Int | $280B | `(PTR4, W2, BOOL2) -> W2` | Decimal string to integer |
| Dec2Long | $290B | `(PTR4, W2, BOOL2) -> REC4` | Decimal string to long |
| HexIt | $2A0B | `(W2) -> L4` | Convert word to 4-byte hex ASCII |

## Function Details

### Multiply ($090B)

```
Input:  Stack - M1 (word) - first multiplicand
              - M2 (word) - second multiplicand
Output: Stack - Result (long) - 32-bit unsigned product
```

The two result words hold the low and high halves of the product, in that order.

### SDivide ($0A0B)

```
Input:  Stack - Numerator (word) - signed
              - Denominator (word) - signed
Output: Stack - Quotient (word) - signed
              - Remainder (word) - same sign as numerator
        Accumulator - Error code
```

Signed division. Remainder has the same sign as the numerator.

### UDivide ($0B0B)

```
Input:  Stack - Numerator (word) - unsigned
              - Denominator (word) - unsigned
Output: Stack - Quotient (word)
              - Remainder (word)
        Accumulator - Error code
```

Unsigned division with remainder.

### LongMul ($0C0B)

```
Input:  Stack - M1 (long) - first multiplicand
              - M2 (long) - second multiplicand
Output: Stack - Result (8 bytes) - 64-bit product
        Accumulator - Error code
```

Reserve four words for the product. The low 32 bits start at offset 0 and the high 32 bits at offset 4.

### LongDivide ($0D0B)

```
Input:  Stack - Numerator (long)
              - Denominator (long)
Output: Stack - Quotient (long)
              - Remainder (long)
        Accumulator - Error code
```

Reserve four words. The 32-bit quotient starts at offset 0 and the 32-bit remainder at offset 4.

### FixRatio ($0E0B)

```
Input:  Stack - Numerator (word)
              - Denominator (word)
Output: Stack - Result (Fixed)
        Accumulator - Error code
```

Creates a fixed-point number from a ratio: `Result = Numerator / Denominator`

The high word is `Numerator DIV Denominator`, the low word is the fractional remainder.

### FixMul ($0F0B)

```
Input:  Stack - X (Fixed) - multiplicand
              - Y (Fixed) - multiplier
Output: Stack - Result (Fixed) - product
        Accumulator - Error code
```

Multiplies two fixed-point numbers: `Result = X * Y`

### FixDiv ($110B)

```
Input:  Stack - X (Fixed) - dividend
              - Y (Fixed) - divisor
Output: Stack - Result (Fixed) - quotient
        Accumulator - Error code
```

Divides two fixed-point numbers: `Result = X / Y`

### FracMul ($100B) / FracDiv ($120B)

Same calling convention as FixMul/FixDiv but uses Fract format (2.30).

### FixRound ($130B)

```
Input:  Stack - F (Fixed) - value to round
Output: Stack - Result (word) - rounded integer
        Accumulator - Error code
```

Rounds a fixed-point number to the nearest integer.

### FracSqrt ($140B)

```
Input:  Stack - X (Fract) - value (treated as unsigned)
Output: Stack - Result (Fract) - square root
        Accumulator - Error code
```

Computes square root. The leading two bits are treated as integer (unsigned interpretation).

### FracCos ($150B) / FracSin ($160B)

```
Input:  Stack - X (Fixed) - angle in radians
Output: Stack - Result (Fract) - cosine or sine value
        Accumulator - Error code
```

Computes trigonometric functions. Input is a fixed-point angle in radians.

### FixATan2 ($170B)

```
Input:  Stack - X (4 bytes) - x coordinate
              - Y (4 bytes) - y coordinate
Output: Stack - Result (Fixed) - angle in radians [-PI to +PI]
        Accumulator - Error code
```

Computes the arctangent of y/x, handling all quadrants correctly.

### Int2Hex ($220B)

```
Input:  Stack - Value (word) - integer to convert
              - StrPtr (long) - pointer to output string
              - Length (word) - maximum string length
Output: String filled with hex representation
        Accumulator - Error code
```

Converts integer to hexadecimal string (e.g., $1234 -> "1234").

### Int2Dec ($260B)

```
Input:  Stack - Value (word) - integer to convert
              - StrPtr (long) - pointer to output string
              - Length (word) - maximum string length
              - Signed (word) - non-zero if signed conversion
Output: String filled with decimal representation
        Accumulator - Error code
```

Converts integer to decimal string. String is right-justified with leading spaces.

### Dec2Int ($280B)

```
Input:  Stack - StrPtr (long) - pointer to input string
              - Length (word) - string length
              - Signed (word) - non-zero if signed conversion
Output: Stack - Result (word) - converted value
        Accumulator - Error code
```

Parses a decimal string into an integer. Handles leading spaces, optional sign.

### HexIt ($2A0B)

```
Input:  Stack - Value (word) - value to convert
Output: Stack - Result (long) - 4 ASCII hex characters
        Accumulator - Error code
```

Returns 4 bytes representing the hex ASCII of the input word.

For example, $1234 produces the four ASCII characters `1234`.

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $0000 | noError | No error |
| $0B01 | imBadInptParam | Input parameter out of range |
| $0B02 | imIllegalChar | Invalid character in string |
| $0B03 | imOverflow | Result overflow |
| $0B04 | imStrOverflow | String too short for result |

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

These examples use the [Integer Math macros](../../../stdlib/toolbox/intmath.macros.asm)
in 16-bit native mode. Include `stdlib/toolbox/intmath.macros.asm` once.
The macros reserve result space and push the arguments. For a call with
a result, the optional final operand stores it in memory. Omit that operand
to leave the result on the stack.

### Basic Multiplication

```asm
        _Multiply #100,#50,Product      ; 5000 in four bytes
        _LongMul #100000,#50000,Wide    ; 5000000000 in eight bytes
```

### Fixed-Point Math

```asm
        _FixMul #$00028000,#$00018000,Result    ; 2.5 * 1.5 = $0003C000
        _FixRatio #3,#4,Result                  ; 3/4 = $0000C000
```

### Trigonometry

```asm
        _FracSin #$0000C910,Result      ; sin(pi/4) is about 0.707 in 2.30
```

### Number Formatting

```asm
        _Int2Dec #12345,#StringBuffer,#6,#1    ; six-byte output buffer
        _Hex2Long #HexString,#4,Value          ; "FF00" gives $0000FF00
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
- Applications requiring fixed-point math

### Related Tools

- SANE ($0A) - Full IEEE-754 floating-point for higher precision needs

---
*Documentation Version: 2.0*
*Last Updated: 2026-12-31*
