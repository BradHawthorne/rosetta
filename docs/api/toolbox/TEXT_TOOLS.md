# Text Tools Component Documentation

## Overview

| Property | Value |
|----------|-------|
| Component | Text Tools |
| Tool Number | $0C |
| Location | Bank $FE |
| ROM Versions | ROM01, ROM3 |

## Historical Context: Unifying Three Worlds

### The I/O Tower of Babel

```
Apple II I/O Evolution:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   Apple II (1977): Simple I/O Hooks                                 │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   $0036 CSW (Character Switch for output):                  │   │
│   │   └── Points to character output routine                    │   │
│   │   $0038 KSW (Keyboard Switch for input):                    │   │
│   │   └── Points to character input routine                     │   │
│   │                                                             │   │
│   │   Default: CSW → $FDED (COUT), KSW → $FD0C (RDKEY)          │   │
│   │   Any program could redirect these to its own routines      │   │
│   │                                                             │   │
│   │   BASIC output: PR#1 → set CSW to slot 1 firmware           │   │
│   │   BASIC input:  IN#2 → set KSW to slot 2 firmware           │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   Apple Pascal (1979): Device Driver Protocol                       │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   Pascal 1.1 protocol in slot ROM:                          │   │
│   │   $Cn05: $18 (signature byte 1)                             │   │
│   │   $Cn07: $38 (signature byte 2)                             │   │
│   │                                                             │   │
│   │   Entry points:                                             │   │
│   │   $Cn0D: Init     $Cn0E: Read                               │   │
│   │   $Cn0F: Write    $Cn10: Status                             │   │
│   │                                                             │   │
│   │   More powerful than BASIC, but incompatible!               │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   Apple IIGS: THREE different I/O worlds!                          │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │  1. BASIC style (for Apple II compatibility)                │   │
│   │  2. Pascal 1.1 (for peripheral cards)                       │   │
│   │  3. RAM-based (for new IIGS drivers)                        │   │
│   │                                                             │   │
│   │  Text Tools: Unified interface to ALL THREE!                │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

### The High Bit Problem

```
Character Masking: Solving the 7-bit ASCII Issue
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   Apple II Character Storage:                                       │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   Text screen: bit 7 set for normal text, clear for inverse │   │
│   │   Keyboard:    bit 7 set on key press                       │   │
│   │   Serial:      7-bit ASCII (bit 7 = 0)                      │   │
│   │   Printer:     Depends on printer! Some want bit 7          │   │
│   │                                                             │   │
│   │   Character Flow:                                           │   │
│   │   ┌────────┐     AND      ┌────────┐      OR       ┌──────┐│   │
│   │   │ Input  │ ──► mask ──► │ Process│ ──► mask ──► │Output││   │
│   │   │  'A'   │     $7F      │   'A'  │    $80       │ 'A'  ││   │
│   │   │ ($C1)  │──► ($41) ──► │ ($41)  │ ──►($C1) ──► │($C1) ││   │
│   │   └────────┘              └────────┘              └──────┘│   │
│   │                                                             │   │
│   │   Default masks: AND=$FF, OR=$80                            │   │
│   │   = Pass through unchanged, set high bit                    │   │
│   │                                                             │   │
│   │   For serial I/O: AND=$7F, OR=$00                           │   │
│   │   = Strip high bit for 7-bit ASCII                          │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

### The Three-Channel Model

