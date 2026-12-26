# BASIC.SYSTEM - ProDOS Command Interpreter

## Overview

BASIC.SYSTEM is the **ProDOS 8 command interpreter** for the Apple II family. It provides the disk command interface (LOAD, SAVE, RUN, CATALOG, etc.) that integrates with Applesoft BASIC under ProDOS. This is the bridge between the Applesoft language and the ProDOS 8 operating system.

The system runs in 65C02 emulation mode (8-bit, bank 0 only) and uses the ProDOS 8 Machine Language Interface (MLI) for all file operations.

## Architecture

### Memory Layout

```
$0200-$02FF: Input buffer (INLINE/INBUF)
$2000-$23FF: LOADER - Bootstrap code (loads and relocates CI)
$9A00-$BCFF: MAIN - Command interpreter core
$BE00-$BEFF: GLOBALS - Entry points, I/O vectors, parameter storage
$BF00-$BFFF: ProDOS 8 global page (MLI entry, device table, etc.)
```

### Boot Sequence
1. ProDOS 8 loads BASIC.SYSTEM as a SYS ($FF) file at $2000
2. LOADER relocates the command interpreter (MAIN) to $9A00
3. LOADER copies GLOBALS to $BE00
4. LOADER patches CSWL/KSWH vectors for I/O interception
5. Control passes to Applesoft warm start ($D43F)
6. If STARTUP file exists at $2006, it's launched automatically

### Command Processing
The command interpreter hooks into Applesoft's I/O system:
- **Character Output Hook** (CSWL): Intercepts output to detect TRACE tokens and handle redirection
- **Character Input Hook** (KSWL): Intercepts input for EXEC file processing and command parsing
- **Error Hook**: Catches ProDOS errors and converts to Applesoft-style error messages

When a `]` prompt appears:
1. User types a command (e.g., `CATALOG`, `LOAD "GAME"`)
2. Input hook captures the line
3. SYNTAX parser checks command against SRCHTBL (command table)
4. Parameter parser processes file names, slot/drive, addresses, etc.
5. Command handler executes via ProDOS 8 MLI calls

## Source Files

### Core Interpreter

| File | Lines | Origin | Description |
|------|-------|--------|-------------|
| LOADER | 383 | $2000 | Bootstrap: relocates CI, initializes system, loads STARTUP |
| MAIN | 4,828 | $9A00 | Command interpreter: parsing, commands, I/O hooks, buffer management |
| GLOBALS | 340 | $BE00 | Entry points, I/O vectors, parameter blocks, state variables |
| EQUATES | 195 | — | Constants: addresses, MLI commands, file types, error codes |

### Launcher (Obsolete)

| File | Lines | Description |
|------|-------|-------------|
| BLaunch.aii | 664 | GS/OS Basic.Launcher (65816 native mode, obsolete since System 6.0) |
| BLaunch.macros | 226 | ProDOS 8 MLI + Toolbox macros for BLaunch |

### Build

| File | Lines | Description |
|------|-------|-------------|
| Makefile | 53 | MPW build for BASIC.SYSTEM and Basic.Launcher |

## Key Components

### LOADER
- Version number storage (VERNUM = $05, i.e., version 1.5)
- STARTUP filename at offset $2006 (patched by launchers)
- Relocation code: copies MAIN from load address to $9A00
- System initialization: memory tables, I/O vector setup
- Device scanning: detects slot ROMs for I/O vector table

### MAIN (Command Interpreter)
Major sections:
1. **Immediate Output** — CSWL hook: intercepts Applesoft output, handles TRACE display
2. **Immediate Input** — KSWL hook: intercepts keyboard input
3. **Error Handler** — Converts ProDOS MLI errors to CI error messages
4. **Deferred Input** — EXEC file reading, command line processing
5. **Read Exec** — Reads characters from EXEC file
6. **Deferred Output** — Output redirection, token processing
7. **Token Dispatcher** — Handles TRACE/NOTRACE tokens
8. **Syntax Parser** — Command recognition via SRCHTBL lookup
9. **Parameter Processing** — Parses filenames, addresses, slot/drive, etc.
10. **Buffer Management** — Allocates/frees file buffers in memory
11. **Command Implementations** — RUN, LOAD, SAVE, BLOAD, BSAVE, CATALOG, OPEN, CLOSE, READ, WRITE, APPEND, EXEC, PREFIX, RENAME, DELETE, LOCK, UNLOCK, CREATE, VERIFY, BYE, MTR, etc.
12. **String/Variable Packing** — For CHAIN command (passes variables between programs)
13. **Tables and Data** — Command table, error messages, version, buffer storage

