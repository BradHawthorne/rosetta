# misc.aii

**Lines:** 224

**Purpose:** Shared numeric parsing and whitespace utilities for the debugger's expression evaluator.

## Context

These routines are called by the expression interpreter in debug.aii when parsing user commands. The debugger's command line accepts expressions like:

```
> M 1000 1200          ; Memory dump from $1000 to $1200
> BP FF/8000           ; Breakpoint at bank $FF, address $8000
> G =2000              ; Go to address $2000
```

The `GetHex32` and `GetDec32` routines parse the numeric operands.

## Procedures

### GetHex32

Parses a 32-bit hexadecimal number from InputBuffer.

```
  Input:   "A1B2C3D4..."   Y = position in buffer
                ^
                │
  Process: For each hex digit:
           ┌─────────────────────────────────────┐
           │ result = (result << 4) | hex_value  │
           └─────────────────────────────────────┘

  Output:  AL/AH/AB/T1 = $A1B2C3D4 (32-bit)
           Y = updated position after last hex digit

  Example: "1A2B" at Y=0
           Step 1: result = $00000001
           Step 2: result = $0000001A  (shift + A)
           Step 3: result = $000001A2  (shift + 2)
           Step 4: result = $00001A2B  (shift + B)
```

- **Input:** InputBuffer, BUFLEN, Y (position)
- **Output:** AL/AH/AB/T1 (32-bit result), Y (updated position)
- **Algorithm:** For each hex digit, shift result left 4 bits and OR in new nibble
- Handles 0-9 and A-F (case-insensitive via UPSHIFT)
- **Returns:** Carry clear = success, Carry set = non-hex character found

### GetDec32

Parses a 32-bit decimal number from InputBuffer.

```
  Multiply-by-10 algorithm (no MUL instruction on 65816):

  value * 10 = value * 8 + value * 2
             = (value << 3) + (value << 1)

  But the code uses:
  value * 10 = (value * 4 + value) * 2
             = value * 5 * 2
             = (value << 2) + value, then << 1

  Example: "255" at Y=0
           Step 1: result = 2
           Step 2: result = (2*10) + 5 = 25
           Step 3: result = (25*10) + 5 = 255
```

- **Input:** InputBuffer, BUFLEN, Y (position)
- **Output:** AL/AH/AB/T1 (32-bit result), Y (updated position)
- **Algorithm:** Multiply-by-10 via shift+add (value*4 + value = value*5, then *2 = *10)
- **Returns:** Carry clear = success, Carry set = non-digit character found

### SkipSpace

Advances Y past space characters in InputBuffer.

```
  Input:   "   1234"   Y = 0
              ^
  Process: While InputBuffer[Y] == ' ': Y++

  Output:  Y = 3 (pointing to '1')
           Carry clear = non-space found
           Carry set = end of buffer reached
```

- Returns carry set if end of buffer reached
- Returns carry clear when non-space found

## Operating Mode

All routines operate with longa off / longi off (8-bit accumulator and index registers).

## Usage in Expression Evaluator

The debugger's expression parser calls these routines in a sequence:

```
  User types: "BP 8000"
                   ^
  1. Command dispatcher identifies "BP" command
  2. Calls SkipSpace to find "8000"
  3. Calls GetHex32 to parse $8000
  4. Sets breakpoint at that address
```

## Dependencies

- **Imports:** InputBuffer, BUFLEN, SkipSpace, DIGITCNT, UPSHIFT, START
- **Called by:** Expression evaluator in debug.aii
