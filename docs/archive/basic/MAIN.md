# MAIN -- ProDOS 8 Command Interpreter Core

## Purpose

This file implements the complete ProDOS 8 BASIC command interpreter (CI), residing at `$9A00` in memory and running in 65C02 emulation mode. It provides all disk commands (LOAD, SAVE, CATALOG, BRUN, etc.) integrated with Applesoft BASIC, handling I/O hook interception, command parsing, file buffer management, and ProDOS MLI dispatch. At 4,828 lines (6,437 annotated), this is the largest and most complex file in BASIC.SYSTEM.

The interpreter hooks into Applesoft BASIC's character I/O vectors (CSWL at $36/$37 and KSWL at $38/$39) to intercept both input and output, allowing it to process disk commands typed at the `]` prompt, redirect I/O to files and slots, and handle TRACE mode line number display.

---

## Section Map

| # | Section | Lines | Label(s) | Description |
|---|---------|-------|-----------|-------------|
| 1 | I/O Hooks | 1-250 | `CSWL hook`, `KSWL hook` | Immediate output/input interception, TRACE detection, PR#/IN# routing |
| 2 | Error Handling | 251-320 | `ERROR`, `PRTERROR`, `MLIERTBL` | Error dispatch, ONERR GOTO support, MLI-to-CI error mapping |
| 3 | Deferred I/O and EXEC | 320-600 | `EXFILE`, `CATALOG` | EXEC file reading, CATALOG directory display, date formatting |
| 4 | Token/Trace Processing | 600-870 | `TOKENS`, `DTRACE` | Deferred output hook, TRACE/NOTRACE token dispatch |
| 5 | Buffer & Memory Mgmt | 870-1550 | `GETPAGES`, `FREPAGES`, `MOVDOWN`, `MOVUP`, `ADJSTRGS` | Page allocation/free, block moves, string pointer adjustment |
| 6 | Syntax Parser | 1550-2000 | `WARMDOS`, `SYNTAX`, `SRCHTBL`, `PROCPARM`, `GETFN` | Command recognition, parameter parsing, filename extraction |
| 7 | Command Implementations | 2000-4200 | (see Command Table below) | All disk and system commands |
| 8 | Tables and Data | 4200-4828 | `SRCHTBL`, `CIERRTBL`, `MLIERTBL`, `VERNUM` | Dispatch table, error messages, version, buffer storage |

---

## I/O Hook Architecture (Section 1)

```
Applesoft BASIC
     |
     |  Character Output                    Character Input
     |  (JSR through CSWL $36/$37)          (JSR through KSWL $38/$39)
     v                                      v
+------------------+                  +------------------+
| Immediate Output |                  | Immediate Input  |
| (CI's CSWL hook) |                  | (CI's KSWL hook) |
+------------------+                  +------------------+
     |                                      |
     |  Is char '#'?                        |  EXEC active?
     |  yes/    \no                         |  yes/    \no
     v          v                           v          v
+--------+  +--------+              +---------+  +---------+
| Check  |  | Normal |              | Read    |  | Keyboard|
| TRACE  |  | Output |              | EXEC    |  | Input   |
| mode   |  | (COUT) |              | file    |  | (KIN)   |
+--------+  +--------+              +---------+  +---------+
     |                                    |
     | Stack frame from                   | EOF?
     | Applesoft TRACE?                   | yes/  \no
     | yes/     \no                       v        v
     v           v                  +---------+  +------+
+----------+  +--------+           | Close   |  | Return|
| Capture  |  | Output |           | EXEC,   |  | char  |
| line num |  | '#'    |           | resume  |  +------+
| via      |  | as-is  |           | keyboard|
| DTRACE   |  +--------+           +---------+
+----------+

PR# Slot Routing:
  OUTVECT[0..7]: per-slot output vectors (default: COUT1/$FDF0)
  INVECT[0..7]: per-slot input vectors (default: CHIN1/$FD1B)

Special Characters:
  $8D (CR):  Carriage return processing
  $83 (^C):  Break/interrupt handling
```

### TRACE Mode Detection

