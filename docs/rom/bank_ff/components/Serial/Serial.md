# Apple IIGS Serial Firmware Documentation

| Property | Value |
|----------|-------|
| Component | Apple IIGS Serial Firmware Documentation |
| ROM Versions | $1020 |
| Source Files | `GSFirmware/Serial/` |
| Address Range | $FF0000 - $FF1C05 |
| Size | 7,174 bytes |


Source: `GSFirmware/Serial/`
ROM Address: $FF0000 - $FF0FFF (4KB)
Slot Firmware: $C100-$C1FF (Port 1), $C200-$C2FF (Port 2)
Version: $1020

## Overview

The Serial firmware provides complete serial I/O support for the Apple IIGS, handling:
- BASIC and Pascal interface compatibility
- Z8530 SCC (Serial Communications Controller) hardware
- XON/XOFF flow control
- Interrupt-driven buffered I/O
- AppleTalk integration hooks
- Terminal emulation mode

## Memory Layout

### Bank $FF Serial Driver ($FF0000 - $FF0FFF)

| Address Range | Function | Description |
|---------------|----------|-------------|
| $FF0000-$FF000B | Jump Table | Entry points for BASIC, Pascal, Extended |
| $FF000C-$FF0164 | BASIC Support | BASIC interface handlers |
| $FF0165-$FF01EA | Pascal Support | Pascal protocol handlers |
| $FF01EB-$FF02E5 | Serial Output | Character output routines |
| $FF02E6-$FF0322 | Serial Input | Character input routines |
| $FF0323-$FF037C | Data Fetch | Low-level SCC data access |
| $FF037D-$FF04FF | Command Parser | Terminal command processing |
| $FF0500-$FF06FF | Command Handlers | Individual command routines |
| $FF0700-$FF07FF | Mode/Dispatch | Mode setting and dispatch |
| $FF0800-$FF09FF | Interrupt Handler | Serial interrupt processing |
| $FF0A00-$FF0AFF | Flow Control | XON/XOFF and handshaking |
| $FF0B00-$FF0BFF | Queue Management | Buffer queue operations |
| $FF0C00-$FF0CFF | Configuration | Default settings and SCC init |
| $FF0D00-$FF0DFF | SCC Interface | Low-level SCC register access |
| $FF0E00-$FF0EFF | Utilities | Baud rate tables, misc |
| $FF0F00-$FF0FFF | Padding | Reserved/unused |

### Slot Firmware ($C1xx/$C2xx)

