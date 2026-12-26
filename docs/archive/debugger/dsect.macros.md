# dsect.macros

**Lines:** 143

**Purpose:** Macro library for creating structured equate sequences (like C struct field definitions).

**Authors:** Don Marsh and Steven Glass, 11 Sep 87

## Problem Solved

Without DSect, creating a series of related equates requires manual offset calculation:

```asm
lab1 equ 0
lab2 equ lab1+4
lab3 equ lab2+2    ; error-prone, hard to maintain
```

## Macros Provided

| Macro | Increment | Description |
|-------|-----------|-------------|
| DSect &Value | - | Begin data section at specified offset |
| DefineStack | - | Begin stack section at offset 1 |
| BYTE | +1 | Define 1-byte field |
| WORD | +2 | Define 2-byte field |
| LONG | +4 | Define 4-byte field |
| BLOCK &size | +size | Define arbitrary-size field |
| DSectSize | - | Get current dummy PC value |

## Usage Example

```asm
    DSECT 0
field1  LONG        ; field1 equ 0
field2  WORD        ; field2 equ 4
field3  BYTE        ; field3 equ 6
size    DSectSize   ; size equ 7
```

## Implementation

Uses a SET variable `DummyPC` as a dummy program counter. Each field macro equates the label to the current DummyPC and increments by the appropriate size. The BLOCK macro supports an optional label (skipped if empty).
