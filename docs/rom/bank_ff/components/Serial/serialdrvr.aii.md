# serialdrvr.aii -- Apple IIGS Serial Firmware Main Driver

| Property | Value |
|----------|-------|
| Component | serialdrvr.aii -- Apple IIGS Serial Firmware Main Driver |
| Location | Bank $FF |
| Address Range | $FF0000 - $FF1C05 |
| Size | 7,174 bytes |


## Overview

This file (4539 lines, 12 TITLE sections) implements the complete serial communications
driver for the Apple IIGS, residing in ROM bank $FF. It drives the Zilog Z8530 SCC
(Serial Communications Controller) for two built-in serial ports:

- **Port 1 (Modem)**: Slot $C1, SCC Channel B, hardware offset $3C
- **Port 2 (Printer)**: Slot $C2, SCC Channel A, hardware offset $3B

The driver provides three progressively-capable interface layers -- BASIC, Pascal, and
Extended -- all sharing a common core of SCC access, buffering, and interrupt routines.

Author: Michael Askins (MSA), Apple Computer Inc., 1986.

## Section Map

| # | Lines | Title | Purpose |
|---|-------|-------|---------|
| 1 | 1-501 | Basic Support | PR#/IN# entry, terminal mode, tabbing, echo |
| 2 | 502-691 | Pascal Support | Device protocol: Init/Read/Write/Status |
| 3 | 692-1019 | Serial Output Routines | Character Tx: SEROUT, buffered/unbuffered paths |
| 4 | 1020-1252 | Serial Input Routines | Character Rx: XRDSER, GETDATA, flow control |
| 5 | 1253-2166 | Command Processor | ^A escape sequence parser and all command handlers |
| 6 | 2167-2499 | Extended Serial Interface | Advanced API: ModeBits, Buffer, Queue, Interrupt |
| 7 | 2500-2823 | Serial Interrupt Handler | SCC ISR: Rx/Tx/ExtStatus dispatch, completion vectors |
| 8 | 2824-3215 | Interrupt Support | EnableInt, DisableInt, IntKill, ChgHS, recharge |
| 9 | 3216-3658 | Buffering Support | EnQueue/DeQueue, QSpace/QLength, ResetQs |
| 10 | 3659-4131 | Set Initial Register Values | DEFAULT, InitSerial, SetBaud, Battery RAM |
| 11 | 4132-4361 | SCC Support Routines | ReadSCC, WriteSCC, ResetSCC, GetStat, FlagOBB |
| 12 | 4362-4539 | Extended Xface Hardware Calls | PORT, SCC, DTR, BaudTables, AT dispatch vectors |

## Architecture

### Three Interface Layers

```
 APPLICATION LAYER
 =================
  Applesoft BASIC         Pascal Device          Tool/Direct
  PR#n / IN#n             Init/Read/Write/Stat   JSL to Extended
       |                        |                      |
       v                        v                      v
 +----------+            +----------+            +-----------+
 | BASIC    |            | PASCAL   |            | EXTDISPATCH|
 | $CN00/05 |            | Y=$nx    |            | Param block|
 | /07 entry|            | dispatch |            | dispatch   |
 +----+-----+            +----+-----+            +-----+-----+
      |                       |                        |
      +-----------+-----------+------------------------+
                  |
                  v
 COMMON DRIVER CORE (Bank $FF)
 ==============================
  SEROUT (Tx)  <-->  Command Processor (^A sequences)
  XRDSER (Rx)  <-->  Flow Control (XON/XOFF, DSR, DCD)
       |                    |
       v                    v
 +----------+        +-----------+
 | Buffered |        | Unbuffered|
 | (ISR +   |        | (polled   |
 |  queues) |        |  I/O)     |
 +----+-----+        +-----+----+
      |                     |
      +----------+----------+
                 |
                 v
 HARDWARE LAYER
 ==============
 +--------------------------------------------+
 | SCC (Z8530) via ReadSCC / WriteSCC         |
 |   $C039/$C03B (Port 1 Ch B cmd/data)      |
 |   $C038/$C03A (Port 2 Ch A cmd/data)      |
 +--------------------------------------------+
          |                    |
          v                    v
 +----------------+    +----------------+
 | AppleTalk      |    | Direct SCC     |
 | (ATOut/ATIn)   |    | Register I/O   |
 | if ApTalkFlag  |    | if serial mode |
 +----------------+    +----------------+
```

