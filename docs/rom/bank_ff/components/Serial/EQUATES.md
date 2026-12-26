# Serial Firmware Equates

| Property | Value |
|----------|-------|
| Component | Serial Firmware Equates |
| Source Files | `GSFirmware/Serial/equates.aii` |
| Address Range | $FF0000 - $FF1C05 |
| Size | 7,174 bytes |


Source: `GSFirmware/Serial/equates.aii`
ROM Banks: $FF (driver), $C1xx, $C2xx (slot firmware)
Verified against: ROM 04 prototype

## Slot Identification

| Equate | Value | Description |
|--------|-------|-------------|
| SERSLOT | $C100 | Slot 1 (Printer port) base |
| COMSLOT | $C200 | Slot 2 (Modem port) base |

## Control Characters

| Equate | Value | Description |
|--------|-------|-------------|
| CMDCUR | '?' ($BF) | Cursor while in command mode |
| TERMCUR | '_' ($DF) | Cursor while in terminal mode |
| LFEED | $8A | Linefeed (with high bit) |
| XON | $91 | XON character (with high bit) |
| XOFF | $93 | XOFF character (with high bit) |
| NEWXON | $11 | XON character (without high bit) |
| NEWXOFF | $13 | XOFF character (without high bit) |

## Screen Hole Usage (Indexed by $C1/$C2)

The Apple II "screen holes" are unused bytes in the text page that store slot-specific data. These are accessed as `address,X` where X contains $C1 (Port 1) or $C2 (Port 2).

| Equate | Base Address | Effective | Description |
|--------|-------------|-----------|-------------|
| TEMP | $479-$C1 = $03B8 | $0479/$047A | Temporary for command parser |
| ESCHAR | $4F9-$C1 = $0438 | $04F9/$04FA | Current escape character |
| SERMODE | $579-$C1 = $04B8 | $0579/$057A | Firmware mode flags (primary) |
| SERMODE3 | $5F9-$C1 = $0538 | $05F9/$05FA | Firmware mode flags 3 |
| SERMODE2 | $679-$C1 = $05B8 | $0679/$067A | Firmware mode flags 2 |
| PWDTH | $6F9-$C1 = $0638 | $06F9/$06FA | Printer width |
| COL | $779-$C1 = $06B8 | $0779/$077A | Current printer column |
| FLAGS | $7F9-$C1 = $0738 | $07F9/$07FA | D7=Video echo, D6=CRLF |

**Note:** MSLOT ($07F8) is "slot 0 temp" and stores the owner of $C8 space.

## SERMODE2 Bit Masks ($05B8,X / $0679/$067A)

| Mask | Value | Bit | Description |
|------|-------|-----|-------------|
| NFLAGMASK | $80 | 7 | N flag (status indicator) |
| BFRNGMASK | $40 | 6 | **Buffering enabled** |
| DCDHSMASK | $20 | 5 | DCD handshake enabled |
| CHRBUFMASK | $10 | 4 | One byte buffer is full |
| CRSTUFFMASK | $08 | 3 | CR stuffing enabled (col overflow) |
| INFLOMASK | $04 | 2 | Input flow is halted |
| OUTFLOMASK | $02 | 1 | Output flow is halted |
| BRPMASK | $01 | 0 | Background printing active |

## SERMODE3 Bit Masks ($0538,X / $05F9/$05FA)

| Mask | Value | Bit | Description |
|------|-------|-----|-------------|
| CSDMASK | $80 | 7 | Command sequence detected |
| RCVERRMASK | $70 | 6-4 | Receive error (3 bits) |
| BTABMASK | $08 | 3 | BASIC tabbing mode |
| BASICMASK | $04 | 2 | BASIC mode active |
| EMASK | $02 | 1 | Error suppression defeat |

## FLAGS Bit Masks ($0738,X / $07F9/$07FA)

