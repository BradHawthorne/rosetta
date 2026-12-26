# Integer Math Function Map (Tool #11/$0B)

| Property | Value |
|----------|-------|
| Component | Integer Math Function Map (Tool #11/$0B) |
| Tool Number | $0B (11) |
| Address Range | $FECA00 - $FED1FF |
| Size | 2,048 bytes |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/INTMATH/` |


Source: `GSToolbox/INTMATH/`
Tool Number: $0B (11)
Version: 3.0

## Integer Math Call Table

### Initialization ($01-$08)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 1 | $010B | IMBootInit | Boot-time initialization |
| 2 | $020B | IMStartUp | Application startup (no-op) |
| 3 | $030B | IMShutDown | Application shutdown (no-op) |
| 4 | $040B | IMVersion | Get version ($0300) |
| 5 | $050B | IMStatus | Check if active ($FFFF) |
| 6 | $060B | IMReset | Reset |
| 7 | $070B | (spare) | Not implemented |
| 8 | $080B | (spare) | Not implemented |

### 16-bit Operations ($09-$0B)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 9 | $090B | Multiply | Unsigned 16x16 -> 32 multiply |
| 10 | $0A0B | SDivide | Signed 16/16 division |
| 11 | $0B0B | UDivide | Unsigned 16/16 division |

### 32-bit Operations ($0C-$0D)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 12 | $0C0B | LongMul | 32x32 -> 64 multiply |
| 13 | $0D0B | LongDiv | 32/32 division |

### Fixed-Point Operations ($0E-$11)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 14 | $0E0B | FixRatio | Create Fixed from ratio |
| 15 | $0F0B | FixMul | Fixed multiply |
| 16 | $100B | FixDiv | Fixed divide |
| 17 | $110B | FixRound | Round Fixed to integer |

### Fractional Operations ($12-$14)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 18 | $120B | FracMul | Fractional multiply |
| 19 | $130B | FracDiv | Fractional divide |
| 20 | $140B | FracSqrt | Fractional square root |

### Trigonometric Functions ($15-$17)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 21 | $150B | FracCos | Cosine (returns Fract) |
| 22 | $160B | FracSin | Sine (returns Fract) |
| 23 | $170B | FixATan2 | Arctangent of y/x |

### Type Conversions ($18-$1D)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 24 | $180B | HiWord | Get high word of long |
| 25 | $190B | LoWord | Get low word of long |
| 26 | $1A0B | Long2Fix | Convert long to Fixed |
| 27 | $1B0B | Fix2Long | Convert Fixed to long |
| 28 | $1C0B | Fix2Frac | Convert Fixed to Fract |
| 29 | $1D0B | Frac2Fix | Convert Fract to Fixed |

### Extended Conversions ($1E-$21)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 30 | $1E0B | Fix2X | Fixed to Extended (80-bit) |
| 31 | $1F0B | Frac2X | Fract to Extended |
| 32 | $200B | X2Fix | Extended to Fixed |
| 33 | $210B | X2Frac | Extended to Fract |

### String Conversions ($22-$2A)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 34 | $220B | Int2Hex | 16-bit to hex string |
| 35 | $230B | Long2Hex | 32-bit to hex string |
| 36 | $240B | Hex2Int | Hex string to 16-bit |
| 37 | $250B | Hex2Long | Hex string to 32-bit |
| 38 | $260B | Int2Dec | 16-bit to decimal string |
| 39 | $270B | Long2Dec | 32-bit to decimal string |
| 40 | $280B | Dec2Int | Decimal string to 16-bit |
| 41 | $290B | Dec2Long | Decimal string to 32-bit |
| 42 | $2A0B | HexIt | Word to 4-char hex ASCII |

## Call Conventions

### Multiply

```
Input:
  Push m1 (word) - First multiplicand
  Push m2 (word) - Second multiplicand
  Push result space (4 bytes)

Output:
  Pop result (long) - 32-bit product
```

### SDivide / UDivide

```
Input:
  Push numerator (word)
  Push denominator (word)
  Push result space (4 bytes)

Output:
  Pop remainder (word)
  Pop quotient (word)
```

### LongMul

```
Input:
  Push m1 (long) - First multiplicand
  Push m2 (long) - Second multiplicand
  Push result space (8 bytes)

Output:
  Pop result (64-bit) - 64-bit product
```

### LongDiv

```
Input:
  Push numerator (long)
  Push denominator (long)
  Push result space (8 bytes)

Output:
  Pop remainder (long)
  Pop quotient (long)
```

### FixRatio

```
Input:
  Push numerator (word)
  Push denominator (word)
  Push result space (4 bytes)

Output:
  Pop result (Fixed) - num/denom as Fixed
```

### FixMul / FixDiv

```
Input:
  Push f1 (Fixed)
  Push f2 (Fixed)
  Push result space (4 bytes)

Output:
  Pop result (Fixed)
```

### FracCos / FracSin

```
Input:
  Push angle (Fixed) - Radians
  Push result space (4 bytes)

Output:
  Pop result (Fract) - Trig result
```

### FixATan2

```
Input:
  Push x (word)
  Push y (word)
  Push result space (4 bytes)

Output:
  Pop angle (Fixed) - Radians [-PI to PI]
```

### Int2Hex / Long2Hex

```
Input:
  Push value (word/long)
  Push strPtr (long) - Output buffer
  Push length (word) - Number of digits
```

### Hex2Int / Hex2Long

```
Input:
  Push strPtr (long) - Input string
  Push length (word) - String length
  Push result space (2/4 bytes)

Output:
  Pop result (word/long)
```

### Int2Dec / Long2Dec

```
Input:
  Push value (word/long)
  Push strPtr (long) - Output buffer
  Push length (word) - Field width
  Push signed (word) - TRUE for signed
```

### Dec2Int / Dec2Long

```
Input:
  Push strPtr (long) - Input string
  Push length (word) - String length
  Push signed (word) - TRUE for signed
  Push result space (2/4 bytes)

Output:
  Pop result (word/long)
```

### HexIt

```
Input:
  Push value (word)
  Push result space (4 bytes)

Output:
  Pop result (long) - 4 ASCII hex chars
```

## Notes

1. **Always active** - IMStatus returns $FFFF.

2. **No initialization needed** - StartUp/ShutDown are no-ops.

3. **Divide by zero** - Sets carry flag, returns maximum value.

4. **Fixed overflow** - Saturates to max/min values.

5. **Trig precision** - Uses Chebyshev polynomials.

6. **String buffers** - Must be pre-allocated by caller.

7. **HexIt** returns packed ASCII, not a pointer.

8. **Extended format** is 80-bit IEEE for SANE compatibility.

## References

- GSToolbox/INTMATH/
- Apple IIGS Toolbox Reference Volume 2