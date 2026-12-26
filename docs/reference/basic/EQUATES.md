# EQUATES

**File:** `BASIC.SYSTEM/EQUATES` (195 lines)

**Purpose:** Constants and equates for the BASIC.SYSTEM command interpreter. Defines loader parameters, zero-page locations, ProDOS MLI command codes, file types, error codes, and command parameter bit fields used throughout the interpreter.

---

## Assembler Settings

| Directive | Meaning |
|-----------|---------|
| `MACHINE M65C02` | Target is 65C02 emulation mode (not 65816 native) |
| `LONGA OFF` | Accumulator is 8-bit throughout |
| `LONGI OFF` | Index registers are 8-bit throughout |

BASIC.SYSTEM runs entirely in 8-bit emulation mode, even on the Apple IIGS. This keeps compatibility with the original Apple IIe/IIc ProDOS environment.

---

## Loader Constants

These constants control where the command interpreter is relocated during boot.

| Name | Value | Purpose |
|------|-------|---------|
| `CIADR` | `$24` | CI load address page (code sits after the loader at $2000) |
| `CIDST` | `$9A` | CI destination page -- code is relocated to $9A00 |
| `CILEN` | `$23` | CI length in pages (35 pages = 8.75 KB) |
| `CIMEM` | `$96` | HIMEM page -- Applesoft programs must stay below $9600 |
| `CIGLB` | `$BE` | Globals page -- global data block lives at $BE00 |

The loader copies `CILEN` pages from `CIADR` (relative to the $2000 load base) to `CIDST` ($9A00), then copies the globals block to `CIGLB` ($BE00).

---

## Global Addresses

| Name | Address | Purpose |
|------|---------|---------|
| `INBUF` | `$0200` | Keyboard input buffer (shared with Monitor) |
| `CIENT` | `$BE00` | Command interpreter entry point (jump table base) |
| `GOPRO` | `$BF00` | ProDOS 8 MLI entry point |
| `MACHID` | `$BF98` | Machine identification byte (set by ProDOS) |
| `APSOFT` | `$E000` | Applesoft BASIC ROM entry |

---

## Zero Page Locations

### I/O Hooks

| Name | Address | Purpose |
|------|---------|---------|
| `CSWL` | `$36` | Character output vector (low byte) |
| `CSWH` | `$37` | Character output vector (high byte) |
| `KSWL` | `$38` | Character input vector (low byte) |
| `KSWH` | `$39` | Character input vector (high byte) |

### Screen

| Name | Address | Purpose |
|------|---------|---------|
| `BASL` | `$28` | Screen base address (low byte for current line) |

### Applesoft Variables

| Name | Address | Purpose |
|------|---------|---------|
| `BEGPROG` | `$67` | Beginning of Applesoft program |
| `ENDPROG` | `$AF` | End of Applesoft program (start of variables) |
| `HIMEM` | `$73` | Top of available memory for Applesoft |
| `ZTRACE` | `$F2` | Trace mode flag |

---

## ProDOS MLI Command Codes

These are the ProDOS 8 Machine Language Interface call numbers, passed as the first byte after `JSR $BF00`.

| Name | Code | Description |
|------|------|-------------|
| `CREATE` | `$C0` | Create a new file |
| `DESTROY` | `$C1` | Delete a file |
| `RENAME` | `$C2` | Rename a file |
| `SET_FILE_INFO` | `$C3` | Set file attributes |
| `GET_FILE_INFO` | `$C4` | Get file attributes |
| `ONLINE` | `$C5` | List online volumes |
| `SET_PREFIX` | `$C6` | Set current pathname prefix |
| `GET_PREFIX` | `$C7` | Get current pathname prefix |
| `OPEN` | `$C8` | Open a file |
| `NEWLINE` | `$C9` | Set newline mode for reads |
| `READ` | `$CA` | Read from open file |
| `WRITE` | `$CB` | Write to open file |
| `CLOSE` | `$CC` | Close a file |
| `FLUSH` | `$CD` | Flush file buffers to disk |
| `SET_MARK` | `$CE` | Set file position |
| `GET_MARK` | `$CF` | Get file position |
| `SET_EOF` | `$D0` | Set end-of-file |
| `GET_EOF` | `$D1` | Get end-of-file |

---

## File Types

ProDOS file type codes used by the interpreter for LOAD, SAVE, BLOAD, BSAVE, RUN, and CATALOG.

| Name | Code | Description |
|------|------|-------------|
| `TXT` | `$04` | Text file (sequential or random access) |
| `BIN` | `$06` | Binary file (load address in aux type) |
| `DIR` | `$0F` | Directory file |
| `ADB` | `$19` | AppleWorks Database |
| `AWP` | `$1A` | AppleWorks Word Processor |
| `ASP` | `$1B` | AppleWorks Spreadsheet |
| `S16` | `$B3` | GS/OS application (System 16) |
| `CMD` | `$F0` | ProDOS command file |
| `INT` | `$FA` | Integer BASIC program |
| `IVR` | `$FB` | Integer BASIC variables |
| `BAS` | `$FC` | Applesoft BASIC program |
| `VAR` | `$FD` | Applesoft BASIC variables |
| `SYS` | `$FF` | ProDOS system file (executable) |

---

## CI Error Codes

Error codes returned by the command interpreter. These are translated to user-visible messages by the PRINTERR routine.

| Name | Code | Meaning |
|------|------|---------|
| `ERRANGE` | `$02` | Value out of range |
| `NODEV` | `$03` | No device connected |
| `CIEOFERR` | `$05` | End of file (data) |
| `CIFNFERR` | `$06` | File not found |
| `LOCKED` | `$0A` | File is locked |
| `MEMFUL` | `$0C` | Memory full (program too large) |
| `ERRTYP` | `$0D` | Type mismatch (wrong file type) |
| `ERRSYN` | `$10` | Syntax error in command |

---

## PBITS / FBITS Parameter Definitions

These bit fields define which parameters each command accepts. The parser checks these bits to determine valid options for the current command.

### First Byte (PBITS)

| Bit | Name | Meaning |
|-----|------|---------|
| `$80` | `PFIX` | Pathname prefix allowed |
| `$40` | `SLOT` | ,S# slot parameter allowed |
| `$20` | `RRUN` | Implicit RUN (filename on command line) |
| `$10` | `FNOPT` | Filename is optional |
| `$08` | `CRFLG` | CREATE file if not found |
| `$04` | `T` | ,T type parameter allowed |
| `$02` | `FN2` | Second filename required (RENAME) |
| `$01` | `FN1` | First filename required |

### Second Byte (FBITS)

| Bit | Name | Meaning |
|-----|------|---------|
| `$80` | `AD` | ,A address parameter allowed |
| `$40` | `B` | ,B byte parameter allowed |
| `$20` | `E` | ,E end parameter allowed |
| `$10` | `L` | ,L length parameter allowed |
| `$08` | `LINE` | ,LINE line number allowed |
| `$04` | `SD` | ,D# drive parameter allowed |
| `$02` | `F` | ,F field parameter allowed |
| `$01` | `R` | ,R record parameter allowed |

Each command in the dispatch table has a two-byte PBITS/FBITS entry that the parser consults when scanning parameters.
