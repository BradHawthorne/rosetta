# Applesoft BASIC Function Map

| Property | Value |
|----------|-------|
| Component | Applesoft BASIC Function Map |
| ROM Versions | Cortland (Apple IIGS) |
| Source Files | `GSFirmware/Applesoft/APPLESOFT.aii` |
| Address Range | $FFD000 - $FFFFFF |
| Size | 12,288 bytes |


Source: `GSFirmware/Applesoft/APPLESOFT.aii`
ROM Base Address: $FFD000
Version: Cortland (Apple IIGS)

## Primary Entry Points

| Address | Label | Description |
|---------|-------|-------------|
| $FFD000 | BASIC_ENTRY | Cold start entry point |
| $FFD003 | BASIC_WARM | Warm start (preserves program) |
| $FFEF99 | INIT | Initialize Applesoft |

## Dispatch Tables ($FFD000-$FFD2FF)

### Statement Dispatch (STMDSP)

| Address | Label | Description |
|---------|-------|-------------|
| $FFD000 | STMDSP | Statement dispatch table start |
| +$00 | END_ENTRY | END statement vector |
| +$02 | FOR_ENTRY | FOR statement vector |
| +$04 | NEXT_ENTRY | NEXT statement vector |
| +$06 | DATA_ENTRY | DATA statement vector |
| +$08 | INPUT_ENTRY | INPUT statement vector |
| +$0A | DEL_ENTRY | DEL statement vector |
| ... | ... | ... |

### Function Dispatch (FUNDSP)

| Address | Label | Description |
|---------|-------|-------------|
| $FFD080 | FUNDSP | Function dispatch table start |
| +$00 | SGN_ENTRY | SGN function vector |
| +$02 | INT_ENTRY | INT function vector |
| +$04 | ABS_ENTRY | ABS function vector |
| ... | ... | ... |

### Reserved Word Table

| Address | Label | Description |
|---------|-------|-------------|
| $FFD100 | RESLST | Reserved word text table |
| $FFD200 | ERRMSG | Error message strings |

## Core Routines ($FFD300-$FFD6FF)

### Storage Management

| Address | Label | Description |
|---------|-------|-------------|
| $FFD300 | REASON | Check memory availability |
| $FFD330 | MEMERR | Out of memory error |
| $FFD340 | CLEARC | Clear variables |
| $FFD380 | GARBAG | Garbage collection |
| $FFD400 | FNDFOR | Find FOR on stack |

### Error Handling

| Address | Label | Description |
|---------|-------|-------------|
| $FFD450 | ERROR | Main error handler |
| $FFD480 | ERRFIN | Error finish (print message) |
| $FFD4A0 | ERRTO | Jump via error handler |
| $FFD4C0 | EREXIT | Error exit to READY |

### Ready Loop

| Address | Label | Description |
|---------|-------|-------------|
| $FFD500 | READY | Main command prompt loop |
| $FFD520 | MAIN | Main input handler |
| $FFD550 | GETLN | Get input line to BUF |
| $FFD580 | LINGET | Parse line number |

### Tokenizer

| Address | Label | Description |
|---------|-------|-------------|
| $FFD5A2 | CRUNCH | Tokenize input line |
| $FFD600 | FINDLN | Find line in program |
| $FFD640 | NEWSTT | New statement fetcher |
| $FFD680 | EXECUTE | Execute tokenized code |

## Statement Handlers ($FFD700-$FFDCFF)

### LIST Command

| Address | Label | Description |
|---------|-------|-------------|
| $FFD700 | LIST | LIST statement entry |
| $FFD730 | QOUT | Output quoted string |
| $FFD760 | DETOKEN | Detokenize line |

### FOR/NEXT

| Address | Label | Description |
|---------|-------|-------------|
| $FFD800 | FOR | FOR statement |
| $FFD850 | NEXT | NEXT statement |
| $FFD8A0 | CHKFOR | Check FOR stack frame |

### Program Flow

| Address | Label | Description |
|---------|-------|-------------|
| $FFD900 | GOTO | GOTO statement |
| $FFD930 | GOSUB | GOSUB statement |
| $FFD960 | RETURN | RETURN statement |
| $FFD990 | STOP | STOP statement |
| $FFD9B0 | END | END statement |
| $FFD9D0 | CONT | CONT statement |
| $FFD9F0 | RUN | RUN statement |

