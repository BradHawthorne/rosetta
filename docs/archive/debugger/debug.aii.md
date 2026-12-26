# debug.aii - GSBug Main Debugger Source

## Overview

`debug.aii` is the primary source file for GSBug, the Apple IIGS system-level machine language debugger. At 19,278 lines (25,147 in the annotated version), it contains the complete debugger implementation: interrupt entry points, user interface, all commands, expression evaluation, trace engine, I/O drivers, and data tables. The file is organized into 16 TITLE sections, each corresponding to a major functional subsystem.

GSBug provides full interactive debugging of 65816 code, including breakpoints, single-step tracing, memory inspection, disassembly, mini-assembly, tool/OS call interception, and expression evaluation with register references.

## Revision History

| Year | Author | Contribution |
|------|--------|--------------|
| 1986 | Pete Rowe | Initial development |
| 1988 | Joe Bo | Enhancements |
| 1989-90 | Mensch | Updates |
| 1990+ | David A. Lyons (DAL) | Real-time trace windows, Ctrl-OA-Esc interrupt, GLUE sniffer, conditional breaks |
| 1993 | Jim Murphy | System 6.0/6.0.1 updates |

## Build Configurations

The file supports three build targets controlled by the `ThisIsRam` conditional variable:

| `ThisIsRam` | Target | Description |
|-------------|--------|-------------|
| 0 | `debug.rom` | ROM-resident version at $F80000 |
| 1 | `debug.init` | System 6 init file (type $B6), loaded at boot |
| 2 | `debug` | Standalone RAM-loaded debugger |

Additional feature flags:

| Variable | Value | Meaning |
|----------|-------|---------|
| `SpongeBoy` | 1 | System 6.0 features enabled |
| `SpongeMan` | 1 | System 6.0.1 features enabled (request breaks, etc.) |

## File Structure

### Section 1: Header (Lines 1-506)

Copyright notice (1986-93 Apple Computer, Inc.), revision history, forward declarations, and import/export lists. Key revisions documented include the addition of real-time trace windows, the Ctrl-Open Apple-Esc interrupt mechanism, GLUE sniffer for Pascal/C language glue detection, conditional breakpoints, and System 6.0/6.0.1 updates.

### Section 2: DEBUG816.SRC - Main Entry and Interrupt Handling (Lines 507-2920)

The core of the debugger: interrupt vectors, the main loop, and initialization.

**Entry Points:**

| Entry | Purpose |
|-------|---------|
| `NMIentry` | Non-Maskable Interrupt handler - invokes SaveReg, enters debugger |
| `BRKentry` | BRK instruction ($00) handler - primary breakpoint mechanism |
| `COPentry` | COP instruction handler - alternate break vector |
| Tool break entry | Intercepts toolbox calls by patching the tool dispatch table |
| OS break entry | Intercepts GS/OS calls |
| Request break entry | Intercepts Desk Manager requests (System 6.0.1, SpongeMan) |

**Main Loop (DEBUG1):**
1. Display register state at top of screen
2. Prompt for user input
3. Parse command
4. Dispatch to handler
5. Return to step 1

**SWAP Routine:**
Exchanges text page 1 (the user's screen) with text page 2 (the debugger's screen) in bank $E1. This is a 1KB memory swap ($E10400-$E107FF vs $E10800-$E10BFF) that allows the debugger to maintain its own display while preserving the user's screen contents.

**GLUE Sniffer:**
Detects Pascal and C language glue patterns surrounding tool calls, allowing GSBug to correctly display the tool name and parameters even when the tool dispatch is wrapped in high-level language calling conventions.

**InRT Flag:**
The real-time mode flag. When set, the user's code executes at full speed with periodic screen updates, rather than single-stepping each instruction.

### Section 3: UIR1 - User Input Routine (Lines 2921-5631)

The command line editor, originally written by Lou Infeld (11/26/84). Provides a full-featured line editor within the debugger's text screen.

**Features:**
- Full cursor-based line editing (insert, delete, backspace)
- Arrow key navigation
- Open-Apple keyboard shortcuts
- Command history recall
- Both 40-column and 80-column support (via TEXTMODE flag)

**Key Routines:**