When Applesoft is in TRACE mode, it outputs `#` followed by the current line number before each statement. The CI detects this pattern by:

1. Intercepting `#` in the output hook
2. Inspecting the stack frame to verify the caller is Applesoft's TRACE routine (not user code printing `#`)
3. If confirmed: sets DTRACE flag, captures line number digits for display
4. If not TRACE: passes `#` through to normal screen output

---

## Error Handling Flow (Section 2)

```
  ProDOS MLI Error              CI Internal Error
       |                              |
       v                              v
+-------------+               +-------------+
| MLIERTBL    |               | CIERRTBL    |
| Translate   |               | Direct      |
| MLI code to |               | CI error    |
| CI code     |               | code        |
+-------------+               +-------------+
       |                              |
       +-------------+----------------+
                     |
                     v
              +-------------+
              |    ERROR    |
              +-------------+
                     |
          Store in ERRCODE and $DE (ASERR)
                     |
          ONERRFLG ($D8) set?
            yes/         \no
           v               v
  +----------------+   +----------+
  | Applesoft      |   | PRTERROR |
  | ONERR GOTO     |   | Print    |
  | handler at     |   | message  |
  | user's line #  |   | string   |
  +----------------+   +----------+
                              |
                              v
                        Return to
                        ] prompt
```

### MLI Error Translation Table (MLIERTBL)

Maps ProDOS 8 MLI error codes to CI-internal error indices used for message lookup:

| MLI Code | Meaning | CI Error |
|----------|---------|----------|
| $01 | Bad system call number | SYNTAX ERROR |
| $04 | Bad parameter count | SYNTAX ERROR |
| $25 | Interrupt table full | I/O ERROR |
| $27 | I/O error | I/O ERROR |
| $28 | No device connected | NO DEVICE CONNECTED |
| $2B | Write protected | WRITE PROTECTED |
| $40 | Invalid pathname | SYNTAX ERROR |
| $44 | Path not found | PATH NOT FOUND |
| $45 | Volume not found | VOLUME NOT FOUND |
| $46 | File not found | FILE NOT FOUND |
| $47 | Duplicate filename | DUPLICATE FILENAME |
| $48 | Volume full | VOLUME FULL |
| $49 | Directory full | DIRECTORY FULL |
| $4E | Access denied | ACCESS ERROR |
| $50 | File already open | FILE ALREADY OPEN |
| $52 | Not a ProDOS disk | NOT A PRODOS DISK |

---

## Deferred I/O and EXEC Processing (Section 3)

### EXEC File Reading

```
EXEC "filename"
       |
       v
  OPEN file (type TXT/$04)
  Set EXFILE flag = refnum
  Set NEWLINE mode ($C9) for CR-terminated reads
       |
       v
+---> Next input request (KSWL hook)
|          |
|     EXFILE != 0?
|       yes |
|          v
|     READ one byte from EXEC file ($CA)
|          |
|     EOF (carry set)?
|       yes/    \no
|      v          v
|  CLOSE EXEC   Return char
|  Clear EXFILE  to Applesoft
|  Resume KBD        |
|      |              |
+------+--------------+
       |
  (loop continues until EOF or error)
```

### CATALOG Display Format

```
Directory header read:
  /VOLUME.NAME

Column layout:
  NAME             TYPE  BLOCKS  MODIFIED         CREATED          EOF
  ===============  ====  ======  ===============  ===============  ======
  FILENAME         TXT      3    24-JAN-90  9:30  15-DEC-89  8:00    768
  SUBDIRECTORY     DIR      1    01-FEB-90 12:00  01-FEB-90 12:00    512
  *LOCKED.FILE     BAS      4    ...

  * prefix = locked file (access byte has write-protect set)

Date formatting: DD-MON-YY
  MON = JAN, FEB, MAR, APR, MAY, JUN, JUL, AUG, SEP, OCT, NOV, DEC
  (3-letter month abbreviation table in Section 8)

Directory traversal:
  1. READ directory header block
  2. Extract: volume name, entries_per_block, entry_length, file_count
  3. Loop through entries:
     - Skip inactive entries (storage_type = 0)
     - Format name (15 chars max, left-justified)
     - Decode file type byte to 3-char abbreviation
     - Format blocks used (right-justified)
     - Format modification date/time
     - Format EOF (file size in bytes)
  4. Follow next-block pointer until 0
```

