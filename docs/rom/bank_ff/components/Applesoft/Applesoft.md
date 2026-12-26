# Apple IIGS Applesoft BASIC Documentation

| Property | Value |
|----------|-------|
| Component | Apple IIGS Applesoft BASIC Documentation |
| ROM Versions | Cortland (Apple IIGS) |
| Source Files | `GSFirmware/Applesoft/APPLESOFT.aii` |
| Address Range | $FFD000 - $FFFFFF |
| Size | 12,288 bytes |


Source: `GSFirmware/Applesoft/APPLESOFT.aii`
ROM Address: $FFD000 - $FFFFFF (~12KB)
Version: Cortland (Apple IIGS)

## Overview

Applesoft BASIC is the built-in programming language for the Apple II family. This firmware module contains the complete Applesoft BASIC interpreter as adapted for the Apple IIGS (codename "Cortland"). It provides:

- Full Applesoft BASIC language compatibility with Apple II/IIe/IIc
- Floating-point arithmetic (Microsoft 5-byte format)
- String handling with garbage collection
- Hi-Res graphics commands (HPLOT, HLIN, DRAW, XDRAW)
- Lo-Res graphics commands (PLOT, HLIN, VLIN, COLOR)
- Program editing (LIST, DELETE, line numbers)
- File I/O hooks (LOAD, SAVE via monitor vectors)
- IIgs-specific extensions (80-column support, enhanced keyboard)

## Version History

```
  Microsoft BASIC (1978)              Applesoft II (1978-1979)
  +---------------------------+       +---------------------------+
  | 6502 floating-point BASIC |       | Apple II ROM BASIC        |
  | Licensed to Apple         | ----> | Integer + FP BASIC        |
  | 5-byte Microsoft FP       |       | Hi-Res graphics (Woz)     |
  +---------------------------+       +---------------------------+
           |
           v
  Apple //c (1984)                    Apple IIGS (1986)
  +---------------------------+       +---------------------------+
  | "Lolly" compatibility     |       | "Cortland" 65816 support  |
  | Enhanced keyboard         | ----> | 80-column HTAB            |
  | JMP indirect bug fix      |       | Lo-res 80x48 mode         |
  +---------------------------+       +---------------------------+
```

### Timeline

| Year | Version | Author | Change |
|------|---------|--------|--------|
| 1978 | Microsoft BASIC | Microsoft | Original 6502 floating-point BASIC |
| 1978-79 | Applesoft II | Wozniak | Hi-Res graphics additions |
| 1980 | EdAsm | J. Arkley | Source conversion to EdAsm format |
| 1983 | Lolly | J.R. Huston | Apple //c compatibility |
| 1986 | Cortland | R. Williams, F. Bachman | Apple IIGS port |
| 1991 | AsmIIGS | JOA | MPW toolchain conversion |

## Memory Layout

### ROM Code ($FFD000-$FFFFFF)

| Address Range | Size | Description |
|---------------|------|-------------|
| $FFD000-$FFD2FF | ~768 | Dispatch tables, token text |
| $FFD300-$FFD6FF | ~1024 | Core routines (storage, error, ready loop) |
| $FFD700-$FFDCFF | ~1536 | Statement handlers |
| $FFDD00-$FFDEFF | ~512 | FOR/NEXT, program flow |
| $FFDF00-$FFE1FF | ~768 | INPUT/READ, PRINT |
| $FFE200-$FFE7FF | ~1536 | Formula evaluator, DIM, arrays |
| $FFE800-$FFF3FF | ~3072 | Floating-point math library |
| $FFF400-$FFF5FF | ~512 | String functions |
| $FFF600-$FFF6FF | ~256 | Initialization, extensions |
| $FFF700-$FFFFFF | ~2304 | Hi-Res graphics (Wozniak code) |

### Zero Page ($00-$FF)

```
$00-$0E      CHRGET self-modifying parser
$10-$4F      Interpreter variables (pointers, flags)
$50-$8F      Working storage (line numbers, temps)
$9D-$A2      FAC (Floating Accumulator)
$A5-$AA      ARG (Argument register)
$AB-$FF      Additional state (string pointers, error handling)
```

### RAM Usage

