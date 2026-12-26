# SANE Documentation (Tool #10/$0A)

| Property | Value |
|----------|-------|
| Component | SANE Documentation (Tool #10/$0A) |
| Tool Number | $0A (10) |
| Location | Banks $FD-$FE (Toolbox) |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/SANE/` |


Source: `GSToolbox/SANE/`
ROM Location: Banks $FD-$FE (Toolbox)
Version: 3.0
Tool Number: $0A (10)

## Overview

SANE (Standard Apple Numerics Environment) provides IEEE 754-compliant floating-point arithmetic for Apple IIGS applications. It implements the complete IEEE standard for binary floating-point arithmetic in software, offering extended precision calculations without requiring a hardware floating-point unit.

### Key Features

1. **IEEE 754 compliance** - Full standard implementation
2. **Extended precision** - 80-bit internal format
3. **Multiple formats** - Single, double, extended, comp
4. **Transcendental functions** - Via ELEMS package
5. **Exception handling** - IEEE exception model
6. **String conversion** - Decimal I/O support

## Number Formats

### Single Precision (32-bit)

```
Single Format:
  Sign:     1 bit
  Exponent: 8 bits (biased by 127)
  Mantissa: 23 bits (implied leading 1.)

Range: ~1.2e-38 to ~3.4e+38
Precision: ~7 decimal digits
```

### Double Precision (64-bit)

```
Double Format:
  Sign:     1 bit
  Exponent: 11 bits (biased by 1023)
  Mantissa: 52 bits (implied leading 1.)

Range: ~2.2e-308 to ~1.8e+308
Precision: ~15 decimal digits
```

### Extended Precision (80-bit)

```
Extended Format:
  Sign:     1 bit
  Exponent: 15 bits (biased by 16383)
  Mantissa: 64 bits (EXPLICIT leading 1.)

Range: ~3.4e-4932 to ~1.2e+4932
Precision: ~19 decimal digits

This is SANE's internal working format.
All operations use extended precision internally.
```

### Comp (64-bit Integer)

```
Comp Format:
  64-bit signed integer
  Useful for monetary calculations
  Range: approximately +/- 9.2e18
  Special: $8000000000000000 = NaN
```

## Tool Calls

### Initialization

| Call | Number | Description |
|------|--------|-------------|
| SANEBootInit | $010A | Boot initialization |
| SANEStartUp | $020A | Initialize SANE |
| SANEShutDown | $030A | Release SANE |
| SANEVersion | $040A | Returns $0300 |
| SANEStatus | $050A | Returns active status |
| SANEReset | $060A | Reset |

### Arithmetic Operations

| Call | Number | Description |
|------|--------|-------------|
| FPAdd | $090A | dst = dst + src |
| FPSub | $0A0A | dst = dst - src |
| FPMul | $0B0A | dst = dst * src |
| FPDiv | $0C0A | dst = dst / src |
| FPRem | $110A | dst = dst MOD src |
| FPSqrt | $120A | dst = sqrt(dst) |
| FPNeg | $0D0A | dst = -dst |
| FPAbs | $0E0A | dst = |dst| |

### Comparison

| Call | Number | Description |
|------|--------|-------------|
| FPCmp | $0F0A | Compare src and dst |
| FPCpX | $100A | Compare with extended |

### Format Conversion

| Call | Number | Description |
|------|--------|-------------|
| FP2X | $130A | Convert to extended |
| FX2P | $140A | Convert from extended |
| FP2C | $150A | Convert to comp |
| FC2P | $160A | Convert from comp |

### Rounding Control

| Call | Number | Description |
|------|--------|-------------|
| SetRound | $170A | Set rounding mode |
| GetRound | $180A | Get rounding mode |
| FPRound | $190A | Round to integer |

### Environment Control

| Call | Number | Description |
|------|--------|-------------|
| SetEnv | $1A0A | Set FP environment |
| GetEnv | $1B0A | Get FP environment |
| ProcEntry | $1C0A | Save environment |
| ProcExit | $1D0A | Restore environment |

### Exception Handling

| Call | Number | Description |
|------|--------|-------------|
| TestXcp | $1E0A | Test exceptions |
| SetXcp | $1F0A | Set exception flags |
| ClearXcp | $200A | Clear exceptions |
| SetHalt | $210A | Set halt mask |
| GetHalt | $220A | Get halt mask |

### Classification

| Call | Number | Description |
|------|--------|-------------|
| ClassX | $230A | Classify FP value |

### String Conversion

| Call | Number | Description |
|------|--------|-------------|
| Dec2Str | $240A | Decimal to string |
| Str2Dec | $250A | String to decimal |
| DecStr | $260A | Format number |
| CStr2Dec | $270A | C string to decimal |

### Transcendental Functions (ELEMS)

| Call | Number | Description |
|------|--------|-------------|
| FPLog2 | $280A | Binary logarithm |
| FPLn | $290A | Natural logarithm |
| FPLog | $2A0A | Common logarithm |
| FPExp2 | $2B0A | 2^x |
| FPExp | $2C0A | e^x |
| FPExp1 | $2D0A | e^x - 1 |
| FPPower | $2E0A | dst^src |
| FPSin | $2F0A | Sine |
| FPCos | $300A | Cosine |
| FPTan | $310A | Tangent |
| FPAtan | $320A | Arctangent |
| FPRandomX | $330A | Random number |

## Exception Handling

```
IEEE Exceptions:
  Bit 0: Invalid operation (0/0, sqrt(-1))
  Bit 1: Underflow (result too small)
  Bit 2: Overflow (result too large)
  Bit 3: Division by zero
  Bit 4: Inexact (result rounded)

Halts:
  Each exception can be set to halt
  Default: no halts (flags only)
```

## Classification Codes

```
ClassX Returns:
  1 = Signaling NaN
  2 = Quiet NaN
  3 = Infinite (+/-)
  4 = Zero (+/-)
  5 = Normal number
  6 = Denormalized number
```

## Usage Patterns

### Extended Arithmetic

```
; Add two extended numbers
  pea   Src|-16
  pea   Src
  pea   Dst|-16
  pea   Dst
  _FPAdd
  ; Result in Dst
```

### Exception Checking

```
; Check for overflow
  pea   $0004      ; Overflow bit
  _TestXcp
  bne   Overflow   ; Handle if set
```

## Source Files

| File | Description |
|------|-------------|
| sane.asm | Main SANE implementation |
| elems.asm | Transcendental functions |
| sane.macros | SANE assembly macros |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| Integer Math | Fixed-point alternative |
| Calculator NDA | User interface |
| Spreadsheet apps | Calculation engine |
| Scientific apps | Math library |

## References

- GSToolbox/SANE/
- Apple IIGS Toolbox Reference Volume 2
- IEEE 754-1985 Standard