---

## Token/Trace Processing (Section 4)

### Deferred Output Hook

When Applesoft outputs characters through the CI's CSWL hook, the deferred output path handles token-related processing:

```
Character from Applesoft
       |
       v
  Is char '#'?
    no --> output directly
    yes
       |
       v
  Validate via stack inspection:
    Is return address within Applesoft TRACE routine?
    no --> output '#' literally
    yes
       |
       v
  TOKENS dispatcher:
    TRACE token ($A4) --> set DTRACE, adjust ZTRACE
    NOTRACE token     --> clear DTRACE
    Other tokens      --> pass through to screen
```

---

## Buffer and Memory Management (Section 5)

### GETPAGES -- Page Allocator

```
GETPAGES(count)
       |
       v
  Scan MEMTABL ($BF58, 24 bytes)
  Each bit represents one 256-byte page
  Bit = 0: page free
  Bit = 1: page used
       |
  Search for 'count' consecutive free pages
       |
  Found?
    no --> RANGE ERROR
    yes
       |
       v
  Mark pages as used (set bits in MEMTABL)
  Return base address in A/X
```

### FREPAGES -- Page Deallocator

```
FREPAGES(base, count)
       |
       v
  Calculate bit positions in MEMTABL
  Clear corresponding bits (mark as free)
```

### Memory Move Operations

| Routine | Direction | Use Case |
|---------|-----------|----------|
| `MOVDOWN` | Low to high (forward) | Moving data upward in memory |
| `MOVUP` | High to low (backward) | Moving data downward (avoids overlap corruption) |
| `ADJSTRGS` | -- | Adjusts Applesoft string pointers after memory block moved |

### ADJSTRGS -- String Pointer Adjustment

After a memory block move (e.g., during CHAIN), all Applesoft string descriptors that point into the moved region must be updated:

```
For each string variable in Applesoft's variable area:
  If string pointer >= old_base AND < old_base + length:
    string pointer += (new_base - old_base)
```

---

## Syntax Parser (Section 6)

### Main Entry (WARMDOS)

```
Applesoft Warm Start ($D43F)
       |
       v
+---> WARMDOS
|      |
|      Patch CSWL/KSWL to CI's hooks
|      |
|      v
|   ] prompt displayed
|      |
|      v
|   Read input line to INBUF ($200)
|      |
|      v
|   SYNTAX parser
|      |
|      v
|   Command recognized?
|     yes/        \no
|    v              v
|   PROCPARM     EXTRNCMD hook
|   Parse params   External cmd?
|      |           yes/    \no
|      v          v          v
|   CALLCMD    Execute    SYNTAX ERROR
|   (JMP to     external
|   handler)    command
|      |
+------+ (return to prompt)
```

### SRCHTBL Format

The command search table is a sequential list of entries:

```
Entry format:
  Byte 0:      Length of command name (1-7)
  Bytes 1..N:  Command name characters (high ASCII)
  Byte N+1:    Handler address low byte
  Byte N+2:    Handler address high byte
  Byte N+3:    PBITS low byte (parameter bit flags)
  Byte N+4:    PBITS high byte / FBITS

Table terminator: $00 length byte
```

### Parameter Bit Fields (PBITS/FBITS)

**PBITS (first byte) -- What parameters to parse:**

| Bit | Flag | Meaning |
|-----|------|---------|
| $01 | FN1 | Parse primary filename |
| $02 | FN2 | Parse secondary filename (for RENAME) |
| $04 | T | File type parameter (,T xxx) |
| $08 | CR | Create allowed flag |
| $10 | FNOPT | Filename is optional |
| $20 | -- | (reserved) |
| $40 | -- | (reserved) |
| $80 | PFIX | Prefix required (prepend current prefix) |

**FBITS (second byte) -- Additional parameter types:**

