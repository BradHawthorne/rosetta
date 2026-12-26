# Firmware.macros.aii — Structured Equate Macros

| Property | Value |
|----------|-------|
| Component | Firmware.macros.aii — Structured Equate Macros |
| Location | Bank $FF |
| Address Range | $FF0000 - $FFFFFF |
| Size | 65,536 bytes |


## Purpose

This file provides assembler macros that implement a "structured equates" system for the AsmIIGS assembler. These macros allow firmware developers to define memory-mapped hardware registers, interrupt vectors, and data structures in a readable, maintainable way — similar to how a C `struct` or Pascal `record` works, but for 65816 assembly.

## Problem Being Solved

In raw assembly, defining a series of related memory addresses requires manual offset calculation:

```asm
; ERROR-PRONE: manual offset tracking
FIELD1   EQU  $C000       ; First register
FIELD2   EQU  $C000+1     ; Must manually add size of FIELD1
FIELD3   EQU  $C000+1+2   ; Must track all previous sizes
FIELD4   EQU  $C000+1+2+4 ; Easy to make mistakes
```

With these macros, the same definitions become:

```asm
; SELF-CALCULATING: macros track offsets automatically
         EQUSECT  $C000
FIELD1   EQUDS.B  1        ; 1 byte  → FIELD1 = $C000, advance to $C001
FIELD2   EQUDS.W  1        ; 2 bytes → FIELD2 = $C001, advance to $C003
FIELD3   EQUDS.L  1        ; 4 bytes → FIELD3 = $C003, advance to $C007
         ENDSECT
```

## Macro Reference

### EQUSECT (Begin Equate Section)

```
[label]  EQUSECT  startAddress [,printOptions]
```

Initializes the virtual program counter to `startAddress`. All subsequent `EQUDS` calls within this section will use and increment this counter.

### EQUDS (Define Storage Equate)

```
[label]  EQUDS.size  count
```

Defines `label` at the current virtual PC, then advances by `count × size` bytes.

| Size Suffix | Bytes per Item | Typical Use |
|-------------|----------------|-------------|
| `.B` | 1 | Byte registers, flags, characters |
| `.W` | 2 | 16-bit values, addresses within a bank |
| `.A` | 3 | 24-bit long addresses (65816 pointers) |
| `.L` | 4 | 32-bit values, JML/JSL vector entries |

Special form: `label EQUDS *` — defines `label` at current PC without advancing (used as a size marker).

### EQUORG (Reposition Virtual PC)

```
         EQUORG  newAddress
```

Jumps the virtual PC to a new absolute address. Used to skip over reserved/padding regions.

### ENDSECT (End Section)

```
         ENDSECT
```

Closes the current EQUSECT block and restores listing print state.

### STR (Pascal String)

```
         STR  'text'
```

Emits a length-prefixed (Pascal-style) string: first byte = length, followed by characters.

```
STR 'Hi'  →  $02, $48, $69
              ───  ─────────
              len   "Hi"
```

### DCI (Dextral Character Inverted)

```
         DCI  'text'
```

Emits a string where the last character has bit 7 set (all others have bit 7 clear). Used in Apple II ROM tables for compact string termination without a length byte or null terminator.

```
DCI 'CAT'  →  $43, $41, $D4
                C    A    T|$80
```

### FillTo (Pad to Address)

```
         FillTo  targetAddress [,fillByte]
```

Emits padding bytes from the current assembly PC up to `targetAddress`. Default fill is `$00`.

### OPCODE (Emit Raw Opcode)

```
         OPCODE.mode  mnemonic
```

Emits the raw byte encoding of a 65816 opcode. Supports a limited set (BCC, BCS, BVS, BVC, LDA.ZPG).

### PgAdrEqu (Page Address Equate)

```
label    PgAdrEqu  address
```

Defines `label` as the page number (high byte) of the given address. Useful for slot ROM page identification.

## How These Macros Enable the Firmware.Equates.aii File

The companion file `Firmware.Equates.aii` uses these macros extensively to define the entire Apple IIGS hardware register map. For example:

```asm
         EQUSECT  $C000           ; I/O space starts at $C000
KBD      EQUDS    *               ; $C000 - Keyboard register
CLR80COL EQUDS.B  1               ; $C000 - Clear 80-column store
SET80COL EQUDS.B  1               ; $C001 - Set 80-column store
RDMAINRAM EQUDS.B 1               ; $C002 - Read main RAM
; ... hundreds more registers ...
         ENDSECT
```

This approach ensures that if Apple engineers insert a new register between existing ones, all subsequent addresses automatically adjust — no manual renumbering needed.

## Relationship Diagram

```
┌─────────────────────────────────┐
│     Firmware.macros.aii         │
│  (macro definitions)            │
└──────────────┬──────────────────┘
               │ included by
               ▼
┌─────────────────────────────────┐
│    Firmware.Equates.aii         │
│  (hardware register map using   │
│   EQUSECT/EQUDS/ENDSECT)       │
└──────────────┬──────────────────┘
               │ included by
               ▼
┌─────────────────────────────────┐
│   All firmware source files     │
│  (Monitor, Serial, SmartPort,   │
│   Diagnostics, etc.)            │
└─────────────────────────────────┘
```

## AsmIIGS Macro Language Features Used

| Feature | Syntax | Purpose |
|---------|--------|---------|
| Global variable | `GBLA &name` | Arithmetic variable visible across macros |
| Local variable | `LCLA &name` | Arithmetic variable local to one macro call |
| Set variable | `&name SETA expr` | Assign value to arithmetic variable |
| Evaluate | `&EVAL(expr)` | Evaluate arithmetic expression |
| String ops | `&CONCAT`, `&TRIM`, `&I2S` | String manipulation |
| Conditionals | `IF ... THEN ... ENDIF` | Conditional assembly |
| Symbol lookup | `&FINDSYM(scope,name)` | Check if symbol exists |
| Print control | `PRINT PUSH/POP/ON/OFF` | Control listing output |
| Setting query | `&SETTING('name')` | Query assembler settings |

## Author

John Arkley, 08 May 1991. Created during the conversion of the firmware source from EdAsm (Apple II-era assembler) to AsmIIGS format.