```
Input/Output/Error Separation:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   Following UNIX convention (stdin/stdout/stderr):                  │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │     ┌──────────────────┐                                    │   │
│   │     │   Application    │                                    │   │
│   │     └────────┬─────────┘                                    │   │
│   │              │                                              │   │
│   │     ┌────────┼─────────┬─────────┐                          │   │
│   │     │        │         │         │                          │   │
│   │     ▼        ▼         ▼         │                          │   │
│   │  ┌──────┐ ┌──────┐ ┌──────┐      │                          │   │
│   │  │INPUT │ │OUTPUT│ │ERROR │      │                          │   │
│   │  │  (0) │ │  (1) │ │  (2) │      │                          │   │
│   │  └───┬──┘ └───┬──┘ └───┬──┘      │                          │   │
│   │      │        │        │         │                          │   │
│   │      ▼        ▼        ▼         │                          │   │
│   │  Keyboard   Screen    Screen     │  Default                 │   │
│   │                       (or file)  │                          │   │
│   │                                  │                          │   │
│   │  Each channel can be:                                       │   │
│   │  • BASIC device (slot ROM)                                  │   │
│   │  • Pascal device (slot ROM)                                 │   │
│   │  • RAM driver (custom code)                                 │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   Why separate Error from Output?                                   │
│   • Redirect output to file while errors go to screen              │
│   • Essential for command-line utilities                           │
│   • Matches UNIX model for scripting                               │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

## Purpose

Text Tools provides character-based I/O operations:
- Input/output/error device management
- Character masking (AND/OR operations)
- Support for BASIC, Pascal, and RAM-based drivers
- String and block I/O operations
- Slot arbitration integration

## Architecture

### Device Types

Text Tools supports three types of device drivers:

| Type | Value | Description |
|------|-------|-------------|
| BASIC | $00 | Uses RDKEY ($FD0C) and COUT ($FDED) |
| Pascal | $01 | Uses Pascal 1.1 device protocol ($Cn0D-$Cn12) |
| RAM-based | $02 | Custom driver at specified address |

### Device Channels

Three independent I/O channels:

| Channel | Index | Purpose |
|---------|-------|---------|
| Input | 0 | Standard input (keyboard) |
| Output | 1 | Standard output (display) |
| Error | 2 | Error output (display) |

### Character Masking

Each channel has AND and OR masks applied to characters:
```
output_char = (input_char AND mask) OR mask
```

Default masks: AND=$FF, OR=$80 (sets high bit)

## Function Reference

### Initialization

| Function | Number | Description |
|----------|--------|-------------|
| TTBootInit | $010C | Boot-time initialization |
| TextStartup | $020C | Application startup (no-op) |
| TextShutDown | $030C | Application shutdown (no-op) |
| TextVersion | $040C | Get version number |
| TextReset | $050C | Reset to defaults |
| TextStatus | $060C | Get tool status |

### Global Parameters

| Function | Number | Description |
|----------|--------|-------------|
| SetInputGlobals | $090C | Set input AND/OR masks |
| SetOutputGlobals | $0A0C | Set output AND/OR masks |
| SetErrorGlobals | $0B0C | Set error AND/OR masks |
| GetInputGlobals | $0C0C | Get input AND/OR masks |
| GetOutputGlobals | $0D0C | Get output AND/OR masks |
| GetErrorGlobals | $0E0C | Get error AND/OR masks |

### Device Configuration

| Function | Number | Description |
|----------|--------|-------------|
| SetInputDevice | $0F0C | Set input device type/location |
| SetOutputDevice | $100C | Set output device type/location |
| SetErrorDevice | $110C | Set error device type/location |
| GetInputDevice | $120C | Get input device type/location |
| GetOutputDevice | $130C | Get output device type/location |
| GetErrorDevice | $140C | Get error device type/location |

### Device Control

| Function | Number | Description |
|----------|--------|-------------|
| InitTextDev | $150C | Initialize a text device |
| TextDeviceControl | $160C | Send control code to device |
| TextDeviceStatus | $170C | Get device status |

### Output Operations

| Function | Number | Description |
|----------|--------|-------------|
| WriteChar | $180C | Write character to output |
| ErrWriteChar | $190C | Write character to error |
| WriteLine | $1A0C | Write line with CR/LF |
| ErrWriteLine | $1B0C | Write line to error |
| WriteString | $1C0C | Write Pascal string |
| ErrWriteString | $1D0C | Write string to error |
| WriteBlock | $1E0C | Write block of bytes |
| ErrWriteBlock | $1F0C | Write block to error |
| WriteCString | $200C | Write C (null-terminated) string |
| ErrWriteCString | $210C | Write C string to error |

### Input Operations

| Function | Number | Description |
|----------|--------|-------------|
| ReadChar | $220C | Read character from input |
| ReadBlock | $230C | Read block of bytes |
| ReadLine | $240C | Read line until EOL |

## Function Details

### SetInputGlobals ($090C)

```
Input:  Stack - AND mask (word)
              - OR mask (word)
Output: Accumulator - Error code
```

Sets the character masking parameters for input. All input characters are processed as:
```
result = (char AND mask) OR mask
```

### SetInputDevice ($0F0C)

```
Input:  Stack - Device type (word): 0=BASIC, 1=Pascal, 2=RAM
              - Device location (long): slot# or address
Output: Accumulator - Error code
```

Sets the input device. For BASIC/Pascal devices, location is slot number (1-7). For RAM-based drivers, location is the driver's 24-bit address.

### InitTextDev ($150C)

```
Input:  Stack - Device index (word): 0=input, 1=output, 2=error
Output: Accumulator - Error code
```

Initializes the specified text device. For BASIC devices, sets the I/O hooks (KSW/CSW). For Pascal devices, calls the device init entry point.

### WriteChar ($180C)

```
Input:  Stack - Character (word, low byte used)
Output: Accumulator - Error code
```

Writes a single character to the output device after applying AND/OR masks.

### WriteLine ($1A0C)

```
Input:  Stack - String pointer (long) - Pascal string
Output: Accumulator - Error code
```

Writes a Pascal string followed by CR ($0D). For Pascal devices, also sends LF ($0A).

### WriteString ($1C0C)

```
Input:  Stack - String pointer (long) - Pascal string
Output: Accumulator - Error code
```

Writes a Pascal string (length byte + characters) without appending CR/LF.

### WriteBlock ($1E0C)

```
Input:  Stack - Buffer pointer (long)
              - Offset (word)
              - Count (word)