| Routine | Purpose |
|---------|---------|
| `GETKEY` | Poll keyboard via $C000 soft switch |
| `KBDIN` | Read key with $C010 strobe (acknowledges keypress) |

**Screen Management:**
- Register display formatting at the top of the debug screen
- DUMP mode: hex/ASCII memory display showing 8 or 16 bytes per line (depending on 40/80 column mode)
- Transition management for entering/exiting real-time execution mode

### Section 4: COMMANDS2 - Command Implementations (Lines 5632-9232)

All user-accessible debugger commands:

**Tool/OS/Request Information:**

| Command | Function |
|---------|----------|
| `TOOL` | Display tool call info by name or number |
| `OS` | Display GS/OS call info by name or number |
| `REQ` | Display Desk Manager request info by name or number |

**Break Commands:**

| Command | Function |
|---------|----------|
| `TB` | Set tool break (patches tool dispatch vector) |
| `OB` | Set OS break (patches GS/OS dispatch) |
| `RB` | Set request break (patches Desk Manager dispatch) |
| `BP` | Set/clear address breakpoint (up to 16; replaces byte with BRK $00) |
| `SetIf` | Add conditional expression to breakpoint (e.g., "A>X") |

**Memory Commands:**

| Command | Function |
|---------|----------|
| `M` | Display/modify memory (hex dump with bank:addr navigation) |
| `F` | Fill memory range with value |
| `C` | Compare two memory ranges |
| `T` | Transfer (move/copy) memory block |
| `S` | Search memory for byte pattern |

**Execution Commands:**

| Command | Function |
|---------|----------|
| `G` | Go - continue execution from current PC |
| `Step` | Step into (follows JSR/JSL) or step over |

**Other Commands:**

| Command | Function |
|---------|----------|
| `A` | Mini-assembler entry |
| `L` | List/disassemble instructions |
| `W` | Window trace (real-time trace with display window) |
| `P8` | ProDOS 8 memory access mode |
| `CSAVE` | Save debugger config to GSBug.Setup file (type $5A, aux $0005) |
| `CLOAD` | Load debugger config from GSBug.Setup file |

### Section 5: TRACE - Single-Step Engine (Lines 9233-9924)

The trace mechanism implements single-stepping by dynamically inserting and removing BRK instructions.

**Key Routines:**

| Routine | Purpose |
|---------|---------|
| `RECREATE` | Rebuild trace display from saved execution history |

**Trace Modes:**
- **Single-step**: Decode instruction length, place BRK after, execute one instruction, re-enter debugger
- **Step-over**: Detect JSR/JSL at current PC, place temporary BRK after the subroutine call instruction
- **Real-time trace**: Full-speed execution with periodic screen updates showing current position

**Branch Handling:**
For conditional branches, the trace engine calculates both the fall-through address and the branch target address, placing temporary BRKs at both locations to catch whichever path is taken.

**Trace Display:**
Shows the register state and disassembly at each step, building a scrolling history of execution.

### Section 6: INTERPRET - Expression Interpreter (Lines 9925-10971)

A recursive descent parser for evaluating address and value expressions entered by the user.

**Number Formats:**
- Hex (default): `1A2B`
- Decimal: `#1234`
- Binary: `%10110011`

**Register Names as Terms:**
`A`, `X`, `Y`, `S`, `D`, `B`, `K`, `PC` - these resolve to their current saved values.

**Operators:**
`+`, `-`, `*`, `/` (basic integer arithmetic)

**Grouping:**
Parentheses `()` for controlling evaluation order.

**Result Storage:**
Results are placed in `AL`/`AH`/`AB`/`T1` providing a full 32-bit result value.

This interpreter is used by all commands that accept addresses or values as arguments.

### Section 7: EXECUTE - Expression Execution Engine (Lines 10972-11167)

Companion to the INTERPRET section, handling the actual execution of parsed expression operations.

**Key Routines:**

| Routine | Purpose |
|---------|---------|
| `ExecOp` | Execute operation: handles BRL ($82), branches, and other opcodes within expressions |

**Storage:**
- `XOPRL` - Expression operand low byte
- `XOPRH` - Expression operand high byte
- `XOPRB` - Expression operand bank byte

Includes sign-extension logic for relative branch address calculations.

### Section 8: MISC1 - Utilities (Lines 11168-11472)

