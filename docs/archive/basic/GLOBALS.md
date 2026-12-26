# GLOBALS

**File:** `BASIC.SYSTEM/GLOBALS` (340 lines)

**Purpose:** Global data area assembled at $BE00 containing entry point jump vectors, I/O dispatch tables, interpreter state variables, ProDOS parameter blocks, and string buffers. This page sits just below the ProDOS global page ($BF00) and acts as the command interpreter's shared data region.

---

## Memory Layout

The globals occupy the page from $BE00 to $BEFF, immediately below the ProDOS MLI entry at $BF00. This placement allows the interpreter (relocated to $9A00) and the I/O hooks to share state without conflicting with either Applesoft or ProDOS.

---

## Entry Point Jump Table ($BE00-$BE0F)

These are fixed entry points called by Applesoft, external programs, and the interpreter itself. Each is a 3-byte JMP instruction.

| Address | Label | Target | Purpose |
|---------|-------|--------|---------|
| `$BE00` | `CIENTRY` | `WARMDOS` | Re-enter the command interpreter (warm start) |
| `$BE03` | `DOSCMD` | `SYNTAX` | Process an external command string |
| `$BE06` | `EXTRNCMD` | `XRETURN` | Hook for external command handlers |
| `$BE09` | `ERROUT` | `ERROR` | Error handler entry point |
| `$BE0C` | `PRINTERR` | `PRTERROR` | Print error message by error number |

### Usage

- **CIENTRY**: Called when Applesoft encounters a Ctrl-C break or a command-mode prompt is needed.
- **DOSCMD**: Called by the `&` (ampersand) hook in Applesoft to parse and execute a DOS command stored in INBUF.
- **EXTRNCMD**: External command files (e.g., ProDOS utilities) patch this vector to intercept command parsing. Default target `XRETURN` simply returns with carry set (command not recognized).
- **ERROUT**: Centralizes error handling -- sets error code and displays message.
- **PRINTERR**: Given an error number in A, prints the corresponding message string.

---

## I/O Vector Tables

### Output Vectors (OUTVECT0-7)

Eight 2-byte vectors, one per slot (0-7), holding the address of the character output routine for that slot.

| Slot | Default | Notes |
|------|---------|-------|
| 0 | `COUT1` ($FDF0) | Built-in screen output |
| 1-7 | `COUT1` or `NODEVERR` | Set to COUT1 if device detected, NODEVERR otherwise |

### Input Vectors (INVECT0-7)

Eight 2-byte vectors, one per slot (0-7), holding the address of the character input routine for that slot.

| Slot | Default | Notes |
|------|---------|-------|
| 0 | `CHIN1` ($FD1B) | Built-in keyboard input |
| 1-7 | `CHIN1` or `NODEVERR` | Set to CHIN1 if device detected, NODEVERR otherwise |

### Active I/O Vectors

| Label | Purpose |
|-------|---------|
| `VECTOUT` | Currently active output vector (points into OUTVECT table) |
| `VECTIN` | Currently active input vector (points into INVECT table) |
| `VDOSIO` | ProDOS character intercept -- called on every character I/O to handle EXEC file input and PR#/IN# redirection |

---

## State Variables

| Label | Address | Purpose |
|-------|---------|---------|
| `DEFSLT` | -- | Default slot number (initialized to `$06`, slot 6 = disk) |
| `DEFDRV` | -- | Default drive number (initialized to `$01`) |
| `ERRCODE` | -- | Last ProDOS error code (0 = no error) |
| `STATE` | -- | Parser state machine value |
| `EXFILE` | -- | EXEC file reference number (0 = no EXEC active) |
| `IFILACTV` | -- | Input file active flag (non-zero = reading from file) |
| `OFILACTV` | -- | Output file active flag (non-zero = writing to file) |
| `PFXACTV` | -- | Prefix active flag (non-zero = prefix has been set) |
| `RUNFLG` | `$BE42` | Program running flag (non-zero = currently executing a program) |

### RUNFLG ($BE42)

This flag is checked by the I/O hooks to determine whether output should be intercepted for EXEC files or whether errors should return to the command prompt vs. Applesoft.

---

## ProDOS MLI Parameter Blocks

Pre-built parameter blocks for all ProDOS calls used by the interpreter. Each block contains the parameter count byte followed by the call-specific fields.

| Block | MLI Call | Key Fields |
|-------|----------|------------|
| OPEN | `$C8` | pathname pointer, I/O buffer, ref_num |
| CLOSE | `$CC` | ref_num |
| READ | `$CA` | ref_num, data_buffer, request_count, transfer_count |
| WRITE | `$CB` | ref_num, data_buffer, request_count, transfer_count |
| CREATE | `$C0` | pathname, access, file_type, aux_type, storage_type |
| DESTROY | `$C1` | pathname |
| RENAME | `$C2` | pathname, new_pathname |
| SET_FILE_INFO | `$C3` | pathname, access, file_type, aux_type, mod_date/time |
| GET_FILE_INFO | `$C4` | pathname (fills access, type, aux, dates, blocks) |
| ONLINE | `$C5` | unit_num, data_buffer |
| SET_PREFIX | `$C6` | pathname |
| GET_PREFIX | `$C7` | data_buffer |
| SET_MARK | `$CE` | ref_num, position |
| GET_MARK | `$CF` | ref_num, position |
| SET_EOF | `$D0` | ref_num, EOF |
| GET_EOF | `$D1` | ref_num, EOF |
| FLUSH | `$CD` | ref_num |
| NEWLINE | `$C9` | ref_num, enable_mask, newline_char |
| SET_BUF | -- | Sets I/O buffer address for OPEN calls |

The parameter blocks share pathname pointers into the STRINGS buffer (below), allowing the parser to fill in filenames directly.

---

## STRINGS Buffer

A general-purpose buffer area at the end of the globals page used for pathname construction during file operations. The parser copies filenames here, prepending the current prefix if needed. Both the primary filename (FN1) and secondary filename (FN2, used by RENAME) reference locations within this buffer.
