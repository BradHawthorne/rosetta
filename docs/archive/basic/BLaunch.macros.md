# BLaunch.macros

**File:** `BASIC.SYSTEM/BLaunch.macros` (226 lines)

**Purpose:** Macro library for BLaunch.aii providing ProDOS 8 MLI call wrappers, stack manipulation utilities, processor mode switching, and GS/OS Toolbox call macros. These macros abstract the calling conventions for both the 8-bit ProDOS interface and the 16-bit GS/OS toolbox.

---

## ProDOS 8 MLI Macros

All ProDOS 8 macros follow the standard calling convention:

```asm
JSR $BF00           ; Call MLI
DC.B command_code   ; Command number
DC.W parm_list      ; Pointer to parameter block
```

Each macro takes a parameter list address as its argument.

| Macro | Command Code | Purpose |
|-------|-------------|---------|
| `SETPREFIX` | `$C6` | Set the current pathname prefix |
| `GETPREFIX` | `$C7` | Get the current pathname prefix |
| `GETFILEINFO` | `$C4` | Get file information (type, size, dates) |
| `OPEN` | `$C8` | Open a file, returns reference number |
| `READ` | `$CA` | Read bytes from an open file |
| `CLOSE` | `$CC` | Close a file by reference number |

### Example Expansion

```asm
; OPEN my_parms
; expands to:
    JSR $BF00
    DC.B $C8
    DC.W my_parms
```

---

## General Purpose Macros

### String Macro

| Macro | Purpose |
|-------|---------|
| `str` | Emit a Pascal string (length byte followed by ASCII characters) |

Used to define inline pathname strings in the data section.

### Stack Manipulation

| Macro | Purpose | Addressing Modes |
|-------|---------|-----------------|
| `pushword` | Push a 16-bit value onto the stack | Immediate, direct page, absolute, indexed |
| `pushlong` | Push a 32-bit value onto the stack | Immediate, indirect, stack-relative |
| `pullword` | Pull a 16-bit value from the stack | Direct page, absolute |
| `pulllong` | Pull a 32-bit value from the stack | Direct page, absolute |

#### pushword Variants

- **Immediate:** `pushword #$1234` -- PEA $1234
- **Direct/Absolute:** `pushword addr` -- LDA addr / PHA (with appropriate width)
- **Indexed:** `pushword addr,X` -- LDA addr,X / PHA

#### pushlong Variants

- **Immediate:** `pushlong #$12345678` -- PEA high_word / PEA low_word
- **Indirect:** `pushlong [ptr]` -- LDY #2 / LDA [ptr],Y / PHA / LDA [ptr] / PHA
- **Stack-relative:** `pushlong offset,S` -- LDA offset+2,S / PHA / LDA offset,S / PHA

---

## Processor Mode Macros

These macros handle switching between the 65816's native and emulation modes, as required when transitioning between GS/OS toolbox calls and ProDOS 8 calls.

| Macro | Instructions | Purpose |
|-------|-------------|---------|
| `native` | `CLC` / `XCE` (+ optional REP) | Switch to 65816 native mode |
| `emulation` | `SEC` / `XCE` | Switch to 65C02 emulation mode |
| `long` | `REP #$30` | Set 16-bit accumulator and index registers |
| `short` | `SEP #$30` | Set 8-bit accumulator and index registers |

### native Macro Detail

The `native` macro clears carry then exchanges it with the emulation bit (XCE). An optional argument can specify a REP value to set register widths immediately:

```asm
; native
    CLC
    XCE

; native $30    (with long registers)
    CLC
    XCE
    REP #$30
```

### Mode Context

- **Native mode + long:** Required for GS/OS toolbox calls (_TLStartUp, _MMStartUp, etc.)
- **Emulation mode:** Required for ProDOS 8 MLI calls and BASIC.SYSTEM execution

---

## Toolbox Macros

All GS/OS toolbox macros use the standard tool call convention:

```asm
LDX #$ttnn       ; nn=tool_number, tt=function_number
JSL $E10000      ; Tool dispatcher
```

Parameters are passed on the stack (pushed before the call); results are returned on the stack.

| Macro | Tool Call | Purpose |
|-------|-----------|---------|
| `_TLStartUp` | `$0201` | Initialize the Tool Locator |
| `_TLShutDown` | `$0301` | Shut down the Tool Locator |
| `_TLTextMountVolume` | `$1201` | Display text-mode "insert disk" dialog |
| `_MessageCenter` | `$1501` | Send/receive messages (Finder communication) |
| `_MMStartUp` | `$0202` | Initialize the Memory Manager |
| `_MMShutDown` | `$0302` | Shut down the Memory Manager |
| `_NewHandle` | `$0902` | Allocate a memory handle |
| `_DisposeHandle` | `$1002` | Free a memory handle |

### Tool Number Encoding

The X register value encodes both the function and tool numbers:

```
LDX #$0902      ; Function $09 (NewHandle), Tool $02 (Memory Manager)
     ^^^^
     ||++-- Tool number (02 = Memory Manager)
     ++---- Function number (09 = NewHandle)
```

### Tool Dispatch

All calls go through `$E10000`, the system tool dispatcher, which looks up the tool's address in the tool pointer table and transfers control.

---

## Usage in BLaunch.aii

The macros are used in this sequence during normal execution:

1. `native` -- switch to native mode at entry
2. `_TLStartUp` -- initialize tools
3. `_MMStartUp` -- initialize memory
4. `pushword` / `pushlong` -- set up parameters
5. `_TLTextMountVolume` -- ensure disk is available
6. `_MessageCenter` -- get filename from Finder
7. `pulllong` / `pullword` -- retrieve results
8. `emulation` -- switch to emulation mode for ProDOS calls
9. `OPEN` / `READ` / `CLOSE` -- load BASIC.SYSTEM via MLI
10. `emulation` -- ensure emulation mode for JMP $2000
