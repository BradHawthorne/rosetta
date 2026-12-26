# MISC.MON.aii - Miscellaneous Monitor Bank $FF Routines

| Property | Value |
|----------|-------|
| Component | MISC.MON.aii - Miscellaneous Monitor Bank $FF Routines |
| Location | Bank $FF |
| Address Range | $FF7600 - $FFBFFF |
| Size | 18,944 bytes |


## Purpose

This file contains the miscellaneous utility routines for the Apple IIGS built-in monitor that execute in ROM bank `$FF`. It provides critical infrastructure services including: register save/restore for monitor entry, the step/trace debugging engine, the "reverse dispatcher" mechanism for calling main-side ROM routines from bank `$FF`, hex/decimal conversion utilities, system death (fatal error) handling, 32-bit arithmetic commands, memory examination, BRK/COP interrupt processing, and the expansion ROM tool installer.

The file is organized into multiple titled sections that were originally separate source segments, unified here as a single compilation unit.

**Authors:** Fern Bachman (1985-1987), Joe Bo (1987-1989), Mark S. Allen (MSA, 1989 patches)
**Size:** 3433 lines (original source)

---

## Key Routines

| Routine | Line | Description |
|---------|------|-------------|
| `REGSETFF` | 52 | Public entry for register save on monitor entry |
| `REGSETFF1` | 140 | Internal register setup: saves A/X/Y/S/D/B/K/P/M/Q to bank `$E1` |
| `RESETFF` | 73 | Reset handler: initializes cursor, screen state, TP2 task header, slot vectors |
| `MAKEMXE0` | 189 | Sets internal M/X/E flags to native mode (all zero) |
| `PREADFF` | 217 | Paddle read from bank `$FF` (switches to 1MHz for accurate timing) |
| `FFBANKRTS` | 252 | Restores bank `$FF` operating environment (fast speed, internal CXROM) |
| `RAMVCTRS2` | 287 | Phase 2 RAM vector init: copies ROM vector tables, sets up IRQ dispatch |
| `RAMVCTRS` | 390 | Phase 1 RAM vector init: text page 2 fill, mouse detection, Tool Locator init |
| `TSTMONDSKACC` | 505 | Tests/activates ROM-based desk accessories (monitor, memory peeker) |
| `CONV2ASC` | 540 | Converts low nibble to ASCII hex character ('0'-'F') |
| `TRACEFF` | 651 | Enter trace mode ('T' command): continuous instruction execution |
| `STEPFF` | 669 | Enter step mode ('S' command): single instruction execution |
| `STEP1` | 693 | Common step/trace initialization: validates stack, sets up environment |
| `STEPMORE` | 752 | Main re-entry: disassembles current instruction, enters polling loop |
| `LOOPKBD` | 775 | Keyboard polling loop: dispatches step/trace commands |
| `FUNCTION` | 975 | Special key dispatcher (ESC, Space, CR, arrows, Down) |
| `CHARKEYS` | 941 | Alpha key dispatcher (O/J/R/X/T/D/M/H/L/S commands) |
| `REALJSX` | 1074 | Executes JSR/JSL at full speed during step/trace ('X' command) |
| `USERINST` | 1878 | Executes normal user instruction in USEROPC RAM area |
| `NOBRANCH` | 1915 | Return point when branch instruction not taken |
| `BRANCH` | 2030 | Handles taken branch: computes target address (BRL and conditional) |
| `XEND` | 1951 | Common exit: restores monitor SP, checks stack overflow, displays registers |
| `XOPC` | 1999 | 12-byte instruction execution template (copied to USEROPC) |
| `HEXTODEC7` | 2457 | 32-bit hex to decimal conversion via LONG2DEC tool |
| `DECDISASM` | 2576 | BRK/COP entry: saves registers from interrupt frame, disassembles instruction |
| `REGDSP2` | 2852 | Displays all CPU registers (A/X/Y/S/D/P/B/K/M/Q/L/m/x/e) |
| `SYSDEATH` | 2956 | Fatal system error handler: displays message + bouncing apple animation |
| `NODISK2` / `NODISK3` | 3035 | "Check startup device" / "Fatal system error" display |
| `DOADD` / `ADDSUB` | 3195 | 32-bit addition and subtraction commands |
| `MATH` | 3256 | Arithmetic dispatcher: +, -, *, / using Integer Math tool |
| `PUSH` / `PUSH6` | 3367 | Stack space allocation utility (pushes X*2 zero bytes) |
| `ROMTOOL` | 3433 | Expansion ROM tool installer: checks for 'ROMTOOLS' signature at `$F80000` |
| `PRHEXFF` | 4456 | Print low nibble of A as single hex digit (via reverse dispatcher) |
| `PRBYTEFF` | 4477 | Print A as 2-digit hex byte (via reverse dispatcher) |
| `COUTFF` | 4564 | Character output from bank `$FF` context (via reverse dispatcher) |
| `TOMAINSIDE` | 4500 | Core reverse dispatch mechanism: routes calls to main-side ROM |
| `SETVTAB` / `VTABFF` | 4587 | Cursor positioning and text base address calculation |
| `HOMEFF` | 4606 | Clear screen and home cursor (from bank `$FF`) |
| `ENTER80` | 4626 | Enable 80-column display mode |

