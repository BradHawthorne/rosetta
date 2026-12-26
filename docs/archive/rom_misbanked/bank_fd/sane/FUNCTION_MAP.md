# SANE Function Map (Tool #10/$0A)

| Property | Value |
|----------|-------|
| Component | SANE Function Map (Tool #10/$0A) |
| Tool Number | $0A (10) |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/SANE/` |


Source: `GSToolbox/SANE/`
Tool Number: $0A (10)
Version: 3.0

## SANE Call Table

### Initialization ($01-$08)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 1 | $010A | SANEBootInit | Boot-time initialization |
| 2 | $020A | SANEStartUp | Initialize SANE |
| 3 | $030A | SANEShutDown | Release SANE |
| 4 | $040A | SANEVersion | Get version ($0300) |
| 5 | $050A | SANEStatus | Check if active |
| 6 | $060A | SANEReset | Reset |
| 7 | $070A | (spare) | Not implemented |
| 8 | $080A | (spare) | Not implemented |

### Arithmetic Operations ($09-$12)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 9 | $090A | FPAdd | dst = dst + src |
| 10 | $0A0A | FPSub | dst = dst - src |
| 11 | $0B0A | FPMul | dst = dst * src |
| 12 | $0C0A | FPDiv | dst = dst / src |
| 13 | $0D0A | FPNeg | dst = -dst |
| 14 | $0E0A | FPAbs | dst = abs(dst) |
| 15 | $0F0A | FPCmp | Compare src and dst |
| 16 | $100A | FPCpX | Compare extended |
| 17 | $110A | FPRem | dst = dst MOD src |
| 18 | $120A | FPSqrt | dst = sqrt(dst) |

### Format Conversion ($13-$16)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 19 | $130A | FP2X | Convert to extended |
| 20 | $140A | FX2P | Convert from extended |
| 21 | $150A | FP2C | Convert to comp |
| 22 | $160A | FC2P | Convert from comp |

### Rounding ($17-$19)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 23 | $170A | SetRound | Set rounding mode |
| 24 | $180A | GetRound | Get rounding mode |
| 25 | $190A | FPRound | Round to integer |

### Environment Control ($1A-$1D)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 26 | $1A0A | SetEnv | Set FP environment |
| 27 | $1B0A | GetEnv | Get FP environment |
| 28 | $1C0A | ProcEntry | Save environment |
| 29 | $1D0A | ProcExit | Restore environment |

### Exception Handling ($1E-$22)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 30 | $1E0A | TestXcp | Test exception flags |
| 31 | $1F0A | SetXcp | Set exception flags |
| 32 | $200A | ClearXcp | Clear exception flags |
| 33 | $210A | SetHalt | Set halt mask |
| 34 | $220A | GetHalt | Get halt mask |

### Classification ($23)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 35 | $230A | ClassX | Classify FP value |

### String Conversion ($24-$27)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 36 | $240A | Dec2Str | Decimal record to string |
| 37 | $250A | Str2Dec | String to decimal record |
| 38 | $260A | DecStr | Format number as string |
| 39 | $270A | CStr2Dec | C string to decimal |

### Transcendental Functions ($28-$33)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 40 | $280A | FPLog2 | Binary logarithm |
| 41 | $290A | FPLn | Natural logarithm |
| 42 | $2A0A | FPLog | Common (base 10) logarithm |
| 43 | $2B0A | FPExp2 | 2^x |
| 44 | $2C0A | FPExp | e^x |
| 45 | $2D0A | FPExp1 | e^x - 1 |
| 46 | $2E0A | FPPower | dst^src |
| 47 | $2F0A | FPSin | Sine |
| 48 | $300A | FPCos | Cosine |
| 49 | $310A | FPTan | Tangent |
| 50 | $320A | FPAtan | Arctangent |
| 51 | $330A | FPRandomX | Random number |

## Call Conventions

### FPAdd / FPSub / FPMul / FPDiv

```
Input:
  Push srcPtr (long) - Pointer to source operand
  Push dstPtr (long) - Pointer to destination operand

Output:
  Result stored at dstPtr
```

### FPNeg / FPAbs / FPSqrt

```
Input:
  Push dstPtr (long) - Pointer to operand

Output:
  Result stored at dstPtr
```

### FPCmp

```
Input:
  Push result space (2 bytes)
  Push srcPtr (long) - First operand
  Push dstPtr (long) - Second operand

Output:
  Pop relation (word):
    0 = Equal
    1 = Less than (src < dst)
    2 = Greater than (src > dst)
    3 = Unordered (NaN)
```

### FP2X / FX2P

```
Input:
  Push srcPtr (long) - Source operand
  Push dstPtr (long) - Destination buffer

Output:
  Converted value at dstPtr
```

### SetRound / GetRound

```
SetRound Input:
  Push mode (word) - Rounding mode (0-3)

GetRound Output:
  Push result space (2 bytes)
  Pop mode (word) - Current mode
```

### SetEnv / GetEnv

```
SetEnv Input:
  Push env (word) - Environment word

GetEnv Output:
  Push result space (2 bytes)
  Pop env (word) - Current environment
```

### ProcEntry / ProcExit

```
ProcEntry Input:
  Push envPtr (long) - Buffer to save environment

ProcExit Input:
  Push envPtr (long) - Saved environment to restore
```

### TestXcp / SetXcp / ClearXcp

```
Input:
  Push exceptions (word) - Exception mask

TestXcp Output:
  C flag set if any specified exception is set
```

### ClassX

```
Input:
  Push result space (2 bytes)
  Push srcPtr (long) - Operand to classify

Output:
  Pop class (word):
    1 = Signaling NaN
    2 = Quiet NaN
    3 = Infinite
    4 = Zero
    5 = Normal
    6 = Denormal
```

### Dec2Str / Str2Dec

```
Dec2Str Input:
  Push decRecPtr (long) - Decimal record
  Push strPtr (long) - Output string buffer

Str2Dec Input:
  Push strPtr (long) - Input string
  Push decRecPtr (long) - Output decimal record
```

### Transcendental Functions

```
Input:
  Push dstPtr (long) - Operand pointer

Output:
  Result stored at dstPtr

FPPower special:
  Push srcPtr (long) - Exponent
  Push dstPtr (long) - Base (modified to result)
```

### FPRandomX

```
Input:
  Push dstPtr (long) - Destination for result

Output:
  Random extended value (0 < result < 1)
```

## Notes

1. **Extended format** is the internal working format.

2. **All operands** are passed as pointers, not values.

3. **Results overwrite** the destination operand.

4. **Exception flags** accumulate until cleared.

5. **ProcEntry/ProcExit** for safe environment saving.

6. **ELEMS functions** require extended format operands.

7. **NaN propagates** through all operations.

8. **Denormals supported** for gradual underflow.

## References

- GSToolbox/SANE/
- Apple IIGS Toolbox Reference Volume 2
- IEEE 754-1985 Standard