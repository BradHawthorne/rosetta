# SANE Function Address Map

| Property | Value |
|----------|-------|
| Component | SANE Function Address Map |
| Tool Number | $0A |
| Address Range | $FC2000 - $FC4FFF |
| Size | 12,288 bytes |


ROM: Apple IIGS ROM
Tool Number: $0A

## Dispatch Entry

| Address | Label | Description |
|---------|-------|-------------|
| $E10A00 | SANE_DISPATCH | SANE toolbox dispatch |

## Boot/Startup Functions ($FC4000-$FC43FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC4000 | SANEBootInit | $010A | Cold boot initialization |
| $FC4020 | InitEnvironment | - | Initialize default environment |
| $FC4060 | SANEStartUp | $020A | Initialize for application |
| $FC40A0 | AllocWorkspace | - | Allocate 80-bit workspace |
| $FC40E0 | SANEShutDown | $030A | Release resources |
| $FC4120 | SANEVersion | $040A | Return version |
| $FC4140 | SANEReset | $050A | Reset SANE |
| $FC4180 | SANEStatus | $060A | Return status |

## Basic Arithmetic ($FC4400-$FC4FFF)

### Single Precision

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC4400 | FADDS | $0A0A | Add singles |
| $FC4440 | FSUBS | $0B0A | Subtract singles |
| $FC4480 | FMULS | $0C0A | Multiply singles |
| $FC44C0 | FDIVS | $0D0A | Divide singles |
| $FC4500 | FNEGS | $0E0A | Negate single |
| $FC4540 | FABSS | $0F0A | Absolute value |
| $FC4580 | FCMPS | $100A | Compare singles |

### Double Precision

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC4600 | FADDD | $110A | Add doubles |
| $FC4640 | FSUBD | $120A | Subtract doubles |
| $FC4680 | FMULD | $130A | Multiply doubles |
| $FC46C0 | FDIVD | $140A | Divide doubles |
| $FC4700 | FNEGD | $150A | Negate double |
| $FC4740 | FABSD | $160A | Absolute value |
| $FC4780 | FCMPD | $170A | Compare doubles |

### Extended Precision

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC4800 | FADDX | $180A | Add extended |
| $FC4880 | FSUBX | $190A | Subtract extended |
| $FC4900 | FMULX | $1A0A | Multiply extended |
| $FC4980 | FDIVX | $1B0A | Divide extended |
| $FC4A00 | FNEGX | $1C0A | Negate extended |
| $FC4A40 | FABSX | $1D0A | Absolute value |
| $FC4A80 | FCMPX | $1E0A | Compare extended |

## Core Arithmetic Implementation ($FC5000-$FC53FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC5000 | AddCore | - | 80-bit addition core |
| $FC5080 | SubCore | - | 80-bit subtraction core |
| $FC5100 | MulCore | - | 80-bit multiplication core |
| $FC5200 | DivCore | - | 80-bit division core |
| $FC5300 | RoundResult | - | Round to target precision |
| $FC5380 | CheckSpecial | - | Handle NaN, Inf, Zero |

## Transcendental Functions ($FC5400-$FC57FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC5400 | FSINX | $200A | Sine |
| $FC5440 | FCOSX | $210A | Cosine |
| $FC5480 | FTANX | $220A | Tangent |
| $FC54C0 | FATNX | $230A | Arctangent |
| $FC5500 | SinCosCore | - | Shared sin/cos polynomial |
| $FC5580 | FLOGX | $240A | Natural logarithm |
| $FC55C0 | FLOG2X | $250A | Base-2 logarithm |
| $FC5600 | FLN1X | $260A | ln(1+x) accurate for small x |
| $FC5640 | LogCore | - | Logarithm polynomial core |
| $FC5680 | FEXPX | $280A | e^x |
| $FC56C0 | FEXP2X | $290A | 2^x |
| $FC5700 | FEXP1X | $2A0A | e^x - 1 accurate for small x |
| $FC5740 | ExpCore | - | Exponential polynomial core |
| $FC5780 | FSQRTX | $2E0A | Square root |
| $FC57C0 | SqrtCore | - | Newton-Raphson iteration |