| Bit | Flag | Meaning |
|-----|------|---------|
| $01 | A | Address parameter (,A $xxxx) |
| $02 | B | Byte/value parameter (,B xx) |
| $04 | E | End address (,E $xxxx) |
| $08 | L | Length parameter (,L $xxxx) |
| $10 | @ | Line number (,@ nnn) |
| $20 | S | Slot parameter (,S n) |
| $40 | D | Drive parameter (,D n) |
| $80 | F/R | Field/Record parameter |

### GETFN -- Filename Parser

```
Input: pointer into INBUF at current position
Output: Pascal-format pathname in FBUF

Parsing rules:
  1. Skip leading spaces
  2. If starts with '"': quoted name (read until closing '"')
  3. Otherwise: unquoted (read until space, comma, or CR)
  4. Convert to Pascal string (length byte + chars)
  5. If PFIX bit set and name doesn't start with '/':
     Prepend current prefix path
```

### Hex Number Parser

```
Parse hex value: '$' followed by hex digits
  Accumulate into 16-bit result
  Valid digits: 0-9, A-F (case insensitive)
  Terminators: space, comma, CR
  Used for: A=address, L=length, E=end, B=byte parameters
```

---

## Command Implementations (Section 7)

### Command Dispatch Table

| Command | PBITS | FBITS | Handler | Description |
|---------|-------|-------|---------|-------------|
| RUN | FN1+FNOPT | -- | RUN | Load and execute BASIC/INT/BIN program |
| LOAD | FN1 | -- | LOAD | Load BASIC program without executing |
| SAVE | FN1 | -- | SAVE | Save current program to disk |
| BSAVE | FN1 | A+L | BSAVE | Save binary (address + length required) |
| BLOAD | FN1 | A | BLOAD | Load binary to address |
| BRUN | FN1 | A | BRUN | Load binary and JMP to it |
| CATALOG | FNOPT+PFIX | S+D | CATALOG | Directory listing |
| CAT | FNOPT+PFIX | S+D | CATALOG | Alias for CATALOG |
| OPEN | FN1 | -- | OPEN | Open file, allocate 1K buffer |
| CLOSE | FN1+FNOPT | -- | CLOSE | Close file(s), free buffer(s) |
| READ | FN1 | -- | READ | Read from open file |
| WRITE | FN1 | -- | WRITE | Write to open file |
| APPEND | FN1 | -- | APPEND | Open file positioned at EOF |
| EXEC | FN1 | -- | EXEC | Execute text file as command stream |
| DELETE | FN1 | -- | DELETE | Remove file (ProDOS DESTROY $C1) |
| RENAME | FN1+FN2 | -- | RENAME | Rename file (ProDOS RENAME $C2) |
| LOCK | FN1 | -- | LOCK | Set write-protect attribute |
| UNLOCK | FN1 | -- | UNLOCK | Clear write-protect attribute |
| CREATE | FN1 | T | CREATE | Create new file with optional type |
| VERIFY | FN1 | -- | VERIFY | Read file to verify integrity |
| PREFIX | FNOPT+PFIX | -- | PREFIX | Set/display current prefix |
| IN# | -- | S | IN_NUM | Redirect input to slot device |
| PR# | -- | S | PR_NUM | Redirect output to slot device |
| MAXFILES | -- | -- | MAXFILES | Set max open files (allocate buffers) |
| FP | -- | -- | FP | Switch to Applesoft BASIC |
| INT | -- | -- | INT | Switch to Integer BASIC |
| FRE | -- | -- | FRE | Display free memory |
| MON | -- | -- | MON | Enable I/O monitoring (C, I, O flags) |
| NOMON | -- | -- | NOMON | Disable I/O monitoring |
| TRACE | -- | -- | TRACE | Enable BASIC line tracing |
| NOTRACE | -- | -- | NOTRACE | Disable BASIC line tracing |
| BYE | -- | -- | BYE | Quit to ProDOS launcher ($65 QUIT) |
| MTR | -- | -- | MTR | Enter Machine Language Monitor |
| CHAIN | FN1 | @ | CHAIN | Load program preserving variables |

