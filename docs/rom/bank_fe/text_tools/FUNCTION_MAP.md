# Text Tools Function Map (Tool #12/$0C)

| Property | Value |
|----------|-------|
| Component | Text Tools Function Map (Tool #12/$0C) |
| Tool Number | $0C (12) |
| Address Range | $FEA200 - $FEA9FF |
| Size | 2,048 bytes |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/TEXT.TOOLS/` |


Source: `GSToolbox/TEXT.TOOLS/`
Tool Number: $0C (12)
Version: 3.0

## Text Tools Call Table

### Initialization ($01-$08)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 1 | $010C | TextBootInit | Boot-time initialization |
| 2 | $020C | TextStartUp | Application startup (no-op) |
| 3 | $030C | TextShutDown | Application shutdown (no-op) |
| 4 | $040C | TextVersion | Get version ($0300) |
| 5 | $050C | TextStatus | Check if active ($FFFF) |
| 6 | $060C | TextReset | Reset to defaults |
| 7 | $070C | (spare) | Not implemented |
| 8 | $080C | (spare) | Not implemented |

### Global Parameters ($09-$0E)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 9 | $090C | SetInGlobals | Set input AND/OR masks |
| 10 | $0A0C | SetOutGlobals | Set output AND/OR masks |
| 11 | $0B0C | SetErrGlobals | Set error AND/OR masks |
| 12 | $0C0C | GetInGlobals | Get input masks |
| 13 | $0D0C | GetOutGlobals | Get output masks |
| 14 | $0E0C | GetErrGlobals | Get error masks |

### Device Configuration ($0F-$14)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 15 | $0F0C | SetInputDevice | Set input device |
| 16 | $100C | SetOutputDevice | Set output device |
| 17 | $110C | SetErrorDevice | Set error device |
| 18 | $120C | GetInputDevice | Get current input device |
| 19 | $130C | GetOutputDevice | Get current output device |
| 20 | $140C | GetErrorDevice | Get current error device |

### Device Control ($15-$17)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 21 | $150C | InitTextDev | Initialize specified device |
| 22 | $160C | CtrlTextDev | Send control code |
| 23 | $170C | StatusTextDev | Get device status |

### Character I/O ($18-$19, $22)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 24 | $180C | WriteChar | Write char to output |
| 25 | $190C | ErrWriteChar | Write char to error |
| 34 | $220C | ReadChar | Read char from input |

### String I/O ($1A-$1D, $20-$21)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 26 | $1A0C | WriteLine | Write Pascal string + CR/LF |
| 27 | $1B0C | ErrWriteLine | Write to error + CR/LF |
| 28 | $1C0C | WriteString | Write Pascal string |
| 29 | $1D0C | ErrWriteString | Write string to error |
| 32 | $200C | WriteCString | Write C string |
| 33 | $210C | ErrWriteCString | Write C string to error |

### Block I/O ($1E-$1F, $23-$24)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 30 | $1E0C | TextWriteBlock | Write block to output |
| 31 | $1F0C | ErrWriteBlock | Write block to error |
| 35 | $230C | TextReadBlock | Read block from input |
| 36 | $240C | TextReadLine | Read line from input |

## Call Conventions

### SetInGlobals / SetOutGlobals / SetErrGlobals

```
Input:
  Push andMask (word) - AND mask for characters
  Push orMask (word) - OR mask for characters
```

### GetInGlobals / GetOutGlobals / GetErrGlobals

```
Input:
  Push result space (4 bytes)

Output:
  Pop orMask (word)
  Pop andMask (word)
```

### SetInputDevice / SetOutputDevice / SetErrorDevice

```
Input:
  Push deviceType (word) - 0=BASIC, 1=Pascal, 2=RAM
  Push location (word) - Slot number or RAM address
```

### GetInputDevice / GetOutputDevice / GetErrorDevice

```
Input:
  Push result space (4 bytes)

Output:
  Pop location (word)
  Pop deviceType (word)
```

### InitTextDev

```
Input:
  Push device (word) - 0=input, 1=output, 2=error
```

### CtrlTextDev

```
Input:
  Push device (word) - Device number
  Push ctrlCode (word) - Control code
```

### StatusTextDev

```
Input:
  Push result space (2 bytes)
  Push device (word) - Device number
  Push statCode (word) - Status code

Output:
  Pop status (word)
```

### WriteChar / ErrWriteChar

```
Input:
  Push char (word) - Character to write (low byte)
```

### ReadChar

```
Input:
  Push result space (2 bytes)
  Push echoFlag (word) - TRUE to echo to output

Output:
  Pop char (word) - Character read (low byte)
```

### WriteLine / ErrWriteLine

```
Input:
  Push strPtr (long) - Pascal string pointer

Output:
  String + CR/LF written
```

### WriteString / ErrWriteString

```
Input:
  Push strPtr (long) - Pascal string pointer
```

### WriteCString / ErrWriteCString

```
Input:
  Push cStrPtr (long) - C string pointer (null-terminated)
```

### TextWriteBlock / ErrWriteBlock

```
Input:
  Push ptr (long) - Buffer pointer
  Push offset (word) - Starting offset in buffer
  Push count (word) - Number of characters
```

### TextReadBlock

```
Input:
  Push result space (2 bytes)
  Push ptr (long) - Buffer pointer
  Push offset (word) - Starting offset
  Push count (word) - Max characters to read
  Push echoFlag (word) - TRUE to echo

Output:
  Pop rxCount (word) - Characters actually read
```

### TextReadLine

```
Input:
  Push result space (2 bytes)
  Push ptr (long) - Buffer pointer
  Push count (word) - Max characters
  Push eolChar (word) - End-of-line character
  Push echoFlag (word) - TRUE to echo

Output:
  Pop rxCount (word) - Characters read (including EOL)
```

## Notes

1. **Always active** - TextStatus returns $FFFF.

2. **StartUp/ShutDown** are no-ops.

3. **Default device** is BASIC slot 3 at boot.

4. **Default masks**: AND=$FF, OR=$80.

5. **High bit** is set by default (Apple II convention).

6. **Pascal strings** have length byte prefix.

7. **C strings** are null-terminated.

8. **Echo flag** causes input to appear on output.

## References

- GSToolbox/TEXT.TOOLS/
- Apple IIGS Toolbox Reference Volume 2