### Data Flow: Transmit Path

```
 Application
      |
      v
 SEROUT ------> COMMAND (^A escape check)
      |              |
      |         [consumed]  --> command action
      |
      v
 Echo to video? ---(yes)---> COUT1
      |
      v
 Buffering on?
      |              |
    (yes)          (no)
      |              |
      v              v
 Queue empty    SEROUT3
 + Tx ready     (poll HardCheck
 + not halted?   until DSR/DCD/
      |          TxReady all OK)
    (yes)  (no)       |
      |     |         v
      |     v      NOCHECK
      |   MSER       |
      |  (EnQueue    v
      |   retry      +-- Column count
      |   loop)      +-- XON/XOFF inline check (unbuffered only)
      |     |        +-- ApTalkFlag? --> ATOut (JSL $E1102A)
      |     |        |               --> STA SCCData,y
      |     |        v
      |     |     CR? + GenLF? --> recursive LF send
      |     |
      v     v
 SCC Data Register
```

### Data Flow: Receive Path

```
 SCC Rx Holding Register
      |
      +----[Buffered mode]----+----[Unbuffered mode]----+
      |                       |                         |
      v                       v                         v
 ISR (SERPINT)           XRDSER                    XRDSER
      |                  checks OneByteBuf         polls RR0 bit 0
      v                  then polls SCC                 |
 GETDATA                      |                         v
  +- AppleTalk? ATIn          v                    GETDATA
  +- CheckError (RR1)    DeQueue (CLC)             (same path)
  +- LF filter                |
  +- XON -> clear WaitX       v
  +- XOFF -> set WaitX   soft underflow?
      |                   (V=1 if <25% full)
      v                        |
 EnQueue (CLC)                 v
  +- hard overflow (C=1)  ChgHS: reassert
  |  char lost            XON / RTS / DTR
  +- soft overflow (V=1)       |
  |  > 75% full                v
  v                       Character to
 ChgHS: disassert         Application
 XOFF / RTS / DTR
      |
      v
 More Rx chars?
 (loop on RR0 bit 0)
```

### Interrupt Handler Dispatch (SERPINT)

```
 System Interrupt Dispatcher
      |
      v
 SERPINT: save StateReg, clear Dishonesty[C1,C2]
      |
      v
 NEXTINT: Read RR3 (Ch A only has both channels' pending bits)
      |
      +-- bits 5-3 set? --> Port 1 (shift >>3 to normalize)
      +-- bits 2-0 set? --> Port 2 (already in position)
      +-- all zero? ------> LASTWORD (check completions, exit)
      |
      v
 Buffering enabled for this port?
      |
    (no) --> exit with C=1 (not handled)
      |
    (yes)
      v
 Update Dishonesty: (current RR0) XOR (OldRR0) AND (UserInt mask)
      |
      v
 Dispatch on interrupt type (bits 2,1,0 after normalization):
      |
      +-- bit 0: Ext/Status --> Reset WR15 zero-count, HardCheck,
      |                          Reset Ext/Stat latch, try Tx resume
      |
      +-- bit 1: Tx Empty ----> Reset Tx Int Pending, check OutFlo
      |                          and WaitX, DeQueue(SEC), STA SCCData
      |                          If queue empty + BRP: FPlusR recharge
      |
      +-- bit 2: Rx Char -----> GetData, EnQueue(CLC), timestamp,
                                 soft overflow? ChgHS(SEC), loop on RR0
```

## Ring Buffer Queue System

Four queues are maintained (Rx/Tx for each port) in bank $E1:

```
 Queue Structure (per queue, at $E11DD8+):
 +--------+--------+--------+--------+
 | QBase  | QBLen  | QHead  | QTail  |
 | (4 B)  | (2 B)  | (2 B)  | (2 B)  |
 +--------+--------+--------+--------+
   Buffer    Buffer    Read      Write
   address   size      pointer   pointer

 Ring buffer operation:
 +---+---+---+---+---+---+---+---+---+---+
 | . | . | D | A | T | A | . | . | . | . |
 +---+---+---+---+---+---+---+---+---+---+
             ^                   ^
             |                   |
           QHead               QTail
         (consumer)          (producer)

 Full:  (QTail + 1) MOD QBLen == QHead
 Empty: QTail == QHead

 Flow control thresholds:
   > 75% full (QSpace < QBLen/4): XOFF / deassert RTS --> halt sender
   < 25% full (QLength < QBLen/4): XON / assert RTS  --> resume sender
```

Buffer allocation uses GETBIGBUF (Memory Manager: GetID + NewHandle via
ToolDispatch in 16-bit mode) to request 4KB. If allocation fails, the
driver falls back to 256-byte default buffers at $E11E00/$E11F00.
RELEASEBUF performs FindHandle + DisposeHandle + DeleteID to free.

## SCC Hardware Access

The Z8530 SCC uses a two-step register access protocol. The driver wraps
this in ReadSCC/WriteSCC with interrupt protection:

```
 WriteSCC:                         ReadSCC:
   PHP ; save flags                  PHP ; save flags
   SEI ; critical section            SEI ; critical section
   TXA                               STA SCCCmd,y  ; select register
   STA SCCCmd,y  ; select register   LDA SCCCmd,y  ; read data
   PLA           ; retrieve value    XBA            ; preserve across PLP
   STA SCCCmd,y  ; write data        PLP
   PLP                               XBA            ; result in A
   RTS                               RTS

 Port addressing (indexed by Y from FFDEVLBL table):
   SCCCMD  = $BFFD (base)     SCCDATA = $BFFF (base)
   Port 1: +$3C = $C039       Port 1: +$3C = $C03B
   Port 2: +$3B = $C038       Port 2: +$3B = $C03A
```

### InitSerial Register Programming Order

Per Zilog recommendations, registers are programmed in this sequence:

1. WR4 -- clock mode (x16), parity, stop bits
2. WR1 -- all interrupts disabled (initially)
3. WR3 -- Rx character length, Rx disabled
4. WR5 -- Tx character length, Tx disabled
5. WR11 -- clock source (crystal for Ch A, BRG for both)
6. WR12/13 -- baud rate time constant (from BaudTab)
7. WR14 -- BRG source, then BRG enable
8. WR5 -- Tx enabled
9. WR3 -- Rx enabled
10. WR15 -- external/status interrupt enables cleared

## Command Processor (Section 5)

The largest section (~800 lines) implements the ^A escape-sequence parser.

### State Machine

```
 sermode ($0579+port):
   bit 7: In command mode (cursor shows '?')
   bit 6: Terminal mode active
   bit 3: Awaiting 2nd char of 2-character command
   bits 2-0: Command index (for 2-char commands) / new-cmd-pending flag
```

### Dispatch Mechanism

Single-character commands use an RTS-dispatch trick:
- Push high byte of (handler_address - 1)
- Push low byte from CMDTABLE
- RTS pops address+1, jumping to the handler

HEREC_1 alignment ensures all handlers fit in one 256-byte page, so
CMDTABLE needs only low bytes (high byte is constant for all entries).

### Numeric Accumulation

Decimal digits are accumulated via multiply-by-10-and-add:
```
 number = number * 10 + digit
```
The multiply uses repeated addition (10 ADCs). The NFlag (sermode2 bit 7)
tracks whether any digit was seen, distinguishing "no number" from "0".

### Two-Character Commands