| Mask | Value | Bit | Description |
|------|-------|-----|-------------|
| ECHOMASK | $80 | 7 | Video echo enabled |
| GENLFMASK | $40 | 6 | Generate LF after CR |
| XMASK | $20 | 5 | XON/XOFF enabled |
| KEYMASK | $10 | 4 | Keyboard check enabled |
| MASKLFMASK | $08 | 3 | Mask incoming linefeeds |
| DSRHSMASK | $04 | 2 | DSR Tx handshake enabled |
| WAITXMASK | $02 | 1 | Waiting for XON |
| COMMMASK | $01 | 0 | In command mode |

## Z8530 SCC Hardware

| Equate | Value | Description |
|--------|-------|-------------|
| SCCCMD | $BFFD | SCC command register base (add $3C for Port 1, $3B for Port 2) |
| SCCDATA | $BFFF | SCC data register base |

Effective addresses:
- Port 1 (Printer): $BFFD + $3C = $C039 (cmd), $BFFF + $3C = $C03B (data)
- Port 2 (Modem): $BFFD + $3B = $C038 (cmd), $BFFF + $3B = $C03A (data)

## Bank $E1 Storage

### Speed and State ($E10FFC-$E10FFF)

| Address | Size | Equate | Description |
|---------|------|--------|-------------|
| $E10FFC | 2 | SPEEDSTORE | CPU speed at entry (1 per port) |
| $E10FFE | 2 | FIRSTTIME | First-time initialization flag (indexed with $C1) |

### Parser State ($E1158A-$E1158D)

| Address | Size | Equate | Description |
|---------|------|--------|-------------|
| $E1158A | 1 | NUMBER | Numeric parameter accumulator |
| $E1158B | 1 | OLDCUR | Saves cursor while in command |
| $E1158C | 1 | OLDCUR2 | Saves cursor while in terminal mode |

### SCC Register Shadows ($E1158E-$E11595)

These shadow the write-only SCC registers (indexed by $3B/$3C):

| Address | Size | Equate | SCC Reg | Description |
|---------|------|--------|---------|-------------|
| $E11553 | 2 | WR3 | Write Reg 3 | Receiver parameters |
| $E11555 | 2 | WR4 | Write Reg 4 | Tx/Rx mode |
| $E11557 | 2 | WR5 | Write Reg 5 | Transmitter parameters |
| $E11559 | 2 | WRCD | Write Reg 12/13 | Baud rate constant |

### Port State ($E11596-$E115A3)

| Address | Size | Equate | Description |
|---------|------|--------|-------------|
| $E11596 | 2 | APTALKFLAG | MSB set = AppleTalk active |
| $E11598 | 2 | ONEBYTEBUF | Single char buffer for XON/XOFF |
| $E1159A | 4 | SAVEHEARTBEAT | Time last char received |
| $E1159E | 2 | USERINT | User interrupt instructions |
| $E115A0 | 2 | OLDRR0 | Previous RR0 value |
| $E115A2 | 2 | DISHONESTY | (Reserved) |

### Recharge Vectors ($E115A4-$E115A9)

| Address | Size | Equate | Description |
|---------|------|--------|-------------|
| $E115A4 | 3 | RCHGADR1 | Background printing recharge address (Port 1) |
| $E115A7 | 3 | RCHGADR2 | Background printing recharge address (Port 2) |

### Interrupt Completion Vectors ($E115C1-$E115C8)

| Address | Size | Equate | Description |
|---------|------|--------|-------------|
| $E115C1 | 4 | COMPVECT1 | Completion vector for Port 1 |
| $E115C5 | 4 | COMPVECT2 | Completion vector for Port 2 |

### Buffer IDs ($E115C9-$E115CC)

| Address | Size | Equate | Description |
|---------|------|--------|-------------|
| $E115C9 | 2 | BID | Memory Manager buffer ID (Port 1) |
| $E115CB | 2 | BID+2 | Memory Manager buffer ID (Port 2) |