---

## Data Flow

### Monitor Entry (BRK/COP)
```
BRK/COP interrupt fires
    |
    v
DECDISASM
    |-- Handle Pascal/BASIC screen mode switching
    |-- Copy irq_A..irq_DB save area -> AVAL..BVAL register buffer
    |-- Decode irq_state -> MVAL, LVAL, MPVAL, XPVAL, EPVAL
    |-- Capture screen state -> SCRNSTAT
    |-- Disassemble instruction at break point
    |-- Display all registers (REGDSP2)
    v
Monitor command loop (MONZ2)
```

### Step/Trace Engine
```
User enters 'S' (step) or 'T' (trace)
    |
    v
STEP1: Initialize environment
    |-- Save SHADOW/CYAREG, GOS (escape point)
    |-- Validate SVAL (user stack pointer)
    |-- Push trace rate + flags on stack
    v
STEPMORE: Disassemble current instruction
    |
    v
LOOPKBD: Poll keyboard
    |-- No key + Step mode: wait
    |-- No key + Trace mode: delay by trace rate, execute
    |-- Key hit -> FUNCTION dispatcher:
    |       ESC -> TOMON (exit to monitor)
    |       Space -> Step mode
    |       CR -> Trace mode
    |       Left/Right -> Adjust trace speed
    |       Down -> Skip instruction (SKIPONE)
    |       J -> Jump/Resume (GOKEY)
    |       R -> Wait for RTx (WAITRTX)
    |       X -> Real-time JSR/JSL (CHKJSX)
    |       O -> Toggle register display
    |       T/D/M/H/L/S -> Screen mode changes
    v
STEPTR: Execute user instruction
    |-- Copy opcode+operands to USEROPC (from XOPC template)
    |-- Handle special opcodes: BRK, RTS/RTL/RTI, JMP, JSR/JSL, branches, PHK, PER, CLI
    |-- USERINST: switch to user stack, restore registers, JMP USEROPC
    |-- After execution: NOBRANCH or BRANCH handles fall-through/taken
    |-- XEND: restore monitor SP, check stack overflow, display registers
    v
Back to STEPMORE (loop)
```

### Reverse Dispatcher (Bank $FF -> Main ROM)
```
Bank $FF routine needs main-side service (e.g., COUTFF, PRBYTEFF)
    |
    v
Wrapper pushes target routine address (PEA target-1)
    |
    v
TOMAINSIDE:
    |-- Preserve A (via XBA) and X (via TXA)
    |-- Build stack frame:
    |       PHK ($FF)                  <- return bank
    |       PEA FFBANKRTS-1            <- re-entry to bank $FF
    |       PEA MAINEXIT-1             <- cleanup (re-enable internal CXROM)
    |       PHX (target routine)       <- actual routine to call
    |-- Switch to slot CXROM (SETSLOTCXROM)
    |-- RTL -> MAINSIDE entry point in main ROM
    |
    v
Target routine executes, RTS ->
    MAINEXIT (re-enables internal CXROM), RTS ->
    FFBANKRTS (restores fast speed, internal CXROM), RTS ->
    Original caller in bank $FF
```

---

## Architecture Notes

### Bank $FF Execution Context
All code in this file executes from ROM bank `$FF`. The 65816's program bank register (K) is `$FF`, and the data bank is typically set to `$E1` for accessing system variables in the I/O shadow area. When main-side routines are needed (character output, cursor positioning, etc.), the reverse dispatcher handles the complex bank-switching protocol.

