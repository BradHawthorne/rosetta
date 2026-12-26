# Makefile — BASIC.SYSTEM Build Script

## Purpose

This MPW (Macintosh Programmer's Workshop) makefile builds two targets:
1. **BASIC.SYSTEM** — The ProDOS 8 command interpreter ($2000-$BEFF)
2. **Basic.Launcher** — A GS/OS native-mode launcher (obsolete, for historical reference)

## Build Targets

### BASIC.SYSTEM

The main command interpreter is built from four source files:

```
┌─────────────┐     ┌─────────────┐     ┌─────────────┐
│   Loader    │     │    Main     │     │   Globals   │
│  (boot/init)│     │  (commands) │     │ (data area) │
└──────┬──────┘     └──────┬──────┘     └──────┬──────┘
       │                   │                   │
       ▼                   ▼                   ▼
┌─────────────┐     ┌─────────────┐     ┌─────────────┐
│ Loader.obj  │     │  Main.obj   │     │ Globals.obj │
└──────┬──────┘     └──────┬──────┘     └──────┬──────┘
       │                   │                   │
       └───────────────────┼───────────────────┘
                           ▼
                    ┌─────────────┐
                    │  LinkIIGS   │  -org $2000
                    └──────┬──────┘
                           ▼
                    ┌─────────────┐
                    │ MakeBinIIGS │  -org $2000
                    └──────┬──────┘
                           ▼
                    ┌─────────────┐
                    │     Rez     │  FileType $FF, AuxType $2000
                    └──────┬──────┘
                           ▼
                    ┌─────────────┐
                    │BASIC.SYSTEM │
                    └─────────────┘
```

### Basic.Launcher

The GS/OS launcher is built from a single source file:

```
┌───────────────┐     ┌───────────────────┐
│ BLaunch.aii   │────▶│ BLaunch.aii.obj   │
│               │     │                   │
│ BLaunch.macros│     │                   │
└───────────────┘     └─────────┬─────────┘
                                ▼
                         ┌─────────────┐
                         │  LinkIIGS   │
                         └──────┬──────┘
                                ▼
                         ┌─────────────┐
                         │ BLaunch.omf │
                         └──────┬──────┘
                                ▼
                         ┌─────────────┐
                         │ MakeBinIIGS │
                         └──────┬──────┘
                                ▼
                         ┌─────────────┐
                         │Basic.Launcher│
                         └─────────────┘
```

## Build Tools

| Tool | Purpose |
|------|---------|
| `AsmIIGS` | 65816 assembler — compiles `.aii` source to `.obj` object files |
| `LinkIIGS` | Object linker — combines `.obj` files, resolves symbols, sets load address |
| `MakeBinIIGS` | Binary converter — creates ProDOS-loadable binary from OMF |
| `Rez` | Resource compiler — sets file type ($FF = SYS) and aux type ($2000 = load address) |
| `SetFile` | Sets file metadata (modification date, creator) |
| `DuplicateIIGS` | Optional: creates Mac-compatible copy for cross-development |

## Dependency Rules

The makefile uses MPW's `ƒ` (option-f) dependency operator:

| Target | Dependencies | Action |
|--------|--------------|--------|
| `BASIC.SYSTEM` | `Loader.obj`, `Main.obj`, `Globals.obj` | Link, convert, set filetype |
| `Loader.obj` | `Loader`, `Equates` | Assemble Loader |
| `Main.obj` | `Main`, `Equates` | Assemble Main |
| `Globals.obj` | `Globals`, `Equates` | Assemble Globals |
| `Basic.Launcher` | `BLaunch.omf` | Convert OMF to binary, set filetype |
| `BLaunch.omf` | `BLaunch.aii.obj` | Link object file |
| `BLaunch.aii.obj` | `BLaunch.aii`, `BLaunch.macros` | Assemble launcher source |

## File Types

The Rez command sets ProDOS file attributes:

| Attribute | Value | Meaning |
|-----------|-------|---------|
| File Type | `$FF` | SYS (system program) |
| Aux Type | `$2000` | Load address |
| Creator | `pdos` | ProDOS file |

## Key Design Decisions

1. **Separate compilation**: Each major section (Loader, Main, Globals) is assembled independently, allowing partial rebuilds when only one file changes.

2. **Load address $2000**: BASIC.SYSTEM loads at $2000, just above the text input buffer ($0200-$02FF) and below Applesoft ($0800).

3. **Shared equates**: All source files depend on `Equates`, ensuring consistent constant definitions.

4. **Conditional duplication**: The `{AutoDuplicate}` variable controls whether a Mac-compatible copy is created for cross-development workflows.

## Historical Notes

- The makefile uses classic MPW syntax with `ƒ` for dependencies and `∂` for line continuation
- The `Echo "FOO" | Rez` trick creates a minimal resource fork to set file type without an actual Rez source file
- The `Set Exit 0` / `Set Exit 1` pattern ignores Rez errors (the piped input is intentionally minimal)
- BASIC.SYSTEM dates back to ProDOS 8 1.0 (1983); this makefile represents the System 6.0 era build process
