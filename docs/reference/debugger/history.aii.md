# history.aii

## Purpose

Records execution history to a GS/OS file for post-mortem analysis. Each step of traced execution is captured as a fixed-size entry containing the program counter, instruction bytes, and full register state. The resulting file can be reviewed later using the `ViewHist` command within the debugger.

## Entry Format

Each history entry is 28 bytes, structured as follows:

| Offset | Size | Content |
|--------|------|---------|
| 0-2 | 3 bytes | PC (PCL, PCH, PCK - full 24-bit address) |
| 3-10 | 8 bytes | Instruction bytes at PC (for disassembly replay) |
| 11-27 | 17 bytes | Register state |

### Register State Layout (17 bytes)

| Offset within registers | Size | Register |
|--------------------------|------|----------|
| 0-1 | 2 bytes | A (Accumulator) |
| 2-3 | 2 bytes | X (Index X) |
| 4-5 | 2 bytes | Y (Index Y) |
| 6 | 1 byte | P (Processor Status) |
| 7-8 | 2 bytes | S (Stack Pointer) |
| 9 | 1 byte | e (Emulation flag) |
| 10-11 | 2 bytes | D (Direct Page) |
| 12 | 1 byte | B (Data Bank) |
| 13 | 1 byte | M (Memory/Accumulator size flag) |
| 14 | 1 byte | Q (Index size flag) |

The constant `HistEntrySize` is computed as:
```
HistEntrySize = PCLength(3) + InstLength(8) + RegLength(17) = 28
```

## File Format

```
Offset 0-1:   Entry count (16-bit word, written by DoCloseHist)
Offset 2+:    Entry 0 (28 bytes)
Offset 30+:   Entry 1 (28 bytes)
Offset 58+:   Entry 2 (28 bytes)
...
```

The entry count at offset 0 is written last, when the history file is closed. This allows the viewer to know how many entries are present without scanning the entire file.

## Procedures

| Procedure | Purpose |
|-----------|---------|
| `OpenHist` | Create/open the history file on disk, reset `HistCount` to zero |
| `CloseHist` | Close the file, clear `HistRef` (file reference number) |
| `DoCloseHist` | Write the entry count to offset 0 (via SetMark to beginning), then call `CloseHist` |
| `SaveHist` | Record one 28-byte entry to the file, increment `HistCount` |
| `ViewHist` | Read and display all history entries using existing debugger display routines |

## GS/OS Calls Used

| Call | Purpose |
|------|---------|
| Create ($0001) | Create the history file on disk |
| Open ($0010) | Open the file for writing |
| Write ($0013) | Write history entries |
| SetMark ($0016) | Seek to offset 0 for writing the final count |
| Read ($0012) | Read entries back for viewing |
| Close ($0014) | Close the file |

## Implementation Details

- **Bank patching**: GS/OS parameter lists are patched at runtime with the correct bank address using a `PHK` / `PLA` / `STA` pattern. This is necessary because the code may be loaded into different banks.
- **HistRef**: Holds the GS/OS file reference number for the open history file. A zero value indicates no file is open.
- **HistCount**: Tracks the number of entries written during the current session.
- **SaveHist**: Copies the register state from the debugger's direct-page variables (where the user program's registers are saved during a break). Instruction bytes are copied from user memory via long (24-bit) addressing.
- **ViewHist**: Reads entries sequentially and uses existing debugger display routines (`ShowRegs`, disassembly) to present them, so the output looks identical to live debugging.

## File Statistics

- Original: 976 lines