When a 2-char command letter (L,X,F,M,E,B,C,A) is recognized:
1. Its index (0-7) is stored in sermode bits 0-2
2. Bit 3 is set as the "in 2-char command" flag
3. Command mode remains active for the next character
4. On receipt of E/D, the ENABLE/DISABLE handler uses MASK1/MASK2 tables
   to set/clear the appropriate flag bit

## AppleTalk Coordination

The SCC is shared between serial firmware and AppleTalk:

```
 Every SCC access point:
   LDA >ApTalkFlag,x    ; $E11596 + port offset
   BMI skip_scc_access   ; bit 7 set = AppleTalk owns this channel

 Data routing:
   Output: if ApTalkFlag set --> JSL >ATOut ($E1102A)
           otherwise         --> STA SCCData,y
   Input:  if ApTalkFlag set --> JSL >ATIn  ($E1102E)
           otherwise         --> LDA SCCData,y

 Dispatch vectors (at end of file):
   NewBasVec: checks Which, routes to SerBasPatch or ASBas
   NewPasVec: checks Which, routes to SerPasPatch or ASPas
   NewExtVec: always routes to SerExtPatch (AT extended never implemented)
```

The `Which` routine reads the Battery RAM port-type byte: values >= 2
indicate AppleTalk/AppleShare mode, setting ApTalkFlag.

## Speed Management ("Tenspeed")

The slot page code (port1.aii/port2.aii) saves CYAREG and STATEREG on
entry, forces the CPU to fast speed for driver execution, and restores
the original speed on exit. Within serialdrvr.aii, $E10FFC (SpeedStore)
holds the saved speed value. The XBA "10spd acc preserve" comments in
the Extended interface exit path preserve the accumulator across 8-bit
mode transitions needed for speed restoration.

## Memory Layout (Bank $E1)

```
 $E10FFC  SpeedStore[2]       CPU speed at entry
 $E10FFE  FirstTime[2]        Buffer allocation flag (per port)
 $E1158A  Number              Numeric accumulator (command parser)
 $E1158B  OldCur              Saved cursor (command mode)
 $E1158C  OldCur2             Saved cursor (terminal mode)
 $E1158E  WR3[2]              SCC register shadows (indexed by $3B/$3C)
 $E11590  WR4[2]              "
 $E11592  WR5[2]              "
 $E11594  WRCD[2]             Baud rate index shadow
 $E11596  ApTalkFlag[2]       AppleTalk ownership (bit 7)
 $E11598  OneByteBuf[2]       Single-char lookahead buffer
 $E1159A  SaveHeartBeat[4]    Rx timestamp (30Hz counter)
 $E1159E  UserInt[2]          User interrupt interest mask
 $E115A0  OldRR0[2]           Previous RR0 for change detection
 $E115A2  Dishonesty[2]       Accumulated RR0 changes (per ISR pass)
 $E115A4  RchgAdr1[3]         Background print recharge addr (port 1)
 $E115A7  RchgAdr2[3]         Background print recharge addr (port 2)
 $E115C1  CompVect1[4]        Completion vector (port 1, JML target)
 $E115C5  CompVect2[4]        Completion vector (port 2, JML target)
 $E115C9  BID[4]              Buffer owner IDs (for Memory Manager)
 $E11DD8  Queue structs[4]    QBase/QBLen/QHead/QTail x 4 queues
 $E11E00  Default Buf 1[256]  Fallback buffer (port 1)
 $E11F00  Default Buf 2[256]  Fallback buffer (port 2)
```

## Screenhole Storage (per-port, indexed by X-$C1)

| Address | Name | Key Bits |
|---------|------|----------|
| $0479+port | temp | Temporary for command parser |
| $04F9+port | eschar | Escape/command character (default ^A=$01) |
| $0579+port | sermode | b7:cmd, b6:term, b3:2chr, b2-0:index |
| $05F9+port | sermode3 | b7:CSD/Zap, b6-4:RxErr, b3:BTab, b2:Basic, b1:EMask |
| $0679+port | sermode2 | b7:NFlag, b6:Bfr, b5:DCD, b4:ChrBuf, b3:CRstuff, b2:InFlo, b1:OutFlo, b0:BRP |
| $06F9+port | pwdth | Printer line width (0=unlimited) |
| $0779+port | col | Current column counter |
| $07F9+port | flags | b7:echo, b6:LF, b5:XON, b4:noKBD, b3:maskLF, b2:DSR, b1:WaitX, b0:comm |

## Extended Interface Dispatch

Entry via EXTDISPATCH. The caller passes a 24-bit pointer (A/X/Y) to a
parameter block containing: param count, command code, error return word,
and command-specific data.

Commands are paired (Get/Set share an index). The carry flag from
`LSR command_code` distinguishes: C=0 is Get, C=1 is Set. Dispatch uses
the same RTS trick as the command processor (CALLTABLE/CALLPAGE arrays).

| Code | Handler | Description |
|------|---------|-------------|
| 0-1 | MODEBITS | Get/Set all mode flag bytes |
| 2-3 | (invalid) | Returns BadCallErr |
| 4-5 | (invalid) | Returns BadCallErr |
| 6-7 | PORT | Read RR3+RR0 / (write not supported) |
| 8-9 | SCC | Read/Write arbitrary SCC register |
| 10-11 | DTR | Read/Write WR5 (DTR, RTS, break) |
| 12-13 | INTERRUPT | Get/Set user interrupt notification mask |
| 14-15 | (invalid) | Returns BadCallErr |
| 16-17 | GETBUFFER/SETBUFFER | Get/Set queue configuration |
| 18-19 | (reserved) | |
| 20-21 | FLUSHQUEUE | Flush specified queue |
| 22-23 | QUEUESTATUS | Query queue length/space/timestamp |
| 24 | BGPRINT | Start/stop background printing |

## Baud Rate Table

Indices 1-15 map to standard rates. Time constants are computed for a
3.6864 MHz crystal with x16 clock mode:

| Index | Rate | Index | Rate |
|-------|------|-------|------|
| 1 | 50 | 9 | 1800 |
| 2 | 75 | 10 | 2400 |
| 3 | 110 | 11 | 3600 |
| 4 | 134.5 | 12 | 4800 |
| 5 | 150 | 13 | 7200 |
| 6 | 300 | 14 | 9600 |
| 7 | 600 | 15 | 19200 |
| 8 | 1200 | | |

## Key Design Patterns

1. **Port indexing via X register**: X carries $C1 or $C2 throughout the
   driver. Screenholes at $04xx-$07xx are accessed as `LDA |location,x`
   with X-$C1 giving a 0/1 offset. Bank $E1 storage uses the raw X value.

2. **Y for SCC hardware offset**: Y holds $3C (Ch B / port 1) or $3B
   (Ch A / port 2), derived from the FFDEVLBL table. This indexes directly
   into the SCC register space from the SCCCMD/SCCDATA base addresses.

3. **AppleTalk guard pattern**: Every routine that touches the SCC begins
   with `LDA >ApTalkFlag,x / BMI skip`. This is the most repeated pattern
   in the file.

4. **RTS dispatch**: Both the command processor (CMDTABLE) and Extended
   interface (CALLTABLE) push (target-1) onto the stack and execute RTS
   to transfer control. This avoids indirect JMP instructions.

5. **Queue access via SwapQBZP**: Since the 65816 can only do indirect
   addressing through the direct page (zero page), the queue base address
   is temporarily swapped into ZP for `STA [zpage],y` / `LDA [zpage],y`
   operations. The swap is performed under SEI to prevent reentrance.

6. **Soft/hard overflow signaling via V/C flags**: EnQueue returns V=1
   (soft overflow, buffer > 75% full) as an early warning for flow control,
   and C=1 (hard overflow, character lost) as a fatal error. DeQueue
   mirrors this with V=1 (soft underflow, < 25% full) and C=0 (empty).