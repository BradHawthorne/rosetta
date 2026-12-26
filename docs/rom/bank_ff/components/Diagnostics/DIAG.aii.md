# DIAG.aii — Main Orchestrator for Power-On Self Test

| Property | Value |
|----------|-------|
| Component | DIAG.aii — Main Orchestrator for Power-On Self Test |
| Location | Bank $FF |
| Address Range | $FF6400 - $FF75FF |
| Size | 4,608 bytes |


## Purpose

This is the top-level source file for the Apple IIGS diagnostics module. It serves as the assembly-time orchestrator: configuring the build environment, defining the test dispatch table, and including all subsystem source files. The output is a single binary image placed at ROM address `$FF6400`.

## How This File Works

Unlike a C program with a `main()` function, this 65816 assembly module uses `INCLUDE` directives to textually concatenate all source files into one assembly unit. The assembler processes everything in a single pass (with backpatching for forward references), producing one object file with all labels resolved to absolute ROM addresses.

```
  DIAG.aii (this file)
      │
      │  ORG $FF6400         ← Sets absolute address
      │  BRA ST_SEQ_B        ← Entry point (skips table)
      │  TST_TAB             ← Test dispatch table
      │
      ├── INCLUDE 'DIAG.ROM.SEQ.aii'
      │     └─ ST_SEQ_B, test loop, pass/fail handling
      │
      ├── INCLUDE 'DIAG.TESTS.aii'
      │     └─ MOVIRAM, SOFT_SW, FPI_SPEED, SER_TST, etc.
      │
      └── INCLUDE 'DOC.TESTS.aii'
            └─ DOC_EXEC, ram_data, doc_ram, reg_data, etc.
      │
      │  FillTo $7C00-2      ← Pad to end of allocated space
      │  DC.W TST_TAB        ← Pointer for external callers
      │  ENDP / END
```

## Entry Point and First Instruction

When the IIGS powers on with both Apple keys held (or in burn-in mode), the reset vector handler eventually jumps to `$FF6400`. The very first byte at that address is:

```asm
BRA ST_SEQ_B    ; 2-byte relative branch, skips over TST_TAB
```

This is necessary because the Test Pointer Table (`TST_TAB`) immediately follows at `$FF6402`, and we must not execute table data as instructions.

## Test Pointer Table (TST_TAB)

```
$FF6402: ┌─────────────────────────────────────────────────────────┐
         │ Byte 0: Count (number of entries × 2)                  │
         ├─────────────────────────────────────────────────────────┤
         │ Entry 0: DC.W ROM_CHECKSUM    → Test 1                 │
         │ Entry 1: DC.W MOVIRAM         → Test 2                 │
         │ Entry 2: DC.W SOFT_SW         → Test 3                 │
         │ Entry 3: DC.W RAM_ADDR        → Test 4                 │
         │ Entry 4: DC.W FPI_SPEED       → Test 5                 │
         │ Entry 5: DC.W SER_TST         → Test 6                 │
         │ Entry 6: DC.W CLOCK           → Test 7                 │
         │ Entry 7: DC.W BAT_RAM         → Test 8                 │
         │ Entry 8: DC.W FDB             → Test 9                 │
         │ Entry 9: DC.W SHADOW_TST      → Test $0A               │
         │ Entry 10: DC.W CUSTOM_IRQ     → Test $0B               │
         │ Entry 11: DC.W DOC_EXEC       → Test $0C               │
         ├─────────────────────────────────────────────────────────┤
         │ DC.W EXT_SEQ  (external entry point, not a test)       │
         └─────────────────────────────────────────────────────────┘
```

The table uses 16-bit pointers (within bank $FF). The sequencer accesses tests via:
```asm
LDA (ZP_PNTR)    ; Load 16-bit test address from table
STA TST_PTR      ; Store in zero-page pointer
JMP (TST_PTR)    ; Jump to test routine
```

## Conditional Assembly Switches

These EQU constants control which code paths are included in the assembled binary:

