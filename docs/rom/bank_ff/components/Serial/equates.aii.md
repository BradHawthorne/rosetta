# equates.aii -- Constants and Hardware Definitions

| Property | Value |
|----------|-------|
| Component | equates.aii -- Constants and Hardware Definitions |
| Location | Bank $FF |
| Address Range | $FF0000 - $FF1C05 |
| Size | 7,174 bytes |


## Purpose

This file defines every symbolic constant used by the serial firmware: hardware register addresses, screenhole storage layout, mode flag bitmasks, SCC register locations, bank $E1 persistent storage, queue data structures, baud rate divisor tables, Battery RAM defaults, and zero-page usage. It is `INCLUDE`d early in `SERIAL.aii` so that all subsequent code can reference these symbols.

## Screenhole Storage Architecture

### The Base-$C1 Indexing Trick

The Apple IIGS text screen memory has "holes" -- bytes within the screen buffer address space that are not displayed. The firmware exploits these as per-port storage by using the slot number ($C1 or $C2) as an index offset:

```
Absolute Address    EQU Definition       Port 1 (X=$C1)   Port 2 (X=$C2)
────────────────    ──────────────       ──────────────    ──────────────
$0479, $047A        TEMP = $479-$C1       LDA TEMP,X        LDA TEMP,X
$04F9, $04FA        ESCHAR = $4F9-$C1     → accesses        → accesses
$0579, $057A        SERMODE = $579-$C1      $0479+$C1         $0479+$C2
  ...                  ...                  = $053A           = $053B
```

By subtracting $C1 from the base address in the EQU, the firmware can use `LDA label,X` with X = $C1 or $C2 to reach either port's storage in the same instruction. This eliminates branching or duplicate code for the two-port driver.

### Screenhole Map

| Hole Address (Port 1/2) | Symbol | Purpose |
|--------------------------|--------|---------|
| $0479 / $047A | `TEMP` | Temporary for command parser |
| $04F9 / $04FA | `ESCHAR` | Current escape character (default ^A) |
| $0579 / $057A | `SERMODE` | Primary mode flags |
| $05F9 / $05FA | `SERMODE3` | Extended mode flags |
| $0679 / $067A | `SERMODE2` | Secondary mode flags |
| $06F9 / $06FA | `PWDTH` | Printer width (columns before auto-CR) |
| $0779 / $077A | `COL` | Current output column counter |
| $07F9 / $07FA | `FLAGS` | Control flags (echo, LF, XON/XOFF, etc.) |

## Mode Flag Registers

The firmware maintains four flag bytes per port. Each bit enables/disables a specific behavior.

### FLAGS ($07F9/$07FA indexed)

```
Bit 7  ECHOMASK     %10000000  Video echo enabled
Bit 6  GENLFMASK    %01000000  Generate LF after CR
Bit 5  XMASK        %00100000  XON/XOFF handshaking enabled
Bit 4  KEYMASK      %00010000  Find keyboard (poll for input)
Bit 3  MASKLFMASK   %00001000  Mask (absorb) incoming linefeeds
Bit 2  DSRHSMASK    %00000100  DSR handshake for Tx enabled
Bit 1  WAITXMASK    %00000010  Awaiting XON (Tx paused)
Bit 0  COMMMASK     %00000001  Command processing enabled
```

### SERMODE2 ($0679/$067A indexed)

```
Bit 7  NFLAGMASK    %10000000  (N-flag related)
Bit 6  BFRNGMASK    %01000000  Buffering mode active
Bit 5  DCDHSMASK    %00100000  DCD handshake for Tx enabled
Bit 4  CHRBUFMASK   %00010000  One-byte buffer contains valid data
Bit 3  CRSTUFFMASK  %00001000  Column overflow CR stuffing enabled
Bit 2  INFLOMASK    %00000100  Input flow halted (XOFF sent)
Bit 1  OUTFLOMASK   %00000010  Output flow halted (XOFF received)
Bit 0  BRPMASK      %00000001  Background recharge print active
```

### SERMODE3 ($05F9/$05FA indexed)

```
Bit 7  CSDMASK      %10000000  Command sequence disable
Bit 6-4 RCVERRMASK  %01110000  Receive error code (3 bits)
Bit 3  BTABMASK     %00001000  BASIC tabbing mode active
Bit 2  BASICMASK    %00000100  BASIC formatting mode active
Bit 1  EMASK        %00000010  Error suppression defeat
Bit 0  (unused)
```

### SERMODE ($0579/$057A indexed)

Used by the command parser for transient state during escape sequence processing.

## SCC Hardware Registers

### Base Addresses

