# GSCalcNDA - Calculator Desk Accessory

## Overview

GSCalcNDA is the standard calculator New Desk Accessory (NDA) for Apple IIGS System 6.0. It provides a simple four-function calculator accessible from any application through the Apple menu.

Key Features:
1. **Basic arithmetic** - Add, subtract, multiply, divide
2. **Memory functions** - Store and recall values
3. **Keyboard input** - Numeric keypad support
4. **Clipboard** - Copy/paste results
5. **NDA architecture** - Always accessible

## Implementation

The calculator is implemented as a New Desk Accessory (NDA), making it accessible from the Apple menu in any application that supports desk accessories.

### Source Files

| File | Description |
|------|-------------|
| GSCalcNDA.pii | Main Pascal source |
| NDAHeader.aii | NDA header (assembly) |
| makefile | Build instructions |
| BuildEverything | Master build script |
| Release Notes.GSCalcNDA | Version history |

## NDA Structure

```
NDA Components:
  1. NDA Header - Assembly stub with NDA info
  2. Open routine - Create calculator window
  3. Close routine - Dispose window
  4. Action routine - Handle events
  5. Init routine - Initialize on load
```

### NDA Header (NDAHeader.aii)

The assembly header provides the standard NDA interface:
- NDA period (update frequency)
- Event mask (events to receive)
- Menu item name
- Entry point addresses

## Calculator Functions

```
Basic Operations:
  + - Addition
  - - Subtraction
  * - Multiplication
  / - Division
  = - Calculate result
  C - Clear

Memory Functions:
  M+ - Add to memory
  M- - Subtract from memory
  MR - Memory recall
  MC - Memory clear
```

## Keyboard Support

```
Key Mappings:
  0-9       - Digit entry
  .         - Decimal point
  + - * /   - Operations
  = or Enter- Calculate
  C or Clear- Clear display
  Escape    - Clear entry
```

## Display

```
Calculator Display:
  - 10-digit capacity
  - Decimal point support
  - Negative number display
  - Memory indicator
  - Overflow indication
```

## Window

```
Calculator Window:
  - Fixed size
  - No resize or zoom
  - Title: "Calculator"
  - Standard close box
  - Button grid for input
```

## Error Handling

```
Error Conditions:
  - Division by zero
  - Overflow
  - Underflow

Display shows "E" for error state
Clear (C) resets error
```

## Build System

```
Build Dependencies:
  - TML Pascal compiler
  - AsmIIGS assembler
  - LinkIIGS linker
  - RezIIGS resource compiler

Output:
  - GSCalcNDA.NDA file
  - Placed in System/Desk.Accs folder
```

## Cross-References

| Component | Relationship |
|-----------|--------------|
| Desk Manager | NDA hosting |
| Window Manager | Calculator window |
| Control Manager | Buttons |
| Event Manager | Keyboard/mouse input |
| Scrap Manager | Clipboard operations |
| SANE | Floating-point math |
