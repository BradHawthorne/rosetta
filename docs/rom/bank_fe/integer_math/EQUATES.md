# Integer Math Equates (Tool #11/$0B)

| Property | Value |
|----------|-------|
| Component | Integer Math Equates (Tool #11/$0B) |
| Tool Number | $0B (11) |
| Address Range | $FECA00 - $FED1FF |
| Size | 2,048 bytes |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/INTMATH/` |


Source: `GSToolbox/INTMATH/`
Version: 3.0
Tool Number: $0B (11)

## Constants

| Name | Value | Description |
|------|-------|-------------|
| IMToolNum | $0B | Tool set number (11) |
| IMVerNum | $0300 | Version 3.0 |

## Number Formats

### Fixed Point (16.16)

| Field | Bits | Description |
|-------|------|-------------|
| Integer | 16-31 | Signed integer part |
| Fraction | 0-15 | Fractional part (1/65536) |

```
Fixed Format Examples:
  $00018000 = 1.5
  $00020000 = 2.0
  $FFFF0000 = -1.0
  $00010000 = 1.0
  $00008000 = 0.5

Range: -32768.0 to 32767.99998
Precision: 1/65536 (~0.00001526)
```

### Fractional (2.30)

| Field | Bits | Description |
|-------|------|-------------|
| Integer | 30-31 | Signed integer part (-2 to 1) |
| Fraction | 0-29 | Fractional part (30 bits) |

```
Fract Format:
  Range: -2.0 to 1.99999...
  Precision: 1/2^30 (~0.000000001)
  Used for: Trigonometric results
```

## Division Algorithm Constants

| Name | Value | Description |
|------|-------|-------------|
| UDIV16_ITER | 16 | 16-bit division iterations |
| UDIV32_ITER | 32 | 32-bit division iterations |

## Trigonometric Constants

| Name | Value | Description |
|------|-------|-------------|
| PI_FIXED | $0003243F | Pi as Fixed (~3.14159) |
| PI_HALF | $00019220 | Pi/2 as Fixed |
| TWO_PI | $0006487E | 2*Pi as Fixed |

## Error Codes ($0Bxx)

| Value | Name | Description |
|-------|------|-------------|
| $0B01 | imBadInptParam | Input parameter out of range |
| $0B02 | imIllegalChar | Invalid character in string |
| $0B03 | imOverflow | Result overflow |
| $0B04 | imStrOverflow | String too short |

## String Conversion Parameters

| Parameter | Description |
|-----------|-------------|
| length | Number of digits to convert |
| signed | TRUE for signed interpretation |
| strPtr | Pointer to input or output buffer, depending on the conversion |

## Extended Format (80-bit IEEE)

```
Extended Layout:
  Bytes 0-7:  64-bit mantissa (explicit 1.)
  Bytes 8-9:  15-bit exponent + sign bit

Used by Fix2X, Frac2X, X2Fix, X2Frac
```

## References

- GSToolbox/INTMATH/
- Apple IIGS Toolbox Reference Volume 2
