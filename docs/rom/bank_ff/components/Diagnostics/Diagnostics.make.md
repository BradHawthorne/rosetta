# Diagnostics.make — Build Script for Power-On Self Test

| Property | Value |
|----------|-------|
| Component | Diagnostics.make — Build Script for Power-On Self Test |
| Location | Bank $FF |
| Address Range | $FF6400 - $FF75FF |
| Size | 4,608 bytes |


## Purpose

This MPW (Macintosh Programmer's Workshop) makefile compiles the Apple IIGS diagnostics module from assembly source into a raw binary image suitable for ROM embedding. The output (`Diag.bin`) is the exact byte sequence placed at ROM address `$FF6400` by the master build script (`BuildFFROM`).

## Build Pipeline

```
┌─────────────────────────────────────────────────────────────────┐
│                    BUILD STAGES                                   │
├────────────┬──────────────────────────────────────────────────────┤
│  Stage     │  Description                                        │
├────────────┼──────────────────────────────────────────────────────┤
│  AsmIIgs   │  Macro-expand and assemble all .aii sources into    │
│            │  a single object file (Diag.obj)                     │
├────────────┼──────────────────────────────────────────────────────┤
│  LinkIIgs  │  Resolve symbols, produce relocatable (Diag.rel)    │
├────────────┼──────────────────────────────────────────────────────┤
│ MakeBinIIgs│  Strip headers → raw binary (Diagnostics)           │
├────────────┼──────────────────────────────────────────────────────┤
│  dup       │  Copy to ::bin:Diag.bin for ROM assembly             │
└────────────┴──────────────────────────────────────────────────────┘
```

## Why a Single Compilation Unit?

Unlike modern multi-file C projects, this diagnostics module is assembled as a **single file** (`DIAG.aii`) that `INCLUDE`s all other sources. This approach is used because:

1. **Absolute addressing**: The `ORG $FF6400` directive establishes the exact ROM location. All labels resolve to absolute addresses within this space.

2. **Shared context**: Test routines share macros (`DATA8`, `DATA16`, `NTV16`, etc.) and equates (`TST_STATUS`, `BI_FAIL`, etc.) that must be visible across all files.

3. **Test pointer table**: `TST_TAB` at the start of the module contains direct `DC.W` references to all 12 test entry points, requiring all test labels to be in the same assembly scope.

4. **Space filling**: The `FillTo $7C00-2` directive at the end pads the code to exactly fill the allocated ROM space, which requires the assembler to know the total size of all included code.

## Dependency Graph

```
Diagnostics.make
      │
      ▼ (triggers rebuild if any change)
 DIAG.aii ─────────────────────────────────────────┐
      │                                             │
      ├── ::Firmware.macros.aii                     │
      │     └─ EQUSECT, EQUDS, STR, DCI macros    │
      │                                             │
      ├── ::Firmware.Equates.aii                    │
      │     └─ $C000-$C0FF hardware register map   │
      │                                             │
      ├── DIAG.MACROS.aii                           │
      │     ├─ CPU mode macros (NTV, DATA16, etc.) │
      │     ├─ Hardware equates (PASS_LED, etc.)   │
      │     └─ Variable record (DIAG_VARS)         │
      │                                             │
      ├── DIAG.ROM.SEQ.aii                          │
      │     └─ Test sequencer + serial output      │
      │                                             │
      ├── ROM.SEQ.DEBUG.aii                         │
      │     └─ Debug-only test (conditional)       │
      │                                             │
      ├── DIAG.TESTS.aii                            │
      │     └─ 11 hardware test implementations    │
      │                                             │
      └── DOC.TESTS.aii                             │
            └─ Ensoniq DOC sound diagnostics        │
                                                    │
                    ┌───────────────────────────────┘
                    ▼
             ┌──────────────┐
             │  Diag.bin    │
             │  (~6 KB)     │
             │  $FF6400-    │
             │  $FF7BFF     │
             └──────────────┘
```

## MPW Make Syntax

| Element | Meaning |
|---------|---------|
| `target � deps` | Target depends on listed files (like `:` in GNU make) |
| `�` (option-D) | MPW dependency operator |
| `::` in paths | Parent directory (like `../` in Unix) |
| `{userAOptions}` | Variable substitution (like `$(VAR)` in GNU make) |
| `dup` | File copy command (like `cp` in Unix) |
| Indented lines | Build commands (executed if target is stale) |

## Assembler Flags

| Flag | Purpose |
|------|---------|
| `{userAOptions}` | User-defined; typically `-d SYMBOL=value` for conditional assembly |
| `-h` | Generate listing file for debugging |
| `-wt` | Suppress "text in unused space" warnings (from `FillTo` padding) |
| `-o Diag.obj` | Specify output object file |

## Output Location

The final binary (`Diag.bin`) is placed in `::bin:` (the parent's `bin/` directory), where `BuildFFROM` uses the `overlayiigs` tool to place it at offset `$6400` within the 64KB bank `$FF` ROM image.

## Author

John O. Arkley (JOA), June 13, 1991. Created during the conversion of the IIGS firmware build system from older Apple development tools to MPW/AsmIIGS format.