### Conditional

| Address | Label | Description |
|---------|-------|-------------|
| $FFDA00 | IF | IF statement |
| $FFDA40 | THEN | THEN handler |
| $FFDA80 | ON | ON statement |

### Data Handling

| Address | Label | Description |
|---------|-------|-------------|
| $FFDB00 | LET | LET (assignment) |
| $FFDB60 | PRINT | PRINT statement |
| $FFDBA0 | TAB | TAB function |
| $FFDBD0 | SPC | SPC function |
| $FFDC00 | INPUT | INPUT statement |
| $FFDC60 | READ | READ statement |
| $FFDCA0 | DATA | DATA statement skip |
| $FFDCE0 | RESTORE | RESTORE statement |

## Formula Evaluator ($FFE200-$FFE7FF)

### Expression Parsing

| Address | Label | Description |
|---------|-------|-------------|
| $FFD7D2 | FRMEVL | Evaluate formula |
| $FFD7EB | FRMNUM | Evaluate numeric expression |
| $FFE200 | EVAL | Main evaluation loop |
| $FFE250 | OPER | Operator handler |
| $FFE300 | APPLY | Apply operator |
| $FFE350 | OROP | OR operator |
| $FFE380 | ANDOP | AND operator |
| $FFE3B0 | RELOP | Relational operators |
| $FFE400 | ADDOP | Addition |
| $FFE430 | SUBOP | Subtraction |
| $FFE460 | MULOP | Multiplication |
| $FFE490 | DIVOP | Division |
| $FFE4C0 | PWROP | Power (^) |
| $FFE4F0 | NEGOP | Negation |
| $FFE520 | NOT | NOT operator |

### Variable Handling

| Address | Label | Description |
|---------|-------|-------------|
| $FFD90A | PTRGET | Get variable pointer |
| $FFE600 | PTRGT1 | Variable lookup |
| $FFE650 | QNVRAM | Check for array |
| $FFE6A0 | INDSRC | Array index |
| $FFE700 | GETADR | Get array address |
| $FFE750 | FAC2Y | FAC to Y register |

### DIM and Arrays

| Address | Label | Description |
|---------|-------|-------------|
| $FFE780 | DIM | DIM statement |
| $FFE7C0 | DIMARY | Dimension array |
| $FFE800 | ARYSRC | Search for array |
| $FFE860 | NOTFND | Array not found (create) |
| $FFE8C0 | ARYGET | Get array element |

## Floating-Point Library ($FFE900-$FFF3FF)

### Basic Operations

| Address | Label | Description |
|---------|-------|-------------|
| $FFE900 | FADD | FAC = FAC + ARG |
| $FFE940 | FADDH | Add with normalize |
| $FFE980 | NORMALIZE | Normalize FAC |
| $FFE9B0 | FSUB | FAC = FAC - ARG |
| $FFE9E0 | FMULT | FAC = FAC * ARG |
| $FFEA30 | FMULTH | Multiply helper |
| $FFEA80 | FDIV | FAC = FAC / ARG |
| $FFEAC0 | FDIVH | Divide helper |

### Input/Output

| Address | Label | Description |
|---------|-------|-------------|
| $FFE9E7 | FIN | String to FAC |
| $FFEB00 | FINH | FIN helper |
| $FFEB50 | FINDIG | Process digit |
| $FFEC00 | FOUT | FAC to string |
| $FFED00 | FOUTH | FOUT helper |
| $FFED36 | FOUT | FAC to FBUFFR |
| $FFED80 | FORONE | Output one digit |

### Movement

| Address | Label | Description |
|---------|-------|-------------|
| $FFEE00 | MOVFM | Memory to FAC |
| $FFEE20 | MOVMF | FAC to memory |
| $FFEE40 | MOVAF | ARG to FAC |
| $FFEE60 | MOVFA | FAC to ARG |
| $FFEE80 | ROUND | Round FAC |
| $FFEEA0 | SIGN | Get sign of FAC |
| $FFEEC0 | SGN | SGN function |
| $FFEEE0 | FLOAT | Integer to FAC |
| $FFEF00 | FIX | FAC to integer |
| $FFEF20 | NEGFAC | Negate FAC |

