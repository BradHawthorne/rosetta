# Applesoft BASIC Equates

| Property | Value |
|----------|-------|
| Component | Applesoft BASIC Equates |
| ROM Versions | Cortland (Apple IIGS) |
| Source Files | `GSFirmware/Applesoft/APPLESOFT.aii` |
| Address Range | $FFD000 - $FFFFFF |
| Size | 12,288 bytes |


Source: `GSFirmware/Applesoft/APPLESOFT.aii`
ROM Address: $FFD000 - $FFFFFF (~12KB)
Version: Cortland (Apple IIGS)

## Conditional Assembly Flags

| Flag | Default | Description |
|------|---------|-------------|
| CORTLAND | 1 | Apple IIGS-specific code paths |
| LOLLY | 1 | Apple //c compatibility fixes |
| A2E | 0 | Apple //e enhanced mode (disabled) |
| PLIST | 0 | Listing control (disabled) |

## Zero Page Variables ($00-$FF)

### CHRGET Self-Modifying Parser ($00-$0E)

| Address | Name | Description |
|---------|------|-------------|
| $00-$0E | CHRGET | Self-modifying parser code (copied from ROM) |
| $B8-$B9 | TXTPTR | Text pointer (within CHRGET code) |

**CHRGET Code Structure:**
```
$00: INC TXTPTR      ; Increment text pointer
$03: BNE +3          ; Skip high byte increment
$05: INC TXTPTR+1    ; Increment high byte
CHRGOT:
$08: LDA (TXTPTR),Y  ; Load current character (Y=0)
$0A: CMP #$3A        ; Compare to ':'
$0C: BCS exit        ; If >= ':', exit (token or end)
$0E: RTS             ; Return
```

### Interpreter Variables ($10-$4F)

| Address | Name | Description |
|---------|------|-------------|
| $33 | PROMPT | Prompt character (default ']' = $5D) |
| $50-$51 | LINNUM | Current line number being parsed |
| $55-$56 | CURLIN | Current line number being executed |
| $5E-$5F | OLDLIN | Line number for CONT command |
| $60-$61 | OLDTXT | Text pointer for CONT command |
| $67-$68 | TXTTAB | Start of program text (default $0800) |
| $69-$6A | VARTAB | Start of simple variable space |
| $6B-$6C | ARYTAB | Start of array variable space |
| $6D-$6E | STREND | End of numeric storage |
| $6F-$70 | FRETOP | Bottom of string storage (grows down) |
| $71-$72 | FRESPC | Temporary string pointer |
| $73-$74 | MEMSIZ | Top of BASIC memory |
| $75-$76 | CURLIN | Current line number |
| $77-$78 | OLDLIN | Previous line number (for error reporting) |
| $79-$7A | DATLIN | DATA line number |
| $7B-$7C | DATPTR | DATA pointer |
| $7D-$7E | INPPTR | INPUT pointer |
| $7F-$80 | VARNAM | Variable name (2 bytes) |
| $81-$82 | VARPNT | Variable pointer |
| $83-$84 | FORPNT | FOR pointer |
| $85 | OPESSION | Last operator precedence |
| $8A | SUBFLG | Subscript flag (FN vs array) |
| $8B | INPFLG | Input flag (0=INPUT, >0=READ) |
| $8C | TANSGN | Tangent sign |
| $8F | CHANNL | I/O channel number |

### String Descriptor

| Offset | Name | Description |
|--------|------|-------------|
| +0 | LEN | String length (1 byte) |
| +1,+2 | PTR | Pointer to string data (2 bytes) |

### Floating Accumulator - FAC ($9D-$A2)

| Address | Name | Description |
|---------|------|-------------|
| $9D | FACEXP | FAC exponent (biased by 128, $00 = zero) |
| $9E | FACHO | FAC mantissa byte 1 (MSB, bit 7 = sign during calc) |
| $9F | FACMO | FAC mantissa byte 2 |
| $A0 | FACMOH | FAC mantissa byte 3 |
| $A1 | FACLO | FAC mantissa byte 4 (LSB) |
| $A2 | FACSGN | FAC sign ($00 = positive, $FF = negative) |
| $A3 | SESSION | Series evaluation sign |
| $A4 | BITS | Overflow digit |

### Argument Register - ARG ($A5-$AA)

