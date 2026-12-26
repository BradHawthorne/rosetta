# SANE Equates (Tool #10/$0A)

| Property | Value |
|----------|-------|
| Component | SANE Equates (Tool #10/$0A) |
| Tool Number | $0A (10) |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/SANE/` |


Source: `GSToolbox/SANE/`
Version: 3.0
Tool Number: $0A (10)

## Constants

| Name | Value | Description |
|------|-------|-------------|
| SANEToolNum | $0A | Tool set number (10) |
| SaneVersionNumber | $0300 | Version 3.0 |

## Number Formats

### Single Precision (32-bit)

| Field | Bits | Description |
|-------|------|-------------|
| Sign | 31 | Sign bit |
| Exponent | 23-30 | 8-bit exponent (bias 127) |
| Mantissa | 0-22 | 23-bit mantissa (implied 1.) |

```
Single Range: ~1.2e-38 to ~3.4e+38
Precision: ~7 decimal digits
```

### Double Precision (64-bit)

| Field | Bits | Description |
|-------|------|-------------|
| Sign | 63 | Sign bit |
| Exponent | 52-62 | 11-bit exponent (bias 1023) |
| Mantissa | 0-51 | 52-bit mantissa (implied 1.) |

```
Double Range: ~2.2e-308 to ~1.8e+308
Precision: ~15 decimal digits
```

### Extended Precision (80-bit)

| Field | Bits | Description |
|-------|------|-------------|
| Sign | 79 | Sign bit |
| Exponent | 64-78 | 15-bit exponent (bias 16383) |
| Mantissa | 0-63 | 64-bit mantissa (explicit 1.) |

```
Extended Range: ~3.4e-4932 to ~1.2e+4932
Precision: ~19 decimal digits
Internal working format
```

### Comp (64-bit Integer)

```
Comp Format:
  64-bit signed integer
  Range: -2^63+1 to 2^63-1
  Special: $8000000000000000 = NaN
```

## FP Environment Word

| Bits | Name | Description |
|------|------|-------------|
| 0-4 | Exceptions | Exception flags |
| 5-9 | Halts | Halt enable flags |
| 10-11 | Rounding | Rounding mode |
| 12-14 | Precision | Precision control |
| 15 | Reserved | Reserved |

## Exception Bits

| Bit | Value | Name | Description |
|-----|-------|------|-------------|
| 0 | $01 | Invalid | Invalid operation |
| 1 | $02 | Underflow | Result underflow |
| 2 | $04 | Overflow | Result overflow |
| 3 | $08 | DivByZero | Division by zero |
| 4 | $10 | Inexact | Inexact result |

## Rounding Modes

| Value | Name | Description |
|-------|------|-------------|
| 0 | ToNearest | Round to nearest (default) |
| 1 | TowardZero | Round toward zero |
| 2 | TowardPlusInf | Round toward +infinity |
| 3 | TowardMinusInf | Round toward -infinity |

## Classification Codes

| Value | Name | Description |
|-------|------|-------------|
| 1 | SignalingNaN | Signaling NaN |
| 2 | QuietNaN | Quiet NaN |
| 3 | Infinite | Infinity |
| 4 | Zero | Zero |
| 5 | Normal | Normal number |
| 6 | Denormal | Denormalized number |

## Comparison Results

| Value | Name | Description |
|-------|------|-------------|
| 0 | Equal | src == dst |
| 1 | LessThan | src < dst |
| 2 | GreaterThan | src > dst |
| 3 | Unordered | NaN involved |

## Decimal Record

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | sgn | 1 | Sign (0=+, 1=-) |
| $01 | exp | 2 | Decimal exponent |
| $03 | sig | var | Significand string |

## Format Codes

| Value | Name | Description |
|-------|------|-------------|
| 0 | fSingle | Single precision |
| 1 | fDouble | Double precision |
| 2 | fComp | Comp integer |
| 3 | fExtended | Extended precision |

## Special Values

| Name | Description |
|------|-------------|
| +Infinity | $7FFF8000...0 (Extended) |
| -Infinity | $FFFF8000...0 (Extended) |
| Quiet NaN | $7FFF C000...0 (Extended) |
| Signal NaN | $7FFF 8000...1 (Extended) |
| +0 | $0000 0000...0 (Extended) |
| -0 | $8000 0000...0 (Extended) |

## Error Codes ($0Axx)

| Value | Name | Description |
|-------|------|-------------|
| $0A01 | saneNotStarted | SANE not initialized |
| $0A02 | saneAlreadyStarted | Already started |

## References

- GSToolbox/SANE/
- Apple IIGS Toolbox Reference Volume 2
- IEEE 754-1985 Standard