### RUN/LOAD Algorithm

```
RUN "FILENAME"
       |
       v
  GETFN: parse filename
       |
       v
  GET_FILE_INFO ($C4):
    Read file type, aux type, EOF
       |
       v
  File type?
    $FC (BAS) --> Load Applesoft program
    $FA (INT) --> Load Integer BASIC program
    $06 (BIN) --> Load binary and execute
    other     --> FILE TYPE MISMATCH error
       |
       v
  [For BAS/INT]:
  OPEN file ($C8)
       |
       v
  READ entire file ($CA) into:
    BAS: BEGPROG ($67) ... adjusts ENDPROG ($AF), HIMEM ($73)
    INT: Integer BASIC program area
       |
       v
  CLOSE file ($CC)
       |
       v
  RUN: JMP RUNBASIC ($D7D2)  -- or --  LOAD: return to ] prompt
```

### BSAVE/BLOAD/BRUN

```
BSAVE "FILE",A$2000,L$1000
       |
       v
  CREATE file type BIN ($06) if not exists
  OPEN file
  WRITE from address A for length L
  CLOSE file
  (aux_type set to load address)

BLOAD "FILE",A$4000
       |
       v
  GET_FILE_INFO (get aux_type = default load addr)
  OPEN file
  READ to address A (or aux_type if A not specified)
  CLOSE file

BRUN "FILE",A$6000
       |
       v
  BLOAD the file
  JMP to load address
```

### OPEN/CLOSE and File Buffer Management

```
OPEN "FILENAME"
       |
       v
  Find free slot in REFNUMS[0..7]
       |
  No free slot? --> TOO MANY FILES OPEN
       |
       v
  GETPAGES(4): allocate 1K (4 pages) buffer
       |
  No memory? --> OUT OF MEMORY
       |
       v
  ProDOS OPEN ($C8) with buffer address
  Store refnum in REFNUMS[slot]
  Store buffer address in BUFADRS[slot]
  Store pathname in FILNAMES[slot]

CLOSE "FILENAME"  (or CLOSE with no args = close all)
       |
       v
  Find matching refnum in REFNUMS[]
       |
       v
  ProDOS CLOSE ($CC)
  FREPAGES(4): free the 1K buffer
  Clear REFNUMS[slot] and BUFADRS[slot]
```

### CHAIN Algorithm

```
CHAIN "NEWPROG",@1000
       |
       v
  1. Parse target filename and optional start line (@)
       |
       v
  2. VARPACKER: Save current variables
     - Pack Applesoft variables (reals, integers, strings)
     - Store packed data in temporary area above HIMEM
       |
       v
  3. Load new program (same as LOAD):
     - OPEN, READ to BEGPROG, CLOSE
     - Adjust ENDPROG, HIMEM
       |
       v
  4. Restore saved variables:
     - Unpack variables into new program's variable area
     - Starts after new program's ENDPROG
       |
       v
  5. ADJSTRGS: Fix string pointers
     - All string descriptors pointing to old locations
       updated to reflect new memory layout
       |
       v
  6. Begin execution:
     - If @ specified: GOTO line number
     - Otherwise: start from first line
```

### PREFIX Command

```
PREFIX               (no argument: display current prefix)
       |
       v
  GET_PREFIX ($C7)
  Print pathname
  Return

PREFIX "/NEW/PATH"   (with argument: set new prefix)
       |
       v
  GETFN: parse pathname
  SET_PREFIX ($C6)
  Return (or PATH NOT FOUND error)
```

### PR# and IN# (I/O Redirection)

```
PR# n  (n = 0-7)
       |
       v
  n == 0?
    yes --> Restore default output (COUT1/$FDF0)
    no  --> Set VECTOUT = OUTVECT[n]
            Activate slot n ROM I/O routine

IN# n  (n = 0-7)
       |
       v
  n == 0?
    yes --> Restore default input (keyboard)
    no  --> Set VECTIN = INVECT[n]
            Activate slot n ROM input routine
```

---

## Tables and Data (Section 8)

### Error Message Table

High-ASCII strings, indexed by CI error code:

