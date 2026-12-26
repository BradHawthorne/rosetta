# Text Tools Documentation (Tool #12/$0C)

| Property | Value |
|----------|-------|
| Component | Text Tools Documentation (Tool #12/$0C) |
| Tool Number | $0C (12) |
| Location | Bank $FE |
| Address Range | $FEA200 - $FEA9FF |
| Size | 2,048 bytes |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/TEXT.TOOLS/` |


> **Note:** This file contains ROM-level details. For the complete unified documentation, see [docs/api/toolbox/TEXT_TOOLS.md](../../../api/toolbox/TEXT_TOOLS.md).

Source: `GSToolbox/TEXT.TOOLS/`
ROM Location: Banks $FD-$FE (Toolbox)
Version: 3.0
Tool Number: $0C (12)

## Overview

Text Tools provide console text input/output services for Apple IIGS applications. They manage text devices including BASIC console I/O and Pascal device drivers, supporting configurable input, output, and error streams with character masking.

### Key Features

1. **Device abstraction** - BASIC, Pascal, RAM drivers
2. **Stream routing** - Input, output, error devices
3. **Character masking** - AND/OR masks for I/O
4. **Block I/O** - String and block read/write
5. **Device control** - Initialize, control, status

## Device Types

### BASIC Device

```
BASIC Console:
  Slot-based device (typically slot 3)
  Uses Monitor ROM routines
  RDKEY ($FD0C) for input
  COUT ($FDED) for output
```

### Pascal Device

```
Pascal Driver:
  Slot-based with ROM signature
  Entry points at fixed offsets
  Full driver interface
  Supports init/read/write/status/control
```

### RAM Device

```
RAM-based Driver:
  User-provided driver in RAM
  Follows Pascal interface
  For custom I/O handling
```

## Character Masking

```
Character Processing:
  Output: char = (char AND andMask) OR orMask
  Input:  char = (char AND andMask) OR orMask

Default Values:
  AND mask = $FF (keep all bits)
  OR mask  = $80 (set high bit)

The high bit set is standard Apple II convention.
```

## Tool Calls

### Initialization

| Call | Number | Description |
|------|--------|-------------|
| TextBootInit | $010C | Boot initialization (slot 3 default) |
| TextStartUp | $020C | Application startup (no-op) |
| TextShutDown | $030C | Application shutdown (no-op) |
| TextVersion | $040C | Returns $0300 |
| TextStatus | $050C | Returns $FFFF (always active) |
| TextReset | $060C | Reset to defaults |

### Global Parameters

| Call | Number | Description |
|------|--------|-------------|
| SetInGlobals | $090C | Set input AND/OR masks |
| SetOutGlobals | $0A0C | Set output AND/OR masks |
| SetErrGlobals | $0B0C | Set error AND/OR masks |
| GetInGlobals | $0C0C | Get input masks |
| GetOutGlobals | $0D0C | Get output masks |
| GetErrGlobals | $0E0C | Get error masks |

### Device Configuration

| Call | Number | Description |
|------|--------|-------------|
| SetInputDevice | $0F0C | Set input device |
| SetOutputDevice | $100C | Set output device |
| SetErrorDevice | $110C | Set error device |
| GetInputDevice | $120C | Get input device |
| GetOutputDevice | $130C | Get output device |
| GetErrorDevice | $140C | Get error device |

### Device Control

| Call | Number | Description |
|------|--------|-------------|
| InitTextDev | $150C | Initialize device |
| CtrlTextDev | $160C | Send control code |
| StatusTextDev | $170C | Get device status |

### Character I/O

| Call | Number | Description |
|------|--------|-------------|
| WriteChar | $180C | Write character to output |
| ErrWriteChar | $190C | Write character to error |
| ReadChar | $220C | Read character from input |

### String I/O

| Call | Number | Description |
|------|--------|-------------|
| WriteLine | $1A0C | Write Pascal string + CR/LF |
| ErrWriteLine | $1B0C | Write to error + CR/LF |
| WriteString | $1C0C | Write Pascal string |
| ErrWriteString | $1D0C | Write Pascal string to error |
| WriteCString | $200C | Write C string (null-term) |
| ErrWriteCString | $210C | Write C string to error |

### Block I/O

| Call | Number | Description |
|------|--------|-------------|
| TextWriteBlock | $1E0C | Write text block to output |
| ErrWriteBlock | $1F0C | Write text block to error |
| TextReadBlock | $230C | Read block from input |
| TextReadLine | $240C | Read line from input |

## Pascal Device Interface

```
Pascal Device Entry Points:
  $Cn0D = Init     - Initialize device
  $Cn0E = Read     - Read character
  $Cn0F = Write    - Write character
  $Cn10 = Status   - Get status
  $Cn11 = Option   - Option flag
  $Cn12 = Control  - Device control

Signature Detection:
  $Cn05 = $18
  $Cn07 = $38
```

## Slot Arbiter

```
Slot Mapping:
  Internal slots: 1-7
  External slots: 9-15 (internal + 8)

Slot Arbiter ($E10208):
  Controls internal/external mapping
  Must switch before device access
```

## Usage Examples

### Setting Up Console Output

```
; Set output to BASIC slot 3
  pea   0         ; BASIC device type
  pea   3         ; Slot 3
  _SetOutputDevice

; Set masks (no high bit modification)
  pea   $FF       ; AND mask
  pea   $00       ; OR mask
  _SetOutGlobals
```

### Writing a String

```
; Write Pascal string
  pea   MyString|-16
  pea   MyString
  _WriteString

; Write C string
  pea   MyCString|-16
  pea   MyCString
  _WriteCString
```

### Reading Input

```
; Read character with echo
  pha             ; Result space
  pea   1         ; Echo = TRUE
  _ReadChar
  pla             ; Character in A
```

## Source Files

| File | Description |
|------|-------------|
| text.tools.asm | Complete implementation |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| Misc Tools | Interrupt handling |
| BASIC Interpreter | Console I/O |
| Pascal Runtime | Device drivers |
| Slot Arbiter | Slot management |

## References

- GSToolbox/TEXT.TOOLS/
- Apple IIGS Toolbox Reference Volume 2