```
$0100-$010F  FBUFFR (floating-point output buffer)
$0100-$01FF  Hardware stack (overlaps FBUFFR)
$0200-$02FF  BUF (input line buffer)
$0800+       TXTTAB (program text start)
             VARTAB (simple variables)
             ARYTAB (array variables)
             STREND (end of numeric storage)
             ...free space...
             FRETOP (string storage, grows down)
             MEMSIZ (top of BASIC memory)
```

## Interpreter Architecture

### Main Loop (READY)

```
                    INIT (cold start)
                      |
                      v
              +---------------+
              |  Copy CHRGET  |  Move self-modifying parser to page 0
              |  to zero page |
              +-------+-------+
                      |
                      v
              +---------------+
              | Memory sizing |  Find top of RAM (MEMSIZ)
              | Set TXTTAB    |  Program starts at $0800
              +-------+-------+
                      |
                      v
    +-------------------------------------+
    |              READY                   | <--- STOP/END/errors
    |  Print "]" prompt                    |
    |  Call GETLN for input line           |
    +------------------+------------------+
                       |
          +------------+------------+
          | Line number present?     |
          +--- YES --+    +-- NO ---+
          |           v              v
          |   +-----------+  +----------+
          |   |  INSERT/  |  | Tokenize |
          |   |  DELETE   |  | & execute|
          |   +-----------+  +----+-----+
          |                       |
          +-----------------------+
                       |
                       v
              +---------------+
              |   NEWSTT      |  Fetch next statement
              |   (CHRGET)    |
              +-------+-------+
                      |
          +-----------+-----------+
          | End of line (null)?    |
          +-- YES: follow link ----+
          |                        |
          v                        v
   +-------------+        +-----------------+
   | Token in A  |        | End of program   |
   | Lookup in   |        | -> READY          |
   | STMDSP table|        +-----------------+
   +------+------+
          |
          v
   +-------------+
   | JMP to      |  Statement handler (FOR, PRINT, etc.)
   | handler     |
   +------+------+
          |
          v
       (loops back to NEWSTT)
```

### CHRGET Self-Modifying Parser

The CHRGET routine is copied from ROM to zero page at initialization. It uses self-modifying code to maintain the text pointer:

```
$00: INC TXTPTR      ; Increment low byte of text pointer
$03: BNE CHRGOT      ; Skip if no overflow
$05: INC TXTPTR+1    ; Increment high byte
CHRGOT:
$08: LDA (TXTPTR),Y  ; Load character at text pointer (Y=0)
$0A: CMP #$3A        ; Compare to ':'
$0C: BCS done        ; If >= ':', it's a token or statement end
     SEC             ; Set carry (for numeric test)
     SBC #$30        ; Subtract '0'
     SEC
     SBC #$D0        ; Add $30 back (tests if '0'-'9')
$0E: RTS
```

TXTPTR ($B8-$B9) is embedded in the code at $09-$0A.

### Token Dispatch

Statement tokens ($80-$CA) are dispatched via STMDSP table:

1. Token byte fetched by CHRGET
2. Token - $80 = index into STMDSP
3. STMDSP contains handler addresses (word pairs)
4. JMP (indirect) to handler

Function tokens ($D0-$EA) are handled by FRMEVL (formula evaluator) using FUNDSP table.

## Floating-Point System

### Microsoft 5-Byte Format

```
+----------+----------+----------+----------+----------+
| Exponent | M1 |Sign| M2       | M3       | M4       |
| (biased) | (MSB)    |          |          | (LSB)    |
+----------+----------+----------+----------+----------+

Exponent: Biased by 128 ($80)
- $00 = zero value
- $80 = 2^0 (multiply mantissa by 1)
- $81 = 2^1 (multiply mantissa by 2)
- $FF = 2^127

Mantissa: Normalized (implied leading 1)
- Bit 7 of M1 holds sign during calculations
- Actual sign stored separately in FACSGN/ARGSGN
```

### FAC and ARG Registers

The floating-point accumulator (FAC) and argument (ARG) registers hold operands during calculations:

```
                    Floating-Point Data Flow
+-----------------------------------------------------------------------+
|                                                                         |
|   Memory         FAC (Primary)        ARG (Secondary)                  |
|  +------+        +----------+         +----------+                     |
|  | var  |--MOVFM->| FACEXP   |         | ARGEXP   |                     |
|  | 5 B  |        | FACHO    |<--SWAP->| ARGHO    |                     |
|  +------+        | FACSGN   |         | ARGSGN   |                     |
|     ^            +----+-----+         +----+-----+                     |
|     |                 |                    |                           |
|     |   MOVMF         |      FADD          |                           |
|     +-----------------+<-----FSUB--------->|                           |
|                       |<-----FMULT-------->|                           |
|                       |<-----FDIV--------->|                           |
|                       |                    |                           |
|                       v                    |                           |
|              +-------------+               |                           |
|              |   Result    |<--------------+                           |
|              |   in FAC    |                                           |
|              +-------------+                                           |
|                                                                         |
+-----------------------------------------------------------------------+
```

### Key Math Routines

| Routine | Operation | Description |
|---------|-----------|-------------|
| FADD | FAC + ARG | Add with normalization |
| FSUB | FAC - ARG | Subtract |
| FMULT | FAC * ARG | Multiply |
| FDIV | FAC / ARG | Divide |
| MOVFM | MEM -> FAC | Load 5-byte value to FAC |
| MOVMF | FAC -> MEM | Store FAC to memory |
| MOVAF | ARG -> FAC | Copy ARG to FAC |
| MOVFA | FAC -> ARG | Copy FAC to ARG |
| FLOAT | INT -> FAC | Convert integer to float |
| FIX | FAC -> INT | Convert float to integer |
| FCOMP | FAC vs ARG | Compare, return -1/0/+1 |

### Transcendental Functions

| Function | Method |
|----------|--------|
| LOG | Polynomial approximation |
| EXP | 2^x using LOG |
| SQR | Newton-Raphson iteration |
| SIN/COS | Taylor series polynomial |
| TAN | SIN/COS |
| ATN | Polynomial approximation |
| POWER (^) | EXP(y * LOG(x)) |

## String Handling

### String Descriptor Format

```
+-----+-----+-----+
| LEN | PTR | PTR |
| (1) | (lo)| (hi)|
+-----+-----+-----+
```

- LEN: String length (0-255)
- PTR: Pointer to string data in string space

### String Storage

Strings are stored in the string space between FRETOP and MEMSIZ, growing downward. When space runs low, garbage collection compacts the strings.

### Garbage Collection

The garbage collection algorithm:
1. Set FRETOP to MEMSIZ
2. Scan all string variables and array elements
3. For each string pointing above FRETOP:
   - Find the highest string in the old space
   - Copy it to the new FRETOP (minus its length)
   - Update the descriptor pointer
4. Repeat until all strings processed

This can cause noticeable pauses in programs with many strings.

## Statement Handlers

### Program Flow

| Statement | Description |
|-----------|-------------|
| GOTO | Jump to line number |
| GOSUB | Push return address, jump to line |
| RETURN | Pop return address, continue |
| IF/THEN | Conditional execution |
| ON...GOTO/GOSUB | Computed branch |
| FOR/NEXT | Counted loop |
| STOP | Break to READY (can CONT) |
| END | End program (can CONT) |

### Data Handling

| Statement | Description |
|-----------|-------------|
| READ | Read from DATA statements |
| DATA | Define data values |
| RESTORE | Reset DATA pointer |
| INPUT | Read from keyboard |
| GET | Read single character |
| LET | Variable assignment |
| DIM | Dimension arrays |

### I/O

| Statement | Description |
|-----------|-------------|
| PRINT | Output to screen |
| TAB( | Move to column |
| SPC( | Print spaces |
| PR# | Select output slot |
| IN# | Select input slot |

### Program Management

| Statement | Description |
|-----------|-------------|
| NEW | Clear program |
| RUN | Execute program |
| LIST | Display program |
| DEL | Delete line range |
| CONT | Continue after STOP |
| LOAD/SAVE | Cassette/disk I/O (via hooks) |

## Hi-Res Graphics (Wozniak Code)

### Commands

| Command | Description |
|---------|-------------|
| HGR | Switch to hi-res page 1, clear |
| HGR2 | Switch to hi-res page 2, clear |
| HCOLOR= | Set drawing color (0-7) |
| HPLOT | Plot point or line |
| DRAW | Draw shape from table at ROT=, SCALE= |
| XDRAW | Draw shape with XOR |
| ROT= | Set shape rotation (0-63) |
| SCALE= | Set shape scale |

### Screen Layout

```
Hi-Res Page 1: $2000-$3FFF (8KB)
Hi-Res Page 2: $4000-$5FFF (8KB)

Resolution: 280 x 192 pixels (6 colors)
            560 x 192 pixels (B&W, with tricks)

Byte layout: Each byte = 7 pixels + palette bit
```

### Shape Tables

Shape tables define vector graphics using direction bytes:

```
Byte format: NNNDDDDD
- NNN: Number of points to plot
- DDDDD: Direction (0=up, 1=up-right, 2=right, etc.)
```

## Lo-Res Graphics

### Commands

| Command | Description |
|---------|-------------|
| GR | Switch to lo-res mode |
| COLOR= | Set color (0-15) |
| PLOT | Plot single block |
| HLIN | Draw horizontal line |
| VLIN | Draw vertical line |
| SCRN( | Read color at position |

### Screen Layout

```
Lo-Res: $0400-$07FF (text page 1)
Resolution: 40 x 48 blocks (Apple IIe)
            80 x 48 blocks (Apple IIGS)

Each text byte = 2 vertical blocks
```

## IIgs-Specific Features

### 80-Column HTAB

On Apple IIGS, HTAB wraps at column 80 instead of 40:

```
; IIe: HTAB 50 wraps to column 10 on next line
; IIgs: HTAB 50 goes to column 50 (80-column mode)
```

### Lo-Res 80x48

Double horizontal resolution in lo-res mode using auxiliary memory.

### JMP Indirect Fix

The 6502 JMP ($xxFF) bug is not present on 65816, so the code uses the direct instruction without workaround.

### Enhanced Keyboard

The IIgs keyboard interface uses different routines than the Apple IIe, with proper key-up detection.

## Entry Points

### Primary Entries

| Address | Name | Description |
|---------|------|-------------|
| $FFD000 | BASIC_ENTRY | Cold start |
| $FFD003 | BASIC_WARM | Warm start (preserves program) |
| $FFEF99 | INIT | Initialize Applesoft |

### Useful Subroutines

| Address | Name | Input | Output | Description |
|---------|------|-------|--------|-------------|
| $FFD5A2 | CRUNCH | BUF | Tokenized line | Tokenize input |
| $FFD7D2 | FRMEVL | TXTPTR | FAC | Evaluate expression |
| $FFD7EB | FRMNUM | TXTPTR | FAC | Evaluate numeric expr |
| $FFD90A | PTRGET | TXTPTR | Variable ptr | Get variable pointer |
| $FFE9E7 | FIN | String | FAC | String to float |
| $FFED36 | FOUT | FAC | FBUFFR | Float to string |

## Error Handling

### ONERR GOTO

```basic
10 ONERR GOTO 100
20 X = 1/0
30 END
100 PRINT "Error "; PEEK(222)
110 RESUME
```

ONERR installs an error handler. PEEK(222) returns the error code. RESUME continues after the error.

### Error Codes

| Code | Message |
|------|---------|
| 0 | NEXT WITHOUT FOR |
| 2 | SYNTAX ERROR |
| 4 | RETURN WITHOUT GOSUB |
| 6 | OUT OF DATA |
| 8 | ILLEGAL QUANTITY |
| 10 | OVERFLOW |
| 12 | OUT OF MEMORY |
| 14 | UNDEF'D STATEMENT |
| 16 | BAD SUBSCRIPT |
| 18 | REDIM'D ARRAY |
| 20 | DIVISION BY ZERO |
| 22 | ILLEGAL DIRECT |
| 24 | TYPE MISMATCH |
| 26 | STRING TOO LONG |
| 28 | FORMULA TOO COMPLEX |
| 30 | CAN'T CONTINUE |
| 32 | UNDEF'D FUNCTION |

## References

- GSFirmware/Applesoft/APPLESOFT.aii
- GSFirmware/Firmware.Equates.aii
- Apple IIGS Firmware Reference
- Applesoft BASIC Programming Reference Manual
- Microsoft BASIC Decoded & Other Mysteries