### Comparison

| Address | Label | Description |
|---------|-------|-------------|
| $FFEF40 | FCOMP | Compare FAC to ARG |
| $FFEF60 | FCOMPN | Compare FAC to memory |

### Math Functions

| Address | Label | Description |
|---------|-------|-------------|
| $FFEF80 | INT | INT function |
| $FFEFC0 | ABS | ABS function |
| $FFEFE0 | NEGFAC | Negate FAC |

### Logarithm and Exponent

| Address | Label | Description |
|---------|-------|-------------|
| $FFF000 | LOG | Natural logarithm |
| $FFF060 | LOG2 | Log base 2 |
| $FFF0A0 | EXP | Exponential (e^x) |
| $FFF100 | EXPCON | EXP constants |

### Power and Square Root

| Address | Label | Description |
|---------|-------|-------------|
| $FFF140 | SQR | Square root |
| $FFF180 | POWER | Power (x^y) |
| $FFF1C0 | POWERH | Power helper |

### Random Number

| Address | Label | Description |
|---------|-------|-------------|
| $FFF200 | RND | Random number |
| $FFF240 | RNDCON | RND seed |

### Trigonometry

| Address | Label | Description |
|---------|-------|-------------|
| $FFF280 | SIN | Sine |
| $FFF2C0 | COS | Cosine |
| $FFF300 | TAN | Tangent |
| $FFF340 | ATN | Arctangent |
| $FFF3A0 | SINCON | Trig constants |

### Polynomial Evaluation

| Address | Label | Description |
|---------|-------|-------------|
| $FFF3C0 | POLY | Evaluate polynomial |
| $FFF3F0 | POLYH | Polynomial helper |

## String Functions ($FFF400-$FFF5FF)

| Address | Label | Description |
|---------|-------|-------------|
| $FFF400 | LEN | LEN function |
| $FFF420 | LEFT | LEFT$ function |
| $FFF460 | RIGHT | RIGHT$ function |
| $FFF4A0 | MID | MID$ function |
| $FFF4E0 | STRCAT | String concatenation |
| $FFF520 | STR | STR$ function |
| $FFF560 | VAL | VAL function |
| $FFF5A0 | CHR | CHR$ function |
| $FFF5C0 | ASC | ASC function |
| $FFF5E0 | STROUT | Output string |

## Extensions and System ($FFF600-$FFF6FF)

### Memory Access

| Address | Label | Description |
|---------|-------|-------------|
| $FFF600 | PEEK | PEEK function |
| $FFF620 | POKE | POKE statement |
| $FFF640 | WAIT | WAIT statement |
| $FFF660 | CALL | CALL statement |
| $FFF680 | USR | USR function |

### I/O

| Address | Label | Description |
|---------|-------|-------------|
| $FFF6A0 | PR | PR# statement |
| $FFF6C0 | IN | IN# statement |
| $FFF6E0 | GET | GET statement |

## Lo-Res Graphics

| Address | Label | Description |
|---------|-------|-------------|
| $FFF700 | GR | GR (lo-res) statement |
| $FFF720 | TEXT | TEXT statement |
| $FFF740 | COLOR | COLOR= statement |
| $FFF760 | PLOT | PLOT statement |
| $FFF780 | HLIN | HLIN statement |
| $FFF7A0 | VLIN | VLIN statement |
| $FFF7C0 | SCRN | SCRN function |

### Screen Control

| Address | Label | Description |
|---------|-------|-------------|
| $FFF7E0 | HTAB | HTAB statement |
| $FFF800 | VTAB | VTAB statement |
| $FFF820 | HOME | HOME statement |

## Hi-Res Graphics ($FFF900-$FFFFFF)

### Initialization

| Address | Label | Description |
|---------|-------|-------------|
| $FFF900 | HGR | HGR statement |
| $FFF930 | HGR2 | HGR2 statement |
| $FFF960 | HCLR | Clear hi-res screen |
| $FFF990 | HCOLOR | HCOLOR= statement |

### Position and Plot

