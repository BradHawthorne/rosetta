# Debugger (GSBug) - Apple IIGS System Debugger

## Overview

The Debugger directory contains the source code for **GSBug**, the Apple IIGS system-level machine language debugger. GSBug provides interactive debugging of 65816 code with breakpoints, single-stepping, trace recording, memory/register display, disassembly, and mini-assembly capabilities.

GSBug was developed by several engineers including Don Marsh and Steven Glass (original Cortland debugger), with significant enhancements by David A. Lyons (DAL) and Jeff McBride (JCM) for System 6.0 and 6.0.1.

## Architecture

### Build Targets

GSBug can be built in three configurations controlled by the `ThisIsRam` conditional:

| Target | `ThisIsRam` | Description |
|--------|-------------|-------------|
| `debug.init` | 1 | System 6 init-file version (type $B6), loaded at boot |
| `debug` | 2 | RAM-loaded standalone debugger |
| `debug.rom` | 0 | ROM-resident version at $F80000 |

Additionally, `SpongeBoy` and `SpongeMan` conditionals enable System 6.0 and 6.0.1 specific features respectively.

### CPU State Management

The debugger must perfectly save and restore the complete 65816 CPU state when entering/exiting debug mode. This includes:

- **Program Counter**: PCL, PCH, PCK (24-bit)
- **Registers**: A (16-bit), X (16-bit), Y (16-bit)
- **Processor State**: P (status), e (emulation flag), D (direct page), B (data bank), S (stack pointer)
- **Hardware State**: M (machine state register), Q (CYA speed + SHADOW register composite)
- **Character Set**: ALTCHR state preserved

The `SaveReg` and `RestoreReg` macros (in `saverest.macros`) handle this state preservation, including switching to the debugger's own direct page and stack.

### Direct Page Layout

The debugger uses its own direct page (defined in `equates.i`) with register storage at fixed offsets:

```
$00-$02: PCL/PCH/PCK - Program counter
$03:     BASL - Screen base address
$04-$09: T1-T6 - Temporary storage
$0A-$0B: AR - Accumulator (16-bit)
$0C-$0D: XR - X register
$0E-$0F: YR - Y register
$10:     PR - Processor status
$11-$13: SR - Stack pointer (with padding for [d] access)
$14:     eR - Emulation flag (MSB)
$15-$17: DR - Direct page register (with padding)
$18:     BR - Data bank
$19:     MR - Machine state
$1A:     QR - CYA/SHADOW composite
```

### Memory Layout

- **Bank $E1**: Persistent debugger storage (IRQ register save area, hardware soft switches, system state)
- **Debug screen**: Text page 2 at $E10400-$E107FF (40x24 or 80x24)
- **Input/Output**: Custom I/O drivers for text page manipulation independent of the firmware Monitor

## Source Files

### Main Source (19,278 lines)

| File | Lines | Description |
|------|-------|-------------|
| `debug.aii` | 19,278 | Complete debugger: entry points, interrupt handling, user interface, commands, trace, expression interpreter, I/O drivers, tables |

The main file contains 16 TITLE sections:
1. **DEBUG816.SRC** - Main entry, NMI/BRK/COP interrupt handlers, initialization
2. **UIR1** - User interface: command line input, screen management
3. **COMMANDS2** - All debugger commands (breakpoints, memory, registers, etc.)
4. **TRACE** - Single-step trace with instruction decode
5. **INTERPRET** - Expression interpreter for address/value parsing
6. **EXECUTE** - Expression execution engine
7. **MISC1** - Miscellaneous utilities
8. **MISC2** - More utilities (string handling, number conversion)
9. **MISC3** - Additional utilities
10. **OUTPUT1** - Display output routines (hex, decimal, addresses)
11. **OUTPUT2** - More display (register display, disassembly output)
12. **OUTPUT3** - Screen/cursor management
13. **HELP.TEXT** - Online help text strings
14. **IO.DRIVERS** - Low-level I/O (keyboard, screen, text page access)
15. **TABLES1** - Opcode tables, addressing mode tables
16. **TABLES2** - Mnemonic strings, command dispatch tables

### Support Files

| File | Lines | Description |
|------|-------|-------------|
| `toolnames.aii` | 3,606 | Tool call name/number lookup (all 35+ tool sets) |
| `history.aii` | 976 | Execution history recording to file (28-byte entries) |
| `dosnames.aii` | 574 | GS/OS call name/number lookup |
| `requestnames.aii` | 593 | Desk Manager request name/number lookup |
| `misc.aii` | 224 | GetHex32, GetDec32, SkipSpace utility routines |

### Include Files

| File | Lines | Description |
|------|-------|-------------|
| `equates.i` | 157 | Direct page layout, bank $E1 addresses, screen constants |
| `dsect.macros` | 143 | DSect/DefineStack/BYTE/WORD/LONG/BLOCK offset macros |
| `saverest.macros` | 183 | SaveReg/RestoreReg CPU state preservation macros |

### Build Scripts

| File | Lines | Description |
|------|-------|-------------|
| `makefile` | 38 | Master build for `debug.init` (System 6 version) |
| `debug.make` | 16 | Build for standalone RAM `debug` |
| `debug.rom.make` | 18 | Build for ROM-resident `debug.rom` |

## Key Features

### Debugger Commands
- **Breakpoints**: Set/clear/list (BRK, COP vectors)
- **Memory**: Display, modify, search, compare, move, fill
- **Registers**: Display/modify all 65816 registers
- **Trace**: Single-step with full state display
- **Disassembly**: Full 65816 instruction decode with symbolic names
- **Mini-assembler**: Enter instructions by mnemonic
- **Tool/OS breaks**: Break on specific toolbox or GS/OS calls by name or number
- **History**: Record execution trace to file (28-byte entries: 3 PC + 8 instruction + 17 registers)
- **Expression evaluator**: Hex, decimal, binary arithmetic with register references

### Interrupt Handling
GSBug hooks NMI, BRK, and COP vectors. On entry:
1. `SaveReg` preserves complete CPU state
2. Switches to debugger direct page and stack
3. Sets fast processor speed
4. Activates debug text screen
5. Displays registers and disassembly at break point

### I/O Independence
The debugger implements its own text I/O routines that directly manipulate text page memory, independent of the firmware Monitor. This allows debugging code that may have corrupted the Monitor's state.

## Build Dependencies

```
debug.aii ──────┐
toolnames.aii ──┤
dosnames.aii ───┤──→ LinkIIGS ──→ debug.init / debug / debug.rom
requestnames.aii┤
history.aii ────┤
misc.aii ───────┘

Include chain:
  equates.i ←── debug.aii, misc.aii, history.aii
  dsect.macros ←── debug.aii, toolnames.aii, dosnames.aii, requestnames.aii
  saverest.macros ←── debug.aii
```

## Historical Notes

- The debugger was originally called "Cortland Debugger" (Cortland was the Apple IIGS codename)
- Version progression: 1.0 → 1.1 → 1.5 → 1.6 → 1.7dx (System 6.0.1)
- `SpongeBoy` = System 6.0 codename, `SpongeMan` = System 6.0.1 codename
- The `requestnames.aii` file was added for System 6.0.1 (GSBug 1.7dx)
- David A. Lyons (DAL) made extensive updates for System 5.0.3 through 6.0.1
- Jeff McBride (JCM) contributed System 6.0.1 additions