```
┌──────────────────┬───────┬──────────────────────────────────────────────┐
│ Switch           │ Value │ Effect                                       │
├──────────────────┼───────┼──────────────────────────────────────────────┤
│ BAUD_SWITCH      │   0   │ Exclude baud rate IRQ test (no ROM space)    │
│ VGC_SWITCH       │   0   │ Exclude VGC scan-line IRQ test               │
│ SEQ_DEBUG        │   0   │ Use DIAGTYPE (not SW2) for mode detection    │
│ CHECKSUM         │   1   │ Actually verify ROM checksum = $1234         │
│ USE_FDB_TOOL     │   0   │ Use direct FDB commands (not tool interface) │
└──────────────────┴───────┴──────────────────────────────────────────────┘
```

Setting `BAUD_SWITCH=1` or `VGC_SWITCH=1` would include additional test code that was written but couldn't fit in the production ROM. These represent functionality that was verified during development but sacrificed for space constraints.

## Test Masks — Which Tests Run

```
┌──────────────────┬──────────────────────────┬────────────────────────────┐
│ Mask Name        │ Binary Value             │ When Used                  │
├──────────────────┼──────────────────────────┼────────────────────────────┤
│ BI_MASK          │ 1111111111111111         │ Burn-in with SW0=1         │
│ SELF_MASK        │ 1111111111111111         │ User self-test mode        │
│ BI_SELF_MASK     │ 1111111100111111         │ Self-test within burn-in   │
└──────────────────┴──────────────────────────┴────────────────────────────┘

BI_SELF_MASK bit layout:
  Bit: 15 14 13 12 11 10  9  8  7  6  5  4  3  2  1  0
        1  1  1  1  1  1  1  1  0  0  1  1  1  1  1  1
                                     │  │
                                     │  └── Bit 6: Clock test SKIPPED
                                     └───── Bit 7: Battery RAM SKIPPED
```

The clock and battery RAM tests are skipped in BI_SELF mode because:
- Clock test waits for hardware timing (slow)
- Battery RAM test modifies NVR (could interfere with burn-in state)

## ROM Space Allocation

```
$FF6400 ┌────────────────────────────────┐
        │ BRA ST_SEQ_B (2 bytes)         │ ← Entry point
$FF6402 ├────────────────────────────────┤
        │ TST_TAB (~26 bytes)            │ ← Test dispatch table
$FF641C ├────────────────────────────────┤
        │ DIAG.ROM.SEQ.aii code          │ ← Sequencer
        ├────────────────────────────────┤
        │ DIAG.TESTS.aii code            │ ← 11 test implementations
        ├────────────────────────────────┤
        │ DOC.TESTS.aii code             │ ← Sound diagnostics
        ├────────────────────────────────┤
        │ Zero fill (FillTo padding)     │ ← Unused space
$FF7BFE ├────────────────────────────────┤
        │ DC.W TST_TAB (2 bytes)         │ ← External table pointer
$FF7C00 └────────────────────────────────┘ ← Start of Monitor code
```

Total space: `$7C00 - $6400 = $1800` = 6,144 bytes (6 KB).

## The FillTo Directive

```asm
FillTo $7C00-2    ; Pad with zeros to $FF7BFE
DC.W TST_TAB      ; Place table address at $FF7BFE-$FF7BFF
```

This serves two purposes:
1. **ROM integrity**: Every byte in the diagnostics region is defined (no random data from uninitialized EPROM cells)
2. **Fixed pointer**: External software always knows that `$FF7BFE` contains the TST_TAB address, regardless of code changes

## PROC / ENDP Directives

The `DIAGNOSTICS PROC` and `ENDP` directives create a named scope. Labels defined within the PROC are local to this module unless explicitly exported. The `WITH DIAG_VARS` directive makes all fields of the DIAG_VARS record accessible without the record name prefix (e.g., `TST_STATUS` instead of `DIAG_VARS.TST_STATUS`).

## Historical Notes

- The "Cortland" title reflects the Apple IIGS's original codename
- The DOC diagnostics ASCII art banner marks where Gus Andrade's code begins
- `PROG_SIZE EQU DOC_END-DOC_START` calculates the DOC code size (unused but informational)
- The conversion from EdAsm to AsmIIGS format was done in May 1991 by John Arkley