```
SCCCMD   = $BFFD    SCC command/status register base
SCCDATA  = $BFFF    SCC data register base

Port 1 (Channel B, Modem):   offset $3C
  Command: $BFFD + $3C = $C039
  Data:    $BFFF + $3C = $C03B

Port 2 (Channel A, Printer):  offset $3B
  Command: $BFFD + $3B = $C038
  Data:    $BFFF + $3B = $C03A
```

The offset values ($3C/$3B) are stored in `FFDevLbl` and loaded into Y for indirect hardware access. This allows the same driver code to address either SCC channel by varying the Y index.

## Bank $E1 Persistent Storage Map

All per-port persistent state lives in bank $E1, which survives warm reboots. The layout uses `EQUSECT`/`EQUORG`/`EQUDS` directives to define a memory map without generating code.

```
$E10FFC ┌──────────────────────────────────────────┐
        │ SpeedStore [2 bytes]                     │  CPU speed at entry (per port)
        │ FirstTime  [2 bytes]                     │  First-access flag (per port)
$E1158A ├──────────────────────────────────────────┤
        │ NUMBER     [1 byte]                      │  Numeric accumulator (commands)
        │ OLDCUR     [1 byte]                      │  Saved cursor (command mode)
        │ OLDCUR2    [1 byte]                      │  Saved cursor (terminal mode)
$E1158E ├──────────────────────────────────────────┤  (indexed by $3B/$3C)
        │ WR3  [2 bytes]                           │  SCC Write Reg 3 shadow
        │ WR4  [2 bytes]                           │  SCC Write Reg 4 shadow
        │ WR5  [2 bytes]                           │  SCC Write Reg 5 shadow
        │ WRCD [2 bytes]                           │  SCC Write Reg 12/13 shadow
$E11596 ├──────────────────────────────────────────┤  (indexed by $C1/$C2)
        │ ApTalkFlag    [2 bytes]                  │  AppleTalk owns channel?
        │ OneByteBuf    [2 bytes]                  │  XON/XOFF single-char buffer
        │ SaveHeartbeat [4 bytes, 2 words]         │  Tick count at last Rx
        │ UserInt       [2 bytes]                  │  User interrupt config
        │ OldRR0        [2 bytes]                  │  Previous RR0 for change detect
        │ Dishonesty    [2 bytes]                  │  Status override flag
$E115A4 ├──────────────────────────────────────────┤
        │ RchgAdr1 [3 bytes]                       │  BG print recharge addr (port 1)
        │ RchgAdr2 [3 bytes]                       │  BG print recharge addr (port 2)
$E115C1 ├──────────────────────────────────────────┤
        │ CompVect1 [4 bytes]                      │  Interrupt completion (port 1)
        │ CompVect2 [4 bytes]                      │  Interrupt completion (port 2)
        │ BID       [4 bytes]                      │  Memory Manager buffer IDs
$E11DD8 ├──────────────────────────────────────────┤
        │ Queue structures (see below)             │
$E11E00 ├──────────────────────────────────────────┤
        │ Default I/O Buffer 1 [256 bytes]         │  Port 1 ring buffer
$E11F00 ├──────────────────────────────────────────┤
        │ Default I/O Buffer 2 [256 bytes]         │  Port 2 ring buffer
$E11FFF └──────────────────────────────────────────┘
```

### SCC Register Shadow Indexing

The WR3/WR4/WR5/WRCD shadows are indexed by $3B (port 2, Ch A) and $3C (port 1, Ch B) -- the same offsets used for SCC hardware access. This allows one codepath to shadow-update and hardware-write in the same loop iteration.

## Queue Data Structure

Each queue is a ring buffer descriptor at $E11DD8:

```
Offset  Field   Size    Description
──────  ─────   ────    ───────────
+0      QBASE   word    Start address of buffer memory
+2      (hi)    word    High word of buffer address (bank byte)
+4      QBLEN   word    Buffer length in bytes
+6      QHEAD   word    Read pointer (consumer)
+8      QTAIL   word    Write pointer (producer)

Ring buffer operation:
  Enqueue:  buffer[QTAIL] = byte; QTAIL = (QTAIL + 1) MOD QBLEN
  Dequeue:  byte = buffer[QHEAD]; QHEAD = (QHEAD + 1) MOD QBLEN
  Empty:    QHEAD == QTAIL
  Full:     (QTAIL + 1) MOD QBLEN == QHEAD
```

The firmware maintains four queues (Tx and Rx for each port). Default buffer size is 256 bytes per port (`E1BUFFER1`/`E1BUFFER2`), but the `^AB E` command can allocate 4 KB (`BUFSIZE = $1000`) via the Memory Manager.