## Buffering Queue Structure ($E11DD8)

Each port has input/output queues:

| Offset | Size | Field | Description |
|--------|------|-------|-------------|
| +0 | 4 | QBASE | Queue buffer space begin (low + high) |
| +4 | 2 | QBLEN | Length of buffer space |
| +6 | 2 | QHEAD | Pointer to first queue element |
| +8 | 2 | QTAIL | Pointer to next available location |

## System Globals

| Address | Equate | Description |
|---------|--------|-------------|
| $E10000 | TOOLDISPATCH | Tool dispatch entry |
| $E10024 | SERVECT | Serial interrupt vector |
| $E100DC | HEARTBEAT | 30 Hz tick counter |
| $E10104 | SERFLAG | Serial interrupt pending flag |
| $E10135 | CURSOR | Current cursor character |
| $E10143-$C1 | C1FLAG | System clobbered default flag |

## Battery RAM Defaults ($E102C0)

| Offset | Equate | Description |
|--------|--------|-------------|
| 0 | DEFTYPE | Printer (0) or modem (1) port |
| 1 | DEFLEN | Characters to forced CR |
| 2 | DEFDLF | Absorb LFs after CRs (bool) |
| 3 | DEFALF | Send LFs after CRs (bool) |
| 4 | DEFECHO | Echo chars to screen (bool) |
| 5 | DEFBUFF | Enable in/out buffering (bool) |
| 6 | DEFBAUD | Baud rate index |
| 7 | DEFDFORM | Data format (data+stop bits) |
| 8 | DEFPARITY | Parity setting |
| 9 | DEFDCDHS | DCD handshake (bool) |
| 10 | DEFDSRHS | DSR output handshake (bool) |
| 11 | DEFXONHS | XON/XOFF handshake (bool) |

DEFPORT1 = $E102C0, DEFPORT2 = $E102CC (12 bytes each)

## Entry Points

| Address | Equate | Description |
|---------|--------|-------------|
| $FF0000 | XQSETUP | BASIC entry (JMP to BasicQ) |
| $FF0003 | XQPASCAL | Pascal entry (JMP to PascalQ) |
| $FF0006 | - | Extended interface dispatch |
| $FF0009 | - | AppleTalk dequeue |

## Baud Rate Constants

| Equate | Value | Baud Rate |
|--------|-------|-----------|
| BD19200 | 4 | 19200 |
| BD9600 | 10 | 9600 |
| BD7200 | 14 | 7200 |
| BD4800 | 22 | 4800 |
| BD3600 | 30 | 3600 |
| BD2400 | 46 | 2400 |
| BD1800 | 62 | 1800 |
| BD1200 | 94 | 1200 |
| BD600 | 190 | 600 |
| BD300 | 382 | 300 |
| BD150 | 766 | 150 |
| BD134 | 855 | 134.5 |
| BD109 | 1045 | 109.92 |
| BD75 | 1534 | 75 |
| BD50 | 2302 | 50 |

## AppleTalk Hook Addresses

| Address | Equate | Description |
|---------|--------|-------------|
| $E11026 | ATSTAT | AppleTalk status vector |
| $E1102A | ATOUT | AppleTalk output vector |
| $E1102E | ATIN | AppleTalk input vector |
| $E11032 | ATBRP | AppleTalk BRP vector |

## RAM Dispatch Vectors

| Address | Equate | Description |
|---------|--------|-------------|
| $E11000 | ASEXT | Extended interface patch |
| $E11004 | ASBAS | BASIC interface patch |
| $E11008 | ASPAS | Pascal interface patch |
| $E11014 | RAMDISPATCH | RAM dispatch vector |
| $E11018 | RAMFORBID | Forbid interrupts |
| $E1101C | RAMPERMIT | Permit interrupts |
| $E11020 | PROENTRY | ProDOS entry point |
| $E11022 | PRODOS | ProDOS dispatch |