## Conversion Functions ($FC5800-$FC5BFF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC5800 | FL2X | $300A | Long integer to extended |
| $FC5840 | FX2L | $310A | Extended to long integer |
| $FC5880 | FI2X | $320A | Integer to extended |
| $FC58C0 | FX2I | $330A | Extended to integer |
| $FC5900 | FS2X | $340A | Single to extended |
| $FC5940 | FX2S | $350A | Extended to single |
| $FC5980 | FD2X | $360A | Double to extended |
| $FC59C0 | FX2D | $370A | Extended to double |
| $FC5A00 | FC2X | $380A | Comp to extended |
| $FC5A40 | FX2C | $390A | Extended to comp |

## String Conversion ($FC5C00-$FC5FFF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC5C00 | FP2X | $3A0A | Pascal string to extended |
| $FC5C80 | ParseDecimal | - | Parse decimal string |
| $FC5D00 | FX2P | $3B0A | Extended to Pascal string |
| $FC5D80 | FormatDecimal | - | Format decimal output |
| $FC5E00 | FDEC2X | $3C0A | Decimal record to extended |
| $FC5E40 | FX2DEC | $3D0A | Extended to decimal record |
| $FC5E80 | DecimalMul10 | - | Multiply by 10 |
| $FC5EC0 | DecimalDiv10 | - | Divide by 10 |

## Environment Control ($FC5F00-$FC5FFF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC5F00 | FGETENV | $400A | Get environment word |
| $FC5F20 | FSETENV | $410A | Set environment word |
| $FC5F40 | FTESTXCP | $420A | Test exception flags |
| $FC5F60 | FSETXCP | $430A | Set exception flags |
| $FC5F80 | FPROCENTRY | $440A | Save environment on entry |
| $FC5FA0 | FPROCEXIT | $450A | Restore/merge on exit |
| $FC5FC0 | RaiseException | - | Raise exception if enabled |
| $FC5FE0 | SavedEnvironment | - | Environment save area |

## Internal Helper Functions

### Normalization and Rounding

```asm
; RoundResult: Round 80-bit result to target precision
; Input: Extended result in workspace
;        Y = target precision (4=single, 8=double, 10=extended)
; Output: Result rounded, exceptions set
RoundResult     PROC
                ; Get rounding mode from environment
                LDA Environment
                AND #$0003
                ASL A
                TAX
                JMP (RoundingTable,X)
RoundingTable   DW RoundNearest
                DW RoundUp
                DW RoundDown
                DW RoundZero
                ENDP
```

### Special Value Handling

```asm
; CheckSpecial: Handle NaN, Infinity, Zero
; Input: Extended operand(s) in workspace
; Output: C set if special case handled
CheckSpecial    PROC
                ; Check for NaN (exponent=7FFF, mantissa≠0)
                LDA ExpA
                CMP #$7FFF
                BNE @notNaN
                LDA MantA
                ORA MantA+2
                ORA MantA+4
                ORA MantA+6
                BEQ @infinity
                ; NaN: propagate
                SEC
                RTS
@infinity       ; ...
                ENDP
```

## Calling Convention

Standard toolbox calling convention with operand pointers:

**Example - Double Addition:**
```asm
        PushLong #OperandA      ; First operand pointer
        PushLong #OperandB      ; Second operand pointer
        PushLong #Result        ; Result pointer
        LDX #$110A              ; _FADDD
        JSL $E10000
        BCS @Error
```

**Example - Extended Square Root:**
```asm
        PushLong #Value         ; Value to sqrt
        PushLong #Result        ; Result location
        LDX #$2E0A              ; _FSQRTX
        JSL $E10000
```

**Example - Environment Control:**
```asm
        PushWord #0             ; Space for result
        LDX #$400A              ; _FGETENV
        JSL $E10000
        PullWord SavedEnv       ; Save environment

        ; ... do calculations ...

        PushWord SavedEnv       ; Restore environment
        LDX #$410A              ; _FSETENV
        JSL $E10000
```