| Address | Name | Description |
|---------|------|-------------|
| $A5 | ARGEXP | ARG exponent |
| $A6 | ARGHO | ARG mantissa byte 1 (MSB) |
| $A7 | ARGMO | ARG mantissa byte 2 |
| $A8 | ARGMOH | ARG mantissa byte 3 |
| $A9 | ARGLO | ARG mantissa byte 4 (LSB) |
| $AA | ARGSGN | ARG sign |

### Interpreter State ($AB-$FF)

| Address | Name | Description |
|---------|------|-------------|
| $AF-$B0 | STRNG1 | String pointer 1 |
| $B1-$B2 | STRNG2 | String pointer 2 |
| $B8-$B9 | TXTPTR | Text pointer (program position) |
| $D6 | LOCK | Program protection flag |
| $D8 | ERRFLG | Error flag for ONERR |
| $DA-$DB | ERRLIN | ONERR line number |
| $DC-$DD | ERRPOS | ONERR text position |
| $DF | ERRTO | Error destination |

## Stack and Buffers ($100-$2FF)

| Address | Name | Description |
|---------|------|-------------|
| $0100-$010F | FBUFFR | Floating-point output buffer (16 bytes) |
| $0100-$01FF | STACK | Hardware stack (shared with FBUFFR) |
| $0200-$02FF | BUF | Input line buffer |

## Program Memory ($0800+)

| Area | Description |
|------|-------------|
| TXTTAB ($0800) | Start of BASIC program text |
| VARTAB | End of program, start of variables |
| ARYTAB | End of simple vars, start of arrays |
| STREND | End of arrays |
| FRETOP | Bottom of string space (grows down) |
| MEMSIZ | Top of BASIC memory |

### Program Line Format

```
[link_lo] [link_hi] [line_lo] [line_hi] [tokenized text...] [$00]

- link: Pointer to next line (0000 = end of program)
- line: Line number (0-65535)
- text: Tokenized program text
- $00: End of line marker
```

## Token Encoding

### Statement Tokens ($80-$CA)

| Token | Keyword | Token | Keyword | Token | Keyword |
|-------|---------|-------|---------|-------|---------|
| $80 | END | $90 | POP | $A0 | VTAB |
| $81 | FOR | $91 | GR | $A1 | HIMEM: |
| $82 | NEXT | $92 | TEXT | $A2 | LOMEM: |
| $83 | DATA | $93 | PR# | $A3 | ONERR |
| $84 | INPUT | $94 | IN# | $A4 | RESUME |
| $85 | DEL | $95 | CALL | $A5 | RECALL |
| $86 | DIM | $96 | PLOT | $A6 | STORE |
| $87 | READ | $97 | HLIN | $A7 | SPEED= |
| $88 | GR | $98 | VLIN | $A8 | LET |
| $89 | TEXT | $99 | HGR2 | $A9 | GOTO |
| $8A | PR# | $9A | HGR | $AA | RUN |
| $8B | IN# | $9B | HCOLOR= | $AB | IF |
| $8C | CALL | $9C | HPLOT | $AC | RESTORE |
| $8D | PLOT | $9D | DRAW | $AD | & |
| $8E | HLIN | $9E | XDRAW | $AE | GOSUB |
| $8F | VLIN | $9F | HTAB | $AF | RETURN |