Output: Accumulator - Error code
```

Writes a block of bytes from buffer+offset, count bytes.

### WriteCString ($200C)

```
Input:  Stack - String pointer (long) - null-terminated
Output: Accumulator - Error code
```

Writes a C-style null-terminated string.

### ReadChar ($220C)

```
Input:  Stack - Echo flag (word): 1=echo to output
Output: Stack - Character (word)
        Accumulator - Error code
```

Reads a character from the input device. If echo is enabled, also writes to output.

### ReadLine ($240C)

```
Input:  Stack - Buffer pointer (long)
              - Max count (word)
              - EOL character (word)
              - Echo flag (word)
Output: Stack - Characters received (word)
        Accumulator - Error code
```

Reads characters until EOL character received or max count reached.

## Data Structures

### Text Tool Variables (Bank $E1)

| Address | Size | Name | Description |
|---------|------|------|-------------|
| $E115AA | 1 | ANDin | Input AND mask |
| $E115AB | 1 | ORin | Input OR mask |
| $E115AC | 1 | ANDout | Output AND mask |
| $E115AD | 1 | ORout | Output OR mask |
| $E115AE | 1 | ANDerr | Error AND mask |
| $E115AF | 1 | ORerr | Error OR mask |
| $E115B0 | 3 | DevType | Device types (3 bytes) |
| $E115B3 | 4 | InDevPtr | Input device pointer |
| $E115B7 | 4 | OutDevPt | Output device pointer |
| $E115BB | 4 | ErrDevPt | Error device pointer |
| $E115BF | 4 | ErrHook | Error output hook |

### BASIC I/O Hooks (Bank 0)

| Address | Name | Description |
|---------|------|-------------|
| $0036 | CSW | Character output hook |
| $0038 | KSW | Character input hook |

### Pascal Device Entry Points

For slot $Cn:

| Offset | Address | Purpose |
|--------|---------|---------|
| $0D | $Cn0D | Init |
| $0E | $Cn0E | Read |
| $0F | $Cn0F | Write |
| $10 | $Cn10 | Status |
| $11 | $Cn11 | Option flags |
| $12 | $Cn12 | Control |

Pascal signature bytes: $18 at offset 5, $38 at offset 7.

### RAM Driver Entry Points

RAM-based drivers have entry points at fixed offsets from base:

| Offset | Purpose |
|--------|---------|
| $00 | Init |
| $03 | Read |
| $06 | Write |
| $09 | Status |
| $0C | Control |

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $0000 | noError | No error |
| $0C01 | IllegalDeviceError | Invalid device number |

## Usage Examples

### Basic Character Output

```asm
; Write a character to output
        PushWord #'A'
        _WriteChar
        BCS @error

; Write to error device instead
        PushWord #'E'
        _ErrWriteChar
```

### Writing Strings

```asm
; Write a Pascal string
        PushLong #MyString
        _WriteString

; Write with newline
        PushLong #MyString
        _WriteLine

MyString:
        DC.B 12, "Hello World!"
```

### Setting Up a Pascal Device

```asm
; Set output to Pascal device in slot 3
        PushWord #1             ; Pascal type
        PushLong #3             ; Slot 3
        _SetOutputDevice

; Initialize it
        PushWord #1             ; Output device
        _InitTextDev
```

### Reading Input

```asm
; Read a character with echo
        PushWord #0             ; Space for result
        PushWord #1             ; Echo = true
        _ReadChar
        PullWord TheChar

; Read a line
        PushWord #0             ; Space for count
        PushLong #Buffer        ; Buffer pointer
        PushWord #80            ; Max 80 chars
        PushWord #$0D           ; EOL = CR
        PushWord #1             ; Echo = true
        _ReadLine
        PullWord CharsRead
```

### Using Character Masks

```asm
; Set output to strip high bit and force uppercase
        PushWord #$DF           ; AND mask (clear bit 5 for uppercase)
        PushWord #$00           ; OR mask
        _SetOutputGlobals
```

## Cross-References

### Calls Made (External)

| Target | Purpose |
|--------|---------|
| Slot Arbiter ($E10208) | Slot configuration |
| FWEntry | Firmware dispatch |
| RDKEY ($FD0C) | BASIC character input |
| COUT ($FDED) | BASIC character output |

### Tools That Use Text Tools

- Desk Manager ($05) - CDA text output
- LineEdit ($14) - Text input
- TextEdit ($22) - Text editing
- All console applications

---
*Documentation Version: 2.0*