### Register Save Areas
The monitor maintains two parallel register buffers in bank `$E1`:
- **irq_* area** (`irq_A`, `irq_X`, `irq_Y`, `irq_S`, `irq_D`, `irq_P`, `irq_DB`, `irq_PC`, `irq_state`): Filled by the interrupt handler
- **AVAL buffer** (`AVAL`, `XVAL`, `YVAL`, `SVAL`, `DVAL`, `PVAL`, `BVAL`, `KVAL`, `MVAL`, `QVAL`, `LVAL`, `MPVAL`, `XPVAL`, `EPVAL`): Used for display and modification

### Step/Trace Stack Layout
The step/trace engine uses a carefully managed stack structure within page 1 (`$0100-$01FF`):
- `$01BF-$01FF`: Reserved for monitor step/trace working area
- `$0180-$01BF`: Step/trace state (GOS, trace rate, flags, STEPSP)
- `$0110-$017F`: Safe user stack area (forced if user SP is in monitor range)
- `< $0110`: Error condition (stack overflow, exits to monitor)

### Instruction Execution Template (XOPC)
The 12-byte template at `XOPC` is copied to RAM at `USEROPC` before each instruction executes:
```
USEROPC+0: user opcode     (overwritten)
USEROPC+1: operand low     (overwritten)
USEROPC+2: operand high    (overwritten)
USEROPC+3: operand bank    (overwritten for JML)
USEROPC+4: JMP NOBRANCH    (fall-through exit)
USEROPC+7: JMP BRANCH      (branch-taken exit, via redirected offset)
```

### System Death Animation
`SYSDEATH` displays the error message and code, then enters an infinite bouncing apple animation loop. The open apple and closed apple alternate characters bounce left-to-right across line 6 of the text screen. A hidden diagnostic mode is triggered by pressing Ctrl-N + both Apple keys simultaneously.

### ProDOS MLI Detection
The step/trace engine detects ProDOS 8 MLI calls (`JSR $BF00` in bank `$00`) and ProDOS 16 MLI calls (`JSL` with specific patterns) to correctly advance the PC past the inline parameter block rather than stepping into the MLI dispatcher.

### Expansion ROM Protocol
`ROMTOOL` checks bank `$F8` for the 8-byte ASCII signature 'ROMTOOLS' (with high bits set). If found, it calls the entry point at `$F80020` in full 16-bit native mode to allow ROM-based tool set extensions to self-install.

---

## Cross-References

| External Symbol | Location | Purpose |
|-----------------|----------|---------|
| `DISPATCH1` | Tool Locator (`$E10000`) | Routes tool calls (Integer Math, Desk Manager, Misc Tools) |
| `DBTOE1` | Bank utility | Sets data bank register to `$E1` |
| `DISASEM` | Disassembler ROM | Disassembles instruction at PCL/PCH |
| `INITDISMGR` | Tool Locator | Initializes dispatch manager during boot |
| `INITCLOCK` | Clock firmware | Initializes real-time clock hardware |
| `APTALKINIT` | AppleTalk firmware | Cold-start initialization of AppleTalk stack |
| `PROCONINIT` | Protocol converter | Initializes SmartPort protocol converter |
| `SETUPSLOTS` | Slot arbiter | Configures internal vs external slot ROM |
| `WRITEBR` / `READBR` | BRAM firmware | Battery RAM read/write operations |
| `SETTEXT2REG` | Display firmware | Updates SHADOW register bit 5 for text page 2 |
| `RESUMEFF` | Monitor resume | Resumes user code execution (restores full state) |
| `RESTOREFF` / `STOREFF` | SLOT.ARBITER | Save/restore user registers around instruction execution |
| `MAINSIDE` / `MAINEXIT` | Main ROM | Entry/exit trampolines for reverse-dispatched calls |
| `MAINSIDEPATCH` | Bank `$E1` vector | Patchable vector for TOMAINSIDE dispatch |
| `PCADJ3` / `FIXPC` | PC utilities | Advance program counter by instruction length |
| `MSGTBL` | Message ROM | Indexed message string table for PRINTMSG |
| `LONG2DEC` | Integer Math Tool (`$0B`) | 32-bit to decimal string conversion |
| `LONGMUL` / `LONGDIV` | Integer Math Tool (`$0B`) | 32-bit multiply and divide |
| `NEWBELL1` | CP misc routines | Ensoniq DOC-based bell sound |
| `BRKSCRN` | Screen management | Applies screen mode from SCRNSTAT byte |