| Address | Label | Description |
|---------|-------|-------------|
| $FFF9C0 | HPOSN | Set hi-res position |
| $FFFA00 | HPLOT | HPLOT statement |
| $FFFA40 | HPLOTH | HPLOT helper |
| $FFFA80 | HLIN | Hi-res line draw |
| $FFFAC0 | HLINE | Draw line segment |

### Direction Primitives

| Address | Label | Description |
|---------|-------|-------------|
| $FFFB00 | DXNXT | Move right |
| $FFFB20 | DXPRV | Move left |
| $FFFB40 | DYNXT | Move down |
| $FFFB60 | DYPRV | Move up |
| $FFFB80 | DYDXNXT | Move diagonal |

### Shape Table Drawing

| Address | Label | Description |
|---------|-------|-------------|
| $FFFBC0 | DRAW | DRAW statement |
| $FFFBF0 | XDRAW | XDRAW statement |
| $FFFC20 | SHPNT | Shape table pointer |
| $FFFC60 | SHGET | Get shape byte |
| $FFFC90 | SHPLT | Plot shape point |
| $FFFCD0 | SHROT | Rotate shape |
| $FFFD00 | ROT | ROT= statement |
| $FFFD20 | SCALE | SCALE= statement |

### Coordinate Management

| Address | Label | Description |
|---------|-------|-------------|
| $FFFD40 | HFNS | Hi-res finish |
| $FFFD60 | HFIND | Find screen address |
| $FFFD80 | BASCALC | Base calculate |
| $FFFDA0 | HGRX | Get X coordinate |
| $FFFDC0 | HGRY | Get Y coordinate |

## Interrupt and System Vectors

| Address | Label | Description |
|---------|-------|-------------|
| $FFFE00 | AMPVEC | Ampersand (&) vector |
| $FFFE04 | USRVEC | USR function vector |
| $FFFE20 | ERRVEC | Error handler vector |
| $FFFE40 | CHRGET_ROM | CHRGET code (ROM copy) |

## Memory Map Summary

```
$FFD000 +-------------------------------------+
        | Dispatch Tables                     |
$FFD300 +-------------------------------------+
        | Core Routines (Storage, Error)      |
$FFD700 +-------------------------------------+
        | Statement Handlers                  |
$FFE200 +-------------------------------------+
        | Formula Evaluator                   |
$FFE900 +-------------------------------------+
        | Floating-Point Library              |
$FFF400 +-------------------------------------+
        | String Functions                    |
$FFF600 +-------------------------------------+
        | Extensions (PEEK, POKE, CALL)       |
$FFF700 +-------------------------------------+
        | Lo-Res Graphics                     |
$FFF900 +-------------------------------------+
        | Hi-Res Graphics (Wozniak)           |
$FFFFFF +-------------------------------------+
```

## Commonly Called Subroutines

| Address | Name | Purpose | Notes |
|---------|------|---------|-------|
| $FFD5A2 | CRUNCH | Tokenize line | Input in BUF |
| $FFD7D2 | FRMEVL | Evaluate expression | Result in FAC |
| $FFD90A | PTRGET | Get variable ptr | Name at TXTPTR |
| $FFE9E7 | FIN | String to float | Result in FAC |
| $FFED36 | FOUT | Float to string | Output in FBUFFR |
| $FFEE00 | MOVFM | Load FAC | Address in A/Y |
| $FFEE20 | MOVMF | Store FAC | Address in X/Y |
| $FFE900 | FADD | Add to FAC | ARG + FAC -> FAC |
| $FFE9E0 | FMULT | Multiply FAC | ARG * FAC -> FAC |
| $FFEA80 | FDIV | Divide FAC | FAC / ARG -> FAC |

## Notes

1. **Addresses are approximate** - exact locations depend on ROM version and assembly options.

2. **100% identical** between ROM03 and ROM04 - no byte differences.

3. **CHRGET code** is copied from $FFFE40 to $0000-$000E at initialization.

4. **All floating-point operations** use FAC/ARG registers at $9D-$AA.

5. **String descriptors** are 3 bytes each (length + pointer).

## References

- GSFirmware/Applesoft/APPLESOFT.aii
- Apple IIGS Firmware Reference
- Applesoft Internal Entry Points (Apple II Technical Notes)