| Code | Message |
|------|---------|
| 0 | (no error) |
| 1 | SYNTAX ERROR |
| 2 | FILE NOT FOUND |
| 3 | VOLUME NOT FOUND |
| 4 | I/O ERROR |
| 5 | DUPLICATE FILENAME |
| 6 | VOLUME FULL |
| 7 | DIRECTORY FULL |
| 8 | FILE TYPE MISMATCH |
| 9 | RANGE ERROR |
| 10 | WRITE PROTECTED |
| 11 | ACCESS ERROR |
| 12 | FILE ALREADY OPEN |
| 13 | NOT A PRODOS DISK |
| 14 | NO DEVICE CONNECTED |
| 15 | PATH NOT FOUND |
| 16 | OUT OF MEMORY |
| 17 | TOO MANY FILES OPEN |

### Version and Constants

```
VERNUM = $05          Version 1.5
MAXFILES_DEFAULT = 3  Default max open files
BUFSIZE = $0400       1K per file buffer (4 pages)
MAX_OPEN = 8          Maximum simultaneous open files
```

### Buffer Storage Layout

```
BUFADRS[0..7]:   8 words -- base addresses of allocated 1K file buffers
REFNUMS[0..7]:   8 bytes -- ProDOS file reference numbers (0 = unused)
FILNAMES[0..7]:  8 * 65 bytes -- stored pathnames for open files
TXBUF:           $41 bytes -- temporary work buffer for I/O operations
```

---

## ProDOS 8 Integration

### GOSYSTEM -- Central MLI Wrapper

```
GOSYSTEM:
  PHP              ; Save processor status
  SEI              ; Disable interrupts during MLI call
  JSR $BF00        ; ProDOS MLI entry point
  DC.B cmdcode     ; (set by caller)
  DC.W parmlist    ; (set by caller)
  BCS error        ; Carry set = error
  PLP              ; Restore status
  RTS              ; Success return

  error:
  PLP
  JMP ERROR        ; Route to error handler
```

### Key ProDOS Global Page Locations

| Address | Name | Purpose |
|---------|------|---------|
| $BF00 | MLI | Machine Language Interface entry |
| $BF30 | GLBDEV | Boot device number |
| $BF58 | MEMTABL | 24-byte memory page bitmap |
| $BFFD | IVERSION | Interpreter version storage |

### MLI Call Patterns Used

```
File Operations:
  CREATE ($C0):   pathname, access, file_type, aux_type, storage
  DESTROY ($C1):  pathname
  RENAME ($C2):   old_pathname, new_pathname
  SET_FILE_INFO ($C3): pathname, access (for LOCK/UNLOCK)
  GET_FILE_INFO ($C4): pathname -> type, aux, blocks, mod_date, eof
  OPEN ($C8):     pathname, io_buffer -> refnum
  READ ($CA):     refnum, data_buffer, request_count -> transfer_count
  WRITE ($CB):    refnum, data_buffer, request_count
  CLOSE ($CC):    refnum (0 = close all)
  SET_MARK ($CE): refnum, position (for APPEND: set to EOF)
  GET_EOF ($D1):  refnum -> eof (3 bytes)

Directory Operations:
  ONLINE ($C5):   unit_num -> volume_name (for CATALOG)
  SET_PREFIX ($C6): pathname
  GET_PREFIX ($C7): -> pathname buffer

System Operations:
  QUIT ($65):     BYE command -> return to ProDOS launcher
```

---

## Memory Map Context

```
$0000-$00FF: Zero page (Applesoft + CI variables)
  $36-$37:   CSWL -- character output vector (hooked by CI)
  $38-$39:   KSWL -- character input vector (hooked by CI)
  $67-$68:   BEGPROG -- start of Applesoft program
  $69-$6A:   LOMEM -- start of variable space
  $73-$74:   HIMEM -- top of string storage
  $AF-$B0:   ENDPROG -- end of Applesoft program
  $D8:       ONERRFLG -- ONERR GOTO active flag
  $DE:       ASERR -- Applesoft error code mirror

$0200-$02FF: INBUF -- Input buffer (80 chars max)

$0300-$03FF: I/O vectors and system scratch

$0800-$95FF: Applesoft program, variables, strings

$9A00-$BCFF: MAIN -- Command interpreter (this file)
  $9A00:     I/O hooks entry
  ...
  $BC00+:    Tables, error messages, buffer storage

$BE00-$BEFF: GLOBALS -- Entry points, I/O vector tables

$BF00-$BFFF: ProDOS 8 Global Page
```