Basic utility routines:
- `UPSHIFT`: Convert lowercase characters to uppercase
- String comparison functions
- Character classification (letter, digit, hex digit, etc.)
- Error message display

### Section 9: MISC2 - More Utilities (Lines 11473-12246)

Memory access and conversion utilities:

| Routine | Purpose |
|---------|---------|
| `GetByte` | Read byte from any bank via long addressing |
| `PutByte` | Write byte to any bank via long addressing |
| `GetPath` | Parse a GS/OS pathname from the command line |

Also includes hex/decimal output helpers, address arithmetic, and stack display routines.

### Section 10: MISC3 - Additional Utilities (Lines 12247-12718)

Display formatting utilities:
- Character output with position tracking
- Screen bounds checking
- Newline handling
- Display column management

### Section 11: OUTPUT1 - Display Output (Lines 12719-13296)

Core output routines for formatted display:

| Routine | Purpose |
|---------|---------|
| `PRHEX` | Print one hex byte (2 digits) |
| `PRHEX16` | Print 16-bit hex word (4 digits) |
| `PRHEX24` | Print 24-bit hex long (6 digits) |
| `PRDEC` | Print decimal number |
| `PrintAddr` | Print address in bank:offset format (BB/HHHH) |
| `PRBLNK` | Output a space character |
| `PRASC` | Print ASCII character, or '.' for non-printable |
| `PRCHR` / `COUT` | Character output with scrolling and cursor management |

### Section 12: OUTPUT2 - Register and Disassembly Display (Lines 13297-14371)

**Register Display (ShowRegs):**
Formats and displays the full register line:
```
A=xxxx X=xxxx Y=xxxx S=xxxx D=xxxx B=xx P=xx K=xx PC=xxxxxx e=x M=xx Q=xx
```

**Disassembly Engine:**
Complete 65816 instruction decoder supporting all 24 addressing modes:
- Opcode lookup via OPMODE table
- Addressing mode determines operand size and display format
- Operand bytes fetched via GetByte (long addressing)
- Mnemonic lookup via MTEFIL tables

| Routine | Purpose |
|---------|---------|
| `ShowByte` | Display a memory byte in hex + ASCII format |

### Section 13: OUTPUT3 - Screen Management (Lines 14372-14657)

Screen-level operations:

| Routine | Purpose |
|---------|---------|
| `NEWTEXT` | Clear the debug screen |
| `SAVECUR` | Save current cursor position |
| `RESTORECUR` | Restore saved cursor position |
| `RESTOREdis` | Restore disassembly display state |

### Section 14: HELP.TEXT - Online Help (Lines 14658-15082)

Help text stored in a compressed format to save memory:
- Bytes with MSB set ($80-$FF): ASCII character (subtract $80 for actual character)
- Bytes with MSB clear ($00-$7F): Count of spaces to output

**Help Screens:**

| Label | Content |
|-------|---------|
| `HELPdmp` | Dump screen help (memory display mode key reference) |
| `HELPtrc` | Trace screen help (trace mode key reference) |
| `HELPcmd` | Command reference (all debugger commands with syntax) |

### Section 15: IO.DRIVERS - Low-Level I/O (Lines 15083-15785)

Custom I/O drivers that bypass the firmware Monitor, allowing GSBug to function even when the system is in an unstable state.

**Keyboard Input:**

| Routine | Purpose |
|---------|---------|
| `KBDIN` | Poll keyboard at $C000, strobe at $C010 |

**Screen Output:**

| Routine | Purpose |
|---------|---------|
| `COUT_DBG` | Write character directly to text page memory |
| `SCROLL` | Scroll the debug screen up one line |

**Text Page Layout:**
- Text page 2 resides at bank $E1, addresses $0800-$0BFF
- 80-column mode uses interleaved main/aux memory writes
- Apple II screen memory is non-contiguous (base address lookup required)

### Section 16: TABLES1 - Data Tables (Lines 15786-16609)

**CONFIG Block** (persisted by CSAVE/CLOAD):

| Table | Size | Purpose |
|-------|------|---------|
| `BPActiveTable` | 16 bytes | Breakpoint flags: bit 7 = active, bit 6 = conditional |
| `BPAddrLow` | 16 bytes | Breakpoint address low bytes |
| `BPAddrHigh` | 16 bytes | Breakpoint address high bytes |
| `BPAddrBank` | 16 bytes | Breakpoint address bank bytes |
| `BPSaveTable` | 16 bytes | Original bytes replaced by BRK at each breakpoint |
| Tool/OS/Request break tables | variable | Saved dispatch vectors for tool/OS/request breaks |

**Instruction Decode Tables:**

| Table | Purpose |
|-------|---------|
| `MODELEN` | Instruction length by addressing mode (1-4 bytes) |
| `OPMODE` | Addressing mode for each of 256 opcodes (index by opcode) |

**Screen Address Tables:**

| Table | Purpose |
|-------|---------|
| `BASLA` | Screen base address low byte by row (Apple II memory layout) |
| `BASLB` | Screen base address high byte by row |

### Section 17: TABLES2 - More Tables (Lines 16610-19278)

**Mnemonic Tables:**

| Table | Purpose |
|-------|---------|
| `MTEFIL1` | First character of mnemonic for each opcode |
| `MTEFIL2` | Second character of mnemonic for each opcode |
| `MTEFIL3` | Third character of mnemonic for each opcode |

Each table contains 256 entries (one per opcode), forming the three-character mnemonic when combined (e.g., opcode $A9: 'L', 'D', 'A' = LDA).

**Command Dispatch Table:**
Maps command name strings to handler routine addresses. Used by the main loop parser to dispatch user commands to the correct implementation in COMMANDS2.

**Additional Data:**
- Expression operator tables
- `InputBuffer` and other working data areas
- Version string
- `EndP` and `END` assembly directives

## Key Algorithms

### Breakpoint Mechanism (Address Breaks)

```
Set breakpoint:
  1. Save the original byte at target address (into BPSaveTable)
  2. Write BRK opcode ($00) to target address
  3. Record address in BPAddrLow/High/Bank, set bit 7 in BPActiveTable

When BRK executes:
  1. CPU vectors to BRKentry
  2. SaveReg preserves complete CPU state
  3. Debugger identifies which breakpoint was hit
  4. If conditional (bit 6 set): evaluate condition, skip if not met

Continue execution (G command):
  1. Restore original byte at breakpoint address
  2. Single-step past the restored instruction
  3. Re-insert BRK opcode
  4. RestoreReg and resume full-speed execution
```

### Tool Break Mechanism

```
Set tool break:
  1. Look up tool number in dispatch vector table
  2. Save original dispatch vector entry
  3. Replace with pointer to debugger's tool break handler

When tool is called:
  1. Dispatch goes to debugger's handler instead
  2. Handler enters debugger, displays tool name and number
  3. User can inspect parameters on stack

Continue:
  1. Restore original dispatch vector
  2. Execute the original tool call
  3. Optionally re-arm the break
```

### Single-Step Trace

```
  1. Read opcode at current PC
  2. Look up addressing mode in OPMODE table
  3. Look up instruction length in MODELEN table
  4. Calculate next sequential address: PC + instruction_length
  5. For conditional branches:
     a. Calculate branch target (PC + 2 + signed_offset)
     b. Place temporary BRK at both next address AND branch target
  6. For unconditional transfers (JMP, JSR, RTS, RTI, BRA, BRL):
     a. Calculate actual target
     b. Place temporary BRK at target only
  7. For all other instructions:
     a. Place temporary BRK at next sequential address
  8. RestoreReg - restore CPU state
  9. Execute the one instruction
  10. BRK fires at next address - re-enter debugger
  11. Remove temporary BRK(s), restore original bytes
  12. Update trace display with new state
```

### Text Page Swap (SWAP)

```
  1. Allocate 1KB temp buffer
  2. Copy debugger's text page 2 ($E10800-$E10BFF) to temp
  3. Copy user's text page 1 ($E10400-$E107FF) to page 2
  4. Copy temp buffer to page 1
  5. Switch hardware to display page 1
  Result: User sees their screen; debugger's screen preserved in page 2

  On re-entering debugger: reverse the swap
```

## Direct Page Layout

From `equates.i`, the debugger's direct page stores the saved CPU state:

```
Offset  Name    Size    Description
------  ----    ----    -----------
$00     PCL     1       Program counter low byte
$01     PCH     1       Program counter high byte
$02     PCK     1       Program bank register (K)
$03     BASL    1       Screen base address low
$04     T1      1       Temporary 1
$05     T2      1       Temporary 2
$06     T3      1       Temporary 3
$07     T4      1       Temporary 4
$08     T5      1       Temporary 5
$09     T6      1       Temporary 6
$0A     AR      2       Accumulator (16-bit, low/high)
$0C     XR      2       X register (16-bit)
$0E     YR      2       Y register (16-bit)
$10     PR      1       Processor status register (P)
$11     SR      3       Stack pointer (padded for [d] addressing)
$14     eR      1       Emulation flag (bit 7 = emulation mode)
$15     DR      3       Direct page register (padded for [d] addressing)
$18     BR      1       Data bank register (B)
$19     MR      1       Machine state ($C068 value)
$1A     QR      1       CYA/SHADOW register composite
```

The padding on SR and DR allows the use of 65816 `[d]` (direct page indirect long) addressing to access these as pointers.

## Cross-References

| File | Relationship |
|------|-------------|
| `equates.i` | Included - direct page layout and system constants |
| `saverest.macros` | Included - SaveReg/RestoreReg CPU state preservation macros |
| `dsect.macros` | Included - DSect offset calculation macros |
| `toolnames.aii` | Linked - tool call name/number lookup tables |
| `dosnames.aii` | Linked - GS/OS call name/number lookup tables |
| `requestnames.aii` | Linked - Desk Manager request name/number lookup tables |
| `history.aii` | Linked - execution history recording to file |
| `misc.aii` | Linked - GetHex32, GetDec32, SkipSpace utility routines |

## 65816 Addressing Modes

The disassembler and trace engine support all 24 addressing modes of the 65816:

| Mode | Syntax | Example |
|------|--------|---------|
| Implied | - | `CLC` |
| Immediate (8-bit) | `#$xx` | `LDA #$42` |
| Immediate (16-bit) | `#$xxxx` | `LDA #$1234` |
| Absolute | `$xxxx` | `LDA $2000` |
| Absolute Long | `$xxxxxx` | `LDA $E10400` |
| Direct Page | `$xx` | `LDA $10` |
| Absolute,X | `$xxxx,X` | `LDA $2000,X` |
| Absolute Long,X | `$xxxxxx,X` | `LDA $E10000,X` |
| Absolute,Y | `$xxxx,Y` | `LDA $2000,Y` |
| Direct Page,X | `$xx,X` | `LDA $10,X` |
| Direct Page,Y | `$xx,Y` | `LDX $10,Y` |
| (Direct Page) | `($xx)` | `LDA ($10)` |
| [Direct Page] | `[$xx]` | `LDA [$10]` |
| (Direct,X) | `($xx,X)` | `LDA ($10,X)` |
| (Direct),Y | `($xx),Y` | `LDA ($10),Y` |
| [Direct],Y | `[$xx],Y` | `LDA [$10],Y` |
| (Absolute) | `($xxxx)` | `JMP ($2000)` |
| [Absolute] | `[$xxxx]` | `JML [$2000]` |
| (Absolute,X) | `($xxxx,X)` | `JSR ($2000,X)` |
| Relative (8-bit) | `$xx` | `BEQ $FE` |
| Relative Long (16-bit) | `$xxxx` | `BRL $1000` |
| Stack Relative | `$xx,S` | `LDA $03,S` |
| (Stack Relative),Y | `($xx,S),Y` | `LDA ($03,S),Y` |
| Block Move | `$xx,$xx` | `MVN $00,$E1` |

## Notes

- The file is entirely 65816 assembly language, assembled with AsmIIGS
- The debugger runs in native 65816 mode with 16-bit accumulator and index registers where appropriate
- All memory access uses long (24-bit) addressing to reach any bank, enabling debugging of code anywhere in the 16MB address space
- The I/O drivers are independent of the firmware Monitor, making GSBug functional even when system firmware is corrupted
- The CONFIG block saved by CSAVE preserves the complete breakpoint and tool break configuration across sessions
- Help text uses a simple compression scheme (high-bit ASCII + space-count encoding) to minimize memory footprint
- The expression interpreter supports register names as first-class terms, allowing expressions like `PC+10` or `A*2`