| Address | Port 1 | Port 2 | Description |
|---------|--------|--------|-------------|
| $Cn00 | $C100 | $C200 | Initial entry (SEP #$40, BVS) |
| $Cn05 | $C105 | $C205 | Input entry (SEC) |
| $Cn07 | $C107 | $C207 | Output entry (CLC) |
| $Cn0B | $C10B | $C20B | Pascal signature ($01, $31) |
| $Cn14 | $C114 | $C214 | Extended interface entry |
| $Cn2B | $C12B | $C22B | Standard BASIC entry |
| $Cn47 | $C147 | $C247 | Pascal Init |
| $Cn48 | $C148 | $C248 | Pascal Read |
| $Cn49 | $C149 | $C249 | Pascal Write |
| $Cn4A | $C14A | $C24A | Pascal Status |
| $Cn7C | $C17C | $C27C | GetStat (SCC status) |
| $CnD8 | $C1D8 | $C2D8 | QSetVector (JML $FF0000) |
| $CnDC | $C1DC | $C2DC | QPasVector (JML $FF0003) |
| $CnFE | $C1FE | $C2FE | Version low byte |
| $CnFF | $C1FF | $C2FF | Version high byte |

## Entry Points

### Main Jump Table ($FF0000)

```
$FF0000  QSETUP       JMP Basic         ; BASIC entry
$FF0003  QPASCAL      JMP Pascal        ; Pascal entry
$FF0006  QEXTDISPATCH JMP ExtDispatch   ; Extended interface
$FF0009  QATDEQ       JMP ATDeQ         ; AppleTalk dequeue
```

### BASIC Interface ($FF000C)

Entry: X = $C1 or $C2 (port), Carry = direction (set=input, clear=output)

```
BASIC:
  PHY                    ; Save Y
  PHA                    ; Save A (character if output)
  STX MSLOT              ; Store slot ID
  JSR SetBasicMode       ; Configure for BASIC
  LDA C1Flag,X           ; Check initialization flag
  ...
```

### Pascal Interface ($FF0165)

Entry: Y = function code (0=Init, 1=Read, 2=Write, 3=Status)

```
PASCAL:
  JSR SetPascalMode      ; Configure for Pascal
  TYA                    ; Get function code
  BEQ PascalInit         ; 0 = Init
  DEY
  BEQ PascalRead         ; 1 = Read
  DEY
  BEQ PascalWrite        ; 2 = Write
  ; else Status
```

## Key Functions

### Serial Output

| Address | Label | Description |
|---------|-------|-------------|
| $FF01EB | SEROUT | Main output entry |
| $FF01F0 | SEROUT2 | Output with terminal handling |
| $FF0227 | SEROUT3 | Low-level SCC output |
| $FF0263 | HARDCHECK | Hardware flow control check |

### Serial Input

| Address | Label | Description |
|---------|-------|-------------|
| $FF02E6 | XRDSER | Main input entry |
| $FF0323 | GETDATA | Fetch character from SCC |
| $FF0359 | CHECKERROR | Check for receive errors |

### Command Processing

| Address | Label | Description |
|---------|-------|-------------|
| $FF037D | COMMAND | Command mode entry |
| $FF03B5 | INCMD | In command mode handler |
| $FF0420 | SETTERM | Set/clear terminal mode |
| $FF048F | CMDTABLE | Command routine table |

### Interrupt Handling

| Address | Label | Description |
|---------|-------|-------------|
| $FF0800 | INTERRUPT | Interrupt dispatcher |
| $FF0840 | SETINT | Set up interrupt vectors |
| $FF08C8 | SERPINT | Serial port interrupt handler |
| $FF0900 | NEXTINT | Process next interrupt |

### Queue Management

| Address | Label | Description |
|---------|-------|-------------|
| $FF0B3E | ENQUEUE | Add byte to queue |
| $FF0B90 | DEQUEUE | Remove byte from queue |
| $FF0BD8 | QLENGTH | Get queue length |
| $FF0BF0 | QSPACE | Get free space in queue |

### Configuration

| Address | Label | Description |
|---------|-------|-------------|
| $FF0C26 | DEFAULT | Load default settings |
| $FF0C80 | RESETSCC | Reset SCC chip |
| $FF0CD0 | WRITESCC | Write to SCC register |
| $FF0CE0 | READSCC | Read from SCC register |

## Command Codes

The serial firmware supports Ctrl-A (or Ctrl-I) command sequences:

### Single Character Commands

| Command | Address | Description |
|---------|---------|-------------|
| ^AI | CMDI | Enable video echo |
| ^AK | CMDK | Disable CRLF |
| ^AL | CMDL | Enable CRLF |
| ^AQ | - | Quit terminal mode |
| ^AR | CMDR | Reset ACIA, IN#0 PR#0 |
| ^AS | CMDS | Send 233ms break |
| ^AT | - | Enter terminal mode |
| ^AZ | - | Zap control commands |

### Parameterized Commands

| Command | Address | Description |
|---------|---------|-------------|
| ^AnnB | CMDB | Set baud rate to nn |
| ^AnnD | CMDD | Set data format bits |
| ^AnnN | CMDN | Disable echo, set width |
| ^AnnP | CMDP | Set parity bits |
| ^AnnCR | CMDCR | Set printer width |

### Toggle Commands (E=Enable, D=Disable)

| Command | Flag | Description |
|---------|------|-------------|
| ^AC E/D | CRSTUFFMASK | Column overflow CR stuffing |
| ^AL E/D | GENLFMASK | Linefeed generation |
| ^AM E/D | MASKLFMASK | Mask incoming linefeeds |
| ^AX E/D | XMASK | XON/XOFF handshaking |
| ^AF E/D | KEYMASK | Find keyboard |
| ^AB E/D | BFRNGMASK | Buffering |
| ^AA E/D | BTABMASK | Applesoft tabbing mode |
| ^AE E/D | ECHOMASK | Video echo |

## SCC Register Usage

### Write Registers

| WR# | Address | Description |
|-----|---------|-------------|
| WR0 | $C038/9 | Command register |
| WR1 | $E11551 | Tx/Rx interrupt and DMA mode |
| WR3 | $E11553 | Receiver parameters |
| WR4 | $E11555 | Tx/Rx mode (clock, stop bits) |
| WR5 | $E11557 | Transmitter parameters |
| WR9 | - | Master interrupt control |
| WR12 | $E11559 | Baud rate low byte |
| WR13 | $E1155B | Baud rate high byte |
| WR14 | - | Miscellaneous control |
| WR15 | - | External/status interrupt |

### Read Registers

| RR# | Description |
|-----|-------------|
| RR0 | Transmit/receive status |
| RR1 | Special receive conditions |
| RR2 | Interrupt vector |
| RR3 | Interrupt pending |

## Interrupt Flow

1. **Entry** ($FF0800): Save state, check interrupt source
2. **Dispatch**: Route to Rx, Tx, or External handler
3. **Receive** ($FF08D0): Read character, queue if buffered
4. **Transmit** ($FF0900): Send next character from queue
5. **Completion**: Call completion vector at $E115C1/$E115C5
6. **Exit**: Restore state, RTL

## Data Flow

### Output Path
```
Application → SEROUT → SEROUT3 → SCC Data Register
                ↓
         Flow control check (XON/XOFF, DTR)
                ↓
         Wait for Tx buffer empty
                ↓
         Write to $C03A/$C03B
```

### Input Path
```
SCC Data Register → Interrupt → GETDATA → Queue
                                    ↓
                            XRDSER (polled) or
                            DEQUEUE (buffered)
                                    ↓
                              Application
```

## Verified Annotations

The following addresses have been cross-referenced against source code:

### $FF02E6 - XRDSER (Serial Input)

```asm
$FF02E6  LDA $05B8,X    ; Load sermode2 (buffering/flow flags)
$FF02E9  BIT #$40       ; Test BFRNGMASK (buffering enabled?)
$FF02EB  BEQ $FF0303    ; Branch if not buffered
$FF02ED  CLC            ; Clear carry before DeQueue
$FF02EE  JSR $0B42      ; Call DeQueue
$FF02F1  BCC $FF0321    ; Exit if queue empty (carry clear)
$FF02F3  BVC $FF0321    ; Exit if overflow (special condition)
$FF02F5  PHA            ; Save character
$FF02F6  LDA $FF05DE,X  ; Get SCC index from FFDEVLBL
$FF02FA  TAY            ; Transfer to Y
$FF02FB  CLC            ; Prepare for ChgHS
$FF02FC  JSR $0A2C      ; Call ChgHS (change handshake)
$FF02FF  PLA            ; Restore character
$FF0300  SEC            ; Set carry = character available
$FF0301  BRA $FF0321    ; Exit
```

### $FF08D4 - SERPINT (Serial Interrupt)

```asm
$FF08D4  STZ $15A3      ; Clear interrupt status flag
$FF08D7  PHB            ; Save data bank
$FF08D8  PEA $0000      ; Push $0000
$FF08DB  PLB            ; Set DBR = $00
$FF08DC  PLB            ; (second pull completes)
$FF08DD  LDX #$C1       ; Start with Port 1
$FF08DF  LDA $FF05DE,X  ; Get SCC index
$FF08E3  TAY            ; Save in Y
$FF08E4  LDA #$03       ; Read RR3 (interrupt pending)
$FF08E6  JSR $0DD0      ; Call ReadSCC
$FF08E9  AND $E10104    ; Mask with SERFLAG
$FF08ED  CMP #$08       ; Check for special condition
$FF08EF  BCS $FF0912    ; Branch if special
```

## References

- GSFirmware/Serial/equates.aii - All equate definitions
- GSFirmware/Serial/serialdrvr.aii - Main driver source
- GSFirmware/Serial/port1.aii - Port 1 slot ROM
- GSFirmware/Serial/port2.aii - Port 2 slot ROM
- GSInfo/GS Memory Map - System memory layout
- Zilog Z8530 SCC Technical Manual - Hardware reference