# Integer Math Documentation (Tool #11/$0B)

| Property | Value |
|----------|-------|
| Component | Integer Math Documentation (Tool #11/$0B) |
| Tool Number | $0B (11) |
| Location | Bank $FE |
| Address Range | $FECA00 - $FED1FF |
| Size | 2,048 bytes |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/INTMATH/` |


> **Note:** This file contains ROM-level details. For the complete unified documentation, see [docs/api/toolbox/INTEGER_MATH.md](../../../api/toolbox/INTEGER_MATH.md).

Source: `GSToolbox/INTMATH/`
ROM Location: Banks $FD-$FE (Toolbox)
Version: 3.0
Tool Number: $0B (11)

## Overview

Integer Math provides mathematical operations for Apple IIGS applications without requiring floating-point hardware. It includes integer multiplication/division, fixed-point arithmetic, trigonometric functions, and number format conversions.

### Key Features

1. **Integer arithmetic** - 16-bit and 32-bit multiply/divide
2. **Fixed-point math** - 16.16 fixed-point operations
3. **Fractional math** - 2.30 fractional operations
4. **Trigonometry** - Sin, Cos, ATan2 functions
5. **Format conversion** - Binary/Hex/Decimal conversions

## Number Formats

### Fixed Point (16.16)

```
Fixed Format:
  High word = Integer part (signed)
  Low word  = Fractional part

Example:
  $00018000 = 1.5 (1 + 32768/65536)
  $00020000 = 2.0
  $FFFF0000 = -1.0
```

### Fractional (2.30)

```
Fract Format:
  2 bits = Integer part (-2 to 1)
  30 bits = Fractional part

Used for trigonometric results
Precision: ~0.000000001
```

## Tool Calls

Use the [Integer Math API](../../../api/toolbox/INTEGER_MATH.md#function-reference)
for selectors, argument widths and result sizes. The local
[function map](FUNCTION_MAP.md#integer-math-call-table) lists the same calls
in ROM index order, including the two spare slots.

The caller reserves the result space before pushing arguments. Load the
selector into X, then call `JSL $E10000`. For details, see
[Call conventions](FUNCTION_MAP.md#call-conventions).

## Algorithms

### Multiply Algorithm

```
16-bit Multiply:
  Uses shift-and-add
  17 iterations
  Stack result is a 32-bit product

32-bit Multiply:
  Uses shift-and-add
  33 iterations
  Stack result is a 64-bit product, low half first
```

### Division Algorithm

```
Division:
  16 or 32 iterations
  Pull the quotient first, then the remainder
  Divide by zero: carry set
```

### Trigonometric Approximation

```
Sin/Cos Polynomial:
  Chebyshev approximation
  6-term polynomial for sin
  7-term polynomial for cos
  Argument reduction to [-PI/2, PI/2]

ATan2:
  6-term polynomial
  Handles all quadrants
```

## Usage Examples

These calls use the [Integer Math macros](../../../../stdlib/toolbox/intmath.macros.asm)
in 16-bit native mode. Each destination holds four bytes.

### Fixed-Point Multiply

```asm
        _FixMul #$00018000,#$00020000,Result    ; 1.5 * 2.0 = $00030000
```

### Angle Calculation

```asm
        _FixATan2 #3,#4,Angle   ; two 32-bit coordinates, result in Fixed radians
```

## Source Files

| File | Description |
|------|-------------|
| im.asm | Complete Integer Math source |
| math.asm | Core math routines |
| math2.asm | Fixed/Frac operations |
| binhex.asm | Hex conversions |
| bindec.asm | Decimal conversions |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| QuickDraw | Graphics calculations |
| SANE | Floating-point alternative |
| Animation | Movement calculations |
| Sound Manager | Frequency calculations |

## References

- GSToolbox/INTMATH/
- Apple IIGS Toolbox Reference Volume 2
