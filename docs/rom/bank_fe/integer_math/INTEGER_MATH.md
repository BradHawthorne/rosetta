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

### Initialization

| Call | Number | Description |
|------|--------|-------------|
| IMBootInit | $010B | Boot initialization |
| IMStartUp | $020B | Start (no-op) |
| IMShutDown | $030B | Shutdown (no-op) |
| IMVersion | $040B | Returns $0300 |
| IMStatus | $050B | Returns $FFFF (always active) |
| IMReset | $050B | Reset |

### 16-bit Operations

| Call | Number | Description |
|------|--------|-------------|
| Multiply | $090B | Unsigned 16x16 -> 32 multiply |
| SDivide | $0A0B | Signed 16/16 division |
| UDivide | $0B0B | Unsigned 16/16 division |

### 32-bit Operations

| Call | Number | Description |
|------|--------|-------------|
| LongMul | $0C0B | 32x32 -> 64 multiply |
| LongDiv | $0D0B | 32/32 division |

### Fixed-Point Operations

| Call | Number | Description |
|------|--------|-------------|
| FixRatio | $0E0B | Create fixed from ratio |
| FixMul | $0F0B | Fixed multiply |
| FixDiv | $100B | Fixed divide |
| FixRound | $110B | Round fixed to integer |

### Fractional Operations

| Call | Number | Description |
|------|--------|-------------|
| FracMul | $120B | Fractional multiply |
| FracDiv | $130B | Fractional divide |
| FracSqrt | $140B | Fractional square root |

### Trigonometric Functions

| Call | Number | Description |
|------|--------|-------------|
| FracCos | $150B | Cosine (returns Fract) |
| FracSin | $160B | Sine (returns Fract) |
| FixATan2 | $170B | Arctangent (returns Fixed) |

### Type Conversions

| Call | Number | Description |
|------|--------|-------------|
| HiWord | $180B | Get high word of long |
| LoWord | $190B | Get low word of long |
| Long2Fix | $1A0B | Long to Fixed |
| Fix2Long | $1B0B | Fixed to Long (rounds) |
| Fix2Frac | $1C0B | Fixed to Fract |
| Frac2Fix | $1D0B | Fract to Fixed |

### Extended Conversions

| Call | Number | Description |
|------|--------|-------------|
| Fix2X | $1E0B | Fixed to 80-bit Extended |
| Frac2X | $1F0B | Fract to Extended |
| X2Fix | $200B | Extended to Fixed |
| X2Frac | $210B | Extended to Fract |

### String Conversions

| Call | Number | Description |
|------|--------|-------------|
| Int2Hex | $220B | 16-bit to hex string |
| Long2Hex | $230B | 32-bit to hex string |
| Hex2Int | $240B | Hex string to 16-bit |
| Hex2Long | $250B | Hex string to 32-bit |
| Int2Dec | $260B | 16-bit to decimal string |
| Long2Dec | $270B | 32-bit to decimal string |
| Dec2Int | $280B | Decimal string to 16-bit |
| Dec2Long | $290B | Decimal string to 32-bit |
| HexIt | $2A0B | Word to 4-char hex ASCII |

## Algorithms

### Multiply Algorithm

```
16-bit Multiply:
  Uses shift-and-add
  17 iterations
  Result in A:Result pair

32-bit Multiply:
  Uses shift-and-add
  33 iterations
  Result in 64-bit pair
```

### Division Algorithm

```
Division (Non-restoring):
  16 or 32 iterations
  Quotient and remainder returned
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

### Fixed-Point Multiply

```
Multiply 1.5 * 2.0:
  Push $00018000  ; 1.5
  Push $00020000  ; 2.0
  _FixMul
  ; Result = $00030000 (3.0)
```

### Angle Calculation

```
Calculate angle to (3, 4):
  Push 3  ; x
  Push 4  ; y
  _FixATan2
  ; Result = angle in radians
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