### GLOBALS
Entry point jump table at $BE00:
- `$BE00` CIENTRY → WARMDOS (re-enter ProDOS/Applesoft)
- `$BE03` DOSCMD → SYNTAX (external command string entry)
- `$BE06` EXTRNCMD → (external command handler hook)
- `$BE09` ERROUT → ERROR (error handler)
- `$BE0C` PRINTERR → (print error message)

I/O Vector Tables:
- OUTVECT0-7: Character output vectors per slot (default: COUT1/$FDF0)
- INVECT0-7: Character input vectors per slot (default: CHIN1/$FD1B)
- VECTOUT/VECTIN: Current active I/O vectors
- VDOSIO: ProDOS I/O intercept routines

### BLaunch.aii (Obsolete)
A GS/OS native-mode program that:
1. Starts up Tool Manager and Memory Manager
2. Checks MessageCenter for filename from Finder
3. Loads BASIC.SYSTEM from boot volume
4. Patches startup filename at $2006
5. Switches to emulation mode and jumps to BASIC.SYSTEM
6. If anything fails, displays error and QUITs back to Finder

Marked obsolete as of System 6.0 (28-Oct-92 DAL) — not shipped.

## ProDOS 8 MLI Interface

All file operations use the ProDOS 8 MLI calling convention:
```
JSR $BF00      ; MLI entry point
DC.B $xx       ; Command number
DC.W parmlist  ; Pointer to parameter list
; Returns: carry clear = success, carry set = error in A
```

### MLI Commands Used
| Command | Code | Description |
|---------|------|-------------|
| CREATE | $C0 | Create file |
| DESTROY | $C1 | Delete file |
| RENAME | $C2 | Rename file |
| SET_FILE_INFO | $C3 | Set file attributes |
| GET_FILE_INFO | $C4 | Get file attributes |
| ONLINE | $C5 | List volumes |
| SET_PREFIX | $C6 | Set current directory |
| GET_PREFIX | $C7 | Get current directory |
| OPEN | $C8 | Open file |
| NEWLINE | $C9 | Set newline mode |
| READ | $CA | Read from file |
| WRITE | $CB | Write to file |
| CLOSE | $CC | Close file |
| FLUSH | $CD | Flush file buffer |
| SET_MARK | $CE | Set file position |
| GET_MARK | $CF | Get file position |
| SET_EOF | $D0 | Set file size |
| GET_EOF | $D1 | Get file size |

## File Types

| Type | Code | Description |
|------|------|-------------|
| TXT | $04 | Text file |
| BIN | $06 | Binary file |
| DIR | $0F | Directory |
| ADB | $19 | AppleWorks Database |
| AWP | $1A | AppleWorks Word Processor |
| ASP | $1B | AppleWorks Spreadsheet |
| S16 | $B3 | GS/OS application |
| CMD | $F0 | ProDOS CI command file |
| INT | $FA | Integer BASIC program |
| IVR | $FB | Integer BASIC variables |
| BAS | $FC | Applesoft BASIC program |
| VAR | $FD | Applesoft variables |
| SYS | $FF | System file |

## Revision History

| Version | Date | Author | Changes |
|---------|------|--------|---------|
| 1.0 | 1983 | Dale M. Arends | Initial release |
| 1.0.1 | Feb 1984 | Arends | BSAVE fix, VARPACKER fix, STARTUP at $2006 |
| 1.1 | Apr 1984 | Arends | BYE command, VERNUM in MLI global page |
| 1.2 | Oct 1987 | Grady Ward | CATALOG fix for network servers, Ctrl-S pause fix |
| 1.3 | Jan 1989 | Lee Collings | BSAVE patches, MTR command, MAX/MPW conversion |
| 1.4 | Jun 1989 | Collings | BSAVE/BLOAD patch fix, GS.OS awareness |
| 1.5 | 1990-93 | Various | Final version shipped with System 6.0 |

## Build Output

- `BASIC.SYSTEM`: Linked binary, type $FF (SYS), aux $2000, org $2000
- `Basic.Launcher`: Linked binary, type $FF (SYS), aux $2000 (obsolete, not built for System 6.0)