---

## Key Algorithms Detail

### Command Dispatch Sequence

```
Step 1: SYNTAX reads from INBUF ($200)
           |
           v
Step 2: Skip leading spaces (CMP #$A0)
           |
           v
Step 3: Get first character, begin SRCHTBL search
           |
           v
Step 4: For each SRCHTBL entry:
           Load length byte
           Compare N characters against input
           Match? --> Step 5
           No match --> advance to next entry
           End of table ($00) --> try EXTRNCMD
           |
           v
Step 5: Load PBITS and FBITS from table entry
           |
           v
Step 6: PROCPARM: parse parameters based on bit flags
           For each set bit in PBITS:
             FN1 ($01) --> GETFN for primary filename
             FN2 ($02) --> GETFN for secondary filename
             T ($04)   --> parse ",T xxx" file type
           For each set bit in FBITS:
             A ($01)   --> parse ",A $xxxx" address
             L ($08)   --> parse ",L $xxxx" length
             S ($20)   --> parse ",S n" slot
             D ($40)   --> parse ",D n" drive
           |
           v
Step 7: CALLCMD: JMP (handler_address)
```

### File Buffer Allocation Strategy

```
Available memory pages tracked in MEMTABL ($BF58):
  24 bytes = 192 bits = 192 pages = $C0 pages ($00-$BF)
  Pages $00-$01: always used (zero page, stack)
  Pages $02-$07: always used (text screen, I/O buf)
  Pages $08-$95: program area (dynamic)
  Pages $9A-$BC: CI itself (always used)
  Pages $BE-$BF: GLOBALS + ProDOS global page

GETPAGES strategy:
  1. Start scanning from lowest page
  2. Find first run of N consecutive free bits
  3. Mark all N bits as used
  4. Return base page number * $100

FREPAGES:
  1. Convert base address to page number
  2. Clear N consecutive bits in MEMTABL
  3. Pages now available for reallocation

Each OPEN allocates 4 pages (1K buffer) from this pool.
MAXFILES pre-allocates N*4 pages at startup to reserve space.
```

---

## Cross-References

| File | Relationship |
|------|-------------|
| `EQUATES` | All constants: MLI command codes, file type codes, error codes, zero-page addresses |
| `GLOBALS` | Entry points (WARMDOS, SYNTAX, ERROR), I/O vector tables, parameter block storage |
| `LOADER` | Bootstrap that relocates MAIN to $9A00, initializes MEMTABL, patches vectors |
| ProDOS 8 ($BF00) | MLI interface: all file operations dispatched through GOSYSTEM wrapper |
| Applesoft ROM ($D000+) | BASIC interpreter: program storage, variable management, TRACE, RUN entry ($D7D2) |

---

## Historical Notes

- The CI dates from 1983 (Dale M. Arends, original ProDOS release) and was incrementally patched through 1993 for System 6.0
- The MTR (MoniToR) command was added in version 1.3 (1989, Lee Collings) for debugging
- CHAIN preserves variables across program loads -- a feature inherited from DOS 3.3 compatibility requirements
- The EXTRNCMD hook at $BE06 allows external command files (type CMD/$F0) to extend the command set without modifying MAIN
- VARPACKER (used by CHAIN) must handle three Applesoft variable types: real (5 bytes), integer (2 bytes), and string descriptors (3 bytes: length + pointer)
- Version 1.5 ($05 in VERNUM) is the final release, shipped with Apple IIGS System 6.0 and Apple IIe/IIc ProDOS 8 v2.x
- The slot-based I/O routing (PR#/IN#) maps directly to the Apple II peripheral slot architecture where each slot ($C100-$C700) contains a device ROM