## Baud Rate Divisor Table

The SCC uses a 16-bit divisor written to WR12 (low) and WR13 (high) to set the baud rate generator:

```
Baud Rate    Divisor    Symbol
─────────    ───────    ──────
19200           4       BD19200
 9600          10       BD9600
 7200          14       BD7200
 4800          22       BD4800
 3600          30       BD3600
 2400          46       BD2400
 1800          62       BD1800
 1200          94       BD1200
  600         190       BD600
  300         382       BD300
  150         766       BD150
  134.5       855       BD134
  109.92     1045       BD109
   75        1534       BD75
   50        2302       BD50
```

Formula: `Divisor = (Clock / (2 * BaudRate * ClockMode)) - 2`, where Clock = 3.6864 MHz (IIGS SCC oscillator) and ClockMode = 16 (WR4 setting).

## Battery RAM Defaults Layout

Port configuration defaults are stored in Battery RAM at `$E102C0` (port 1) and `$E102CC` (port 2). Each port has a 12-byte parameter block:

| Index | Symbol | Meaning | Typical Default |
|-------|--------|---------|-----------------|
| 0 | `DEFTYPE` | Port type (modem/printer) | 0=modem, 1=printer |
| 1 | `DEFLEN` | Characters before forced CR | 0 (unlimited) |
| 2 | `DEFDLF` | Absorb LFs after CRs | 0 (no) |
| 3 | `DEFALF` | Send LFs after CRs | 0 (no) |
| 4 | `DEFECHO` | Echo chars to screen | 0 (no) |
| 5 | `DEFBUFF` | Enable buffering | 0 (no) |
| 6 | `DEFBAUD` | Baud rate code | 10 (9600) |
| 7 | `DEFDFORM` | Data format (bits/stop) | varies |
| 8 | `DEFPARITY` | Parity setting | 0 (none) |
| 9 | `DEFDCDHS` | DCD handshake enable | 0 (no) |
| 10 | `DEFDSRHS` | DSR handshake enable | 0 (no) |
| 11 | `DEFXONHS` | XON/XOFF handshake enable | 0 (no) |

These are read by the `DEFAULT` routine on first port access (`FirstTime` flag) and used to program the SCC and set initial mode flags.

## Character Constants

```
LFEED   = $8A    Linefeed (with high bit set, Apple II convention)
XON     = $91    XON with high bit set
XOFF    = $93    XOFF with high bit set
NEWXON  = $11    XON without high bit (for 8-bit clean protocols)
NEWXOFF = $13    XOFF without high bit
CMDCUR  = '?'    Cursor shown in command mode
TERMCUR = '_'    Cursor shown in terminal mode
```

## Zero-Page Usage

The firmware uses standard Apple II zero-page locations for text window management:

| Address | Symbol | Purpose |
|---------|--------|---------|
| $20 | `WNDLFT` | Left edge of text window |
| $21 | `WNDWDTH` | Width of text window |
| $22 | `WNDTOP` | Top of text window |
| $23 | `WNDBTM` | Bottom of text window |
| $24 | `CH` | Cursor horizontal position |
| $25 | `CV` | Cursor vertical position |
| $28 | `BASL` | Base address of current screen line |
| $36-$37 | `CSWL/H` | Character output hook vector |
| $38-$39 | `KSWL/H` | Character input hook vector |

## System I/O Soft Switches

| Address | Symbol | Purpose |
|---------|--------|---------|
| $C006 | `SETSLOTCXROM` | Map slot ROM to $C100-$C7FF |
| $C007 | `SETINTCXROM` | Map internal ROM to $C100-$C7FF |
| $C015 | `RDCXROM` | Read current CX ROM mapping |
| $C01F | `RD80VID` | Read 80-column video state |
| $C036 | `CYAREG` | Speed register (bit 7 = fast) |
| $C068 | `STATEREG` | State register (memory mapping) |

## Patch and Vector Addresses

The firmware uses RAM vectors for extensibility:

| Address | Symbol | Purpose |
|---------|--------|---------|
| $E1020C | `SERBASPATCH` | BASIC interface patch vector |
| $E10210 | `SERPASPATCH` | Pascal interface patch vector |
| $E10214 | `SEREXTPATCH` | Extended interface patch vector |
| $E11000 | `ASEXT` | AppleSoft extended vector |
| $E11004 | `ASBAS` | AppleSoft BASIC vector |
| $E11008 | `ASPAS` | AppleSoft Pascal vector |

These allow system patches or third-party extensions to intercept serial firmware calls without modifying ROM.