| Token | Keyword | Token | Keyword | Token | Keyword |
|-------|---------|-------|---------|-------|---------|
| $B0 | REM | $B8 | POKE | $C0 | PRINT |
| $B1 | STOP | $B9 | PRINT | $C1 | CONT |
| $B2 | ON | $BA | CONT | $C2 | LIST |
| $B3 | WAIT | $BB | LIST | $C3 | CLEAR |
| $B4 | LOAD | $BC | CLEAR | $C4 | GET |
| $B5 | SAVE | $BD | GET | $C5 | NEW |
| $B6 | DEF | $BE | NEW | $C6 | TAB( |
| $B7 | POKE | $BF | TAB( | $C7 | TO |

| Token | Keyword | Token | Keyword |
|-------|---------|-------|---------|
| $C8 | FN | $CA | STEP |
| $C9 | SPC( | $CB | THEN |

### Operator Tokens

| Token | Operator | Token | Operator |
|-------|----------|-------|----------|
| $C7 | > | $CD | = |
| $C8 | = | $CE | < |
| $C9 | < | $CF | + |
| $D0 | - | $D1 | * |
| $D2 | / | $D4 | ^ |
| $D5 | AND | $D6 | OR |
| $D7 | > | $D8 | = |
| $D9 | < | | |

### Function Tokens ($D0-$EA)

| Token | Function | Token | Function |
|-------|----------|-------|----------|
| $D0 | SGN | $DD | TAN |
| $D1 | INT | $DE | ATN |
| $D2 | ABS | $DF | PEEK |
| $D3 | USR | $E0 | LEN |
| $D4 | FRE | $E1 | STR$ |
| $D5 | SCRN( | $E2 | VAL |
| $D6 | PDL | $E3 | ASC |
| $D7 | POS | $E4 | CHR$ |
| $D8 | SQR | $E5 | LEFT$ |
| $D9 | RND | $E6 | RIGHT$ |
| $DA | LOG | $E7 | MID$ |
| $DB | EXP | | |
| $DC | COS | | |

## Floating-Point Format

### Microsoft 5-Byte Format

```
Byte 0: Exponent (biased by 128; $00 = zero)
Byte 1: Mantissa MSB (bit 7 = sign during calculation)
Byte 2: Mantissa
Byte 3: Mantissa
Byte 4: Mantissa LSB

Exponent encoding:
- $00 = zero value
- $80 = 2^0 = 1.0 mantissa
- $81 = 2^1 = 2.0x mantissa
- $82 = 2^2 = 4.0x mantissa
- etc.

Sign: Stored separately in FACSGN/ARGSGN ($00=+, $FF=-)
```

### Example Values

| Value | Exponent | Mantissa | Notes |
|-------|----------|----------|-------|
| 0.0 | $00 | $xx xx xx xx | Zero indicated by exp=$00 |
| 0.5 | $80 | $00 00 00 00 | 2^0 * 0.5 = 0.5 |
| 1.0 | $81 | $00 00 00 00 | 2^1 * 0.5 = 1.0 |
| -1.0 | $81 | $80 00 00 00 | Same, FACSGN=$FF |
| 10.0 | $84 | $20 00 00 00 | 2^4 * 0.625 = 10.0 |
| 3.14159 | $82 | $49 0F DA A2 | Pi approximation |

## Hi-Res Graphics Zero Page ($E0-$F9)

| Address | Name | Description |
|---------|------|-------------|
| $E0-$E1 | HGR_CURSOR_X | Hi-res X coordinate (0-279) |
| $E2 | HGR_CURSOR_Y | Hi-res Y coordinate (0-191) |
| $E4 | HGR_COLOR | Current hi-res color (0-7) |
| $E6 | HGR_PAGE | Hi-res page ($20 or $40) |
| $E8-$E9 | HGR_SHAPE | Shape table pointer |
| $EA | HGR_SCALE | Shape scale factor |
| $EB | HGR_ROT | Shape rotation (0-63) |

## Error Codes

| Code | Error Message |
|------|---------------|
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
| 224 | BAD RESPONSE |
| 254 | RANGE ERROR |
| 255 | BREAK |

## Monitor Vectors Used

| Address | Name | Description |
|---------|------|-------------|
| $FDF0 | COUT1 | Character output |
| $FD0C | RDKEY | Read keyboard |
| $FD1B | KEYIN | Keyboard input |
| $FD6F | GETLN | Get input line |
| $FDED | COUT | Character output (with hook) |
| $FE89 | SETKBD | Set keyboard input |
| $FE93 | SETVID | Set video output |

## I/O Addresses

| Address | Name | Description |
|---------|------|-------------|
| $C000 | KBD | Keyboard data |
| $C010 | KBDSTRB | Keyboard strobe clear |
| $C050-$C057 | SWITCHES | Graphics mode switches |
| $C061 | BUTN0 | Paddle button 0 |
| $C062 | BUTN1 | Paddle button 1 |
| $C064-$C067 | PADDL0-3 | Paddle inputs |

## IIgs-Specific Differences

| Feature | Apple IIe | Apple IIGS |
|---------|-----------|------------|
| HTAB wrap | Column 40 | Column 80 |
| Lo-res width | 40 columns | 80 columns |
| JMP (indirect) | Workaround code | Uses $6C directly |
| Keyboard | Standard | Enhanced interface |

## Constants

| Name | Value | Description |
|------|-------|-------------|
| SPACE | $20 | ASCII space |
| COLON | $3A | ASCII colon (statement separator) |
| ZERO | $30 | ASCII '0' |
| QUOTE | $22 | ASCII double quote |
| CR | $0D | Carriage return |
| TOKFLAG | $80 | Token flag (bit 7 set) |

## References

- GSFirmware/Applesoft/APPLESOFT.aii
- GSFirmware/Firmware.Equates.aii
- Apple IIGS Firmware Reference
- Applesoft BASIC Programming Reference Manual