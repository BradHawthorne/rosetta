# Serial Firmware Function Address Map

| Property | Value |
|----------|-------|
| Component | Serial Firmware Function Address Map |
| Source Files | Apple IIGS Serial firmware |
| Address Range | $FF0000 - $FF1C05 |
| Size | 7,174 bytes |


Source: Apple IIGS Serial firmware
ROM: Apple IIGS ROM (addresses may vary ±4 bytes in actual ROM)

## Jump Table ($FF0000-$FF000B)

| Address | Label | Instruction | Target |
|---------|-------|-------------|--------|
| $FF0000 | QSETUP | JMP | Basic ($FF000C) |
| $FF0003 | QPASCAL | JMP | Pascal ($FF0165) |
| $FF0006 | QEXTDISPATCH | JMP | ExtDispatch ($FF074E) |
| $FF0009 | QATDEQ | JMP | ATDeQ ($FF0AC6) |

## BASIC Support ($FF000C-$FF0164)

| Address | Label | Description |
|---------|-------|-------------|
| $FF000C | BASIC | BASIC interface entry |
| $FF001E | MSUP | Set C1Flag based on entry type |
| $FF002A | SUNODEF | Skip default initialization |
| $FF0036 | FROMOUT | PR# path |
| $FF0039 | FROMIN | IN# path |
| $FF0041 | SUDONE | Setup done |
| $FF0046 | COMMPORT | Communication port handler |
| $FF0050 | OMG | 80-column handling |
| $FF005B | NOESC | Not escape character |
| $FF0065 | TESTKBD | Test keyboard |
| $FF007A | EXITX | Exit with Ctrl-X |
| $FF007C | EXIT1 | Normal exit |
| $FF0082 | EXIT2 | Exit point 2 |
| $FF0084 | GOREMOTE | Enter remote mode |
| $FF0085 | GOTERM | Enter terminal mode |
| $FF0088 | TERM1 | Terminal mode loop |
| $FF008B | SERIN | Serial input loop |
| $FF008C | SINOKBD | Serial input, no keyboard |
| $FF009A | SIDATA | Serial input data received |
| $FF00B8 | SINOMOD | Serial input, no modification |
| $FF00C2 | SERPORT | Serial port output |
| $FF00E2 | CHOK | Column check OK |
| $FF00EF | CHOK1 | Column check, Integer BASIC tab |
| $FF00F7 | FIXCH | Fix CH |
| $FF00FB | SERVID | Service video |
| $FF0101 | PRNT | Print character |
| $FF011D | PRNT2 | Print without CR stuffing |
| $FF0130 | PRNOW | Print now |
| $FF014E | SETCH | Set CH |
| $FF0158 | KL1 | Column limit check |
| $FF0162 | DONE | Operation done |
| $FF0164 | SERRTS | Serial RTS |

## Pascal Support ($FF0165-$FF01EA)

| Address | Label | Description |
|---------|-------|-------------|
| $FF0165 | PASCAL | Pascal interface entry |
| $FF017B | PS0 | Pascal status check |
| $FF0187 | PSB1 | Pascal status, buffered receive |
| $FF018E | PSB2 | Pascal status, buffered transmit |
| $FF0194 | PSB3 | Pascal status, continue |
| $FF019D | PS0 | Pascal status, unbuffered |
| $FF01A4 | PSTAT1 | Pascal status result |
| $FF01BA | NOTSTATUS | Not status call |
| $FF01C1 | NOTWRITE | Not write call |
| $FF01C5 | PWAIT | Pascal wait |
| $FF01C9 | PREAD2 | Pascal read |
| $FF01CE | NOTREAD | Not read call |
| $FF01DA | PERR | Pascal error |

## Serial Output ($FF01EB-$FF02E5)

| Address | Label | Description |
|---------|-------|-------------|
| $FF01EB | SEROUT | Serial output entry |
| $FF01F0 | SEROUT2 | Serial output with terminal handling |
| $FF0204 | GOSER3 | Go to SEROUT3 |
| $FF0227 | SEROUT3 | Low-level serial output |
| $FF0229 | SORDY | Serial output ready |
| $FF0233 | NOCHECK | No check needed |
| $FF0244 | SONXT | Serial output next |
| $FF0263 | HARDCHECK | Hardware flow control check |
| $FF0279 | HC1 | Hardware check 1 |
| $FF0281 | HC2 | Hardware check 2 |
| $FF0285 | HCOKAY | Hardware check OK |
| $FF0287 | HCNOGO | Hardware check failed |
| $FF028C | HCOUT | Hardware check output |
| $FF028E | HCBYE | Hardware check bye |
| $FF0297 | SERDONE | Serial done |
| $FF0299 | MSER3 | Module serial 3 |
| $FF029B | MSER2 | Module serial 2 |
| $FF02A4 | MSER | Module serial |
| $FF02AB | MSER4 | Module serial 4 |
| $FF02B4 | MSER5 | Module serial 5 |
| $FF02C7 | SOOK | Serial output OK |
| $FF02D7 | REGLER | Regular character (not CR/LF) |
| $FF02DD | CRCHECK | CR check |

## Serial Input ($FF02E6-$FF0322)

| Address | Label | Description |
|---------|-------|-------------|
| $FF02E6 | XRDSER | Serial input entry |
| $FF02ED | BUFSORDY | Buffered serial ready |
| $FF0303 | XNOSBUF | No serial buffering |
| $FF0321 | XRDDONE | Serial read done |

## Data Fetch ($FF0323-$FF037C)

| Address | Label | Description |
|---------|-------|-------------|
| $FF0323 | FFCHARPTR | Character buffer pointer |
| $FF032A | GETDATA | Get data from SCC |
| $FF032F | GD1 | Get data loop |
| $FF0335 | GDNE | Get data, none |
| $FF0337 | GDNE1 | Get data, none variant |
| $FF035D | GDRTS | Get data RTS |
| $FF0361 | CHECKERROR | Check for receive error |
| $FF0379 | CEOUT | Check error output |

## Command Processing ($FF037D-$FF04FF)

| Address | Label | Description |
|---------|-------|-------------|
| $FF037D | COMMAND | Command mode entry |
| $FF03B5 | INCMD | In command mode |
| $FF03CB | INCMD2 | In command mode, phase 2 |
| $FF03F5 | NENABLE | N Enable |
| $FF0414 | CMD2NULL | Command to NULL |
| $FF0421 | FLAGIT | Flag it |
| $FF0427 | ONELETTER | One letter command |
| $FF042A | INCMD1 | In command mode, phase 1 |
| $FF0431 | BACKTO1 | Back to 1 |
| $FF0436 | NOREACH | No reach |
| $FF0463 | CMD2L | Command to L (LE/LD) |
| $FF0469 | ENABLE | Enable command |
| $FF046C | DISABLE | Disable command |
| $FF0474 | DI3 | Disable 3 |
| $FF047D | CDONE | Command done |
| $FF0491 | CMD2FOUND | Command 2 found |
| $FF04A6 | C2FCONT | Command 2 found, continue |
| $FF04AE | CMDFOUND | Command found |
| $FF04B4 | COMINIT1 | Command init 1 |
| $FF04D1 | CMD_C1 | Command C1 |
| $FF04DB | XR1 | XR1 |
| $FF04EE | CMD_B | Command B |
| $FF04FF | SMC | Set mode C |

## Command Handlers ($FF0500-$FF06FF)

| Address | Label | Description |
|---------|-------|-------------|
| $FF0514 | HEREC_1 | Here C_1 |
| $FF0521 | CMDCR | Command CR |
| $FF0522 | CMDN | Command N |
| $FF0528 | CMDI | Command I |
| $FF0529 | CMDK | Command K |
| $FF052A | CMDL | Command L |
| $FF053D | CMDP | Command P |
| $FF0542 | UPD4 | Update 4 |
| $FF0545 | ISPHITCH | Is P hitch |
| $FF0549 | HITCH | Hitch |
| $FF054F | CMDD | Command D |
| $FF0579 | CMDB | Command B (baud) |
| $FF057D | LMC | LMC |
| $FF058D | CMDS | Command S (break) |
| $FF05BE | WHEE | Whee |
| $FF05CF | CMDR | Command R (reset) |
| $FF05FF | CMDRGDS | Command R, get default settings |
| $FF0603 | CMG2 | CMG2 |
| $FF0619 | SETTERM | Set terminal mode |
| $FF0656 | STWASOK | Set terminal was OK |
| $FF065D | CMD_A | Command A |
| $FF0664 | CMD_A1 | Command A, part 1 |
| $FF0697 | CMDTABLE | Command routine table |
| $FF06A3 | CMDLIST | Command character list |
| $FF06A7 | CMD2LIST | Two-character command list |

## Buffer Management ($FF06B0-$FF06FF)

| Address | Label | Description |
|---------|-------|-------------|
| $FF06B4 | GETBIGBUF | Get big buffer |
| $FF06C7 | GBB1 | Get big buffer 1 |
| $FF06FC | NEVERMIND | Never mind |
| $FF0704 | RELEASEBUF | Release buffer |

## Mode Setting ($FF0738-$FF079F)

| Address | Label | Description |
|---------|-------|-------------|
| $FF0738 | SETBASICMODE | Set BASIC mode |
| $FF073C | SETPASCALMODE | Set Pascal mode |
| $FF073F | SM2 | Set mode 2 |
| $FF0745 | SM1 | Set mode 1 |
| $FF074E | EXTDISPATCH | Extended dispatch |
| $FF0788 | BADPCOUNT | Bad parameter count |
| $FF078D | MODEBITS | Mode bits |
| $FF07A3 | MB1 | Mode bits 1 |
| $FF07AB | MB2 | Mode bits 2 |
| $FF07B3 | MB3 | Mode bits 3 |
| $FF07BB | MB4 | Mode bits 4 |
| $FF07BF | OKEXIT | OK exit |
| $FF07C4 | BADCALL | Bad call |
| $FF07C7 | ERREXIT | Error exit |
| $FF07C9 | EE1 | Error exit 1 |

## Extended Interface ($FF07E9-$FF08CF)

| Address | Label | Description |
|---------|-------|-------------|
| $FF07E9 | PARAMCT | Parameter count table |
| $FF07ED | CALLTABLE | Call table |
| $FF07F2 | CALLPAGE | Call page |
| $FF07FB | SETBUFFER | Set buffer |
| $FF07FF | GETBUFFER | Get buffer |
| $FF0805 | GB1 | Get buffer 1 |
| $FF0808 | GB2 | Get buffer 2 |
| $FF080C | GB3 | Get buffer 3 |
| $FF0814 | FLUSH | Flush buffers |
| $FF082B | FLUSHQUEUE | Flush queue |
| $FF0833 | QUEUESTATUS | Queue status |
| $FF0837 | OUTQ | Output queue |
| $FF0839 | QS1 | Queue status 1 |
| $FF084C | QS2 | Queue status 2 |

## Interrupt Handling ($FF08C8-$FF09FF)

| Address | Label | Description |
|---------|-------|-------------|
| $FF08C8 | INTERRUPT | Interrupt entry |
| $FF08D7 | INTA | Interrupt A |
| $FF08D9 | INTB | Interrupt B |
| $FF08DF | INTC | Interrupt C |
| $FF08F4 | SETINT | Set interrupt |
| $FF0926 | SERPINT | Serial port interrupt |
| $FF0937 | NEXTINT | Next interrupt |
| $FF094A | LASTWORD | Last word |
| $FF0952 | SI2 | Serial int 2 |
| $FF0956 | SI3 | Serial int 3 |
| $FF0958 | LW1 | Last word 1 |
| $FF0961 | ALLSET1 | All set 1 |
| $FF096B | ALLSET | All set |
| $FF0999 | TXCHECK | Transmit check |
| $FF09A1 | MABTX | Maybe transmit |
| $FF09A7 | CLEARTXINT | Clear transmit interrupt |
| $FF09C2 | NIHITCH | NI hitch |
| $FF09C4 | SENDIT | Send it |
| $FF09CA | ITSRCV | It's receive |
| $FF09DC | IR1 | Interrupt receive 1 |
| $FF09EC | READMORE | Read more |

## Flow Control ($FF0A00-$FF0AFF)

| Address | Label | Description |
|---------|-------|-------------|
| $FF0A1F | EI11 | Enable int 11 |
| $FF0A3C | EIA | Enable int A |
| $FF0A3E | EIA1 | Enable int A1 |
| $FF0A4D | EI1 | Enable int 1 |
| $FF0A54 | EI2 | Enable int 2 |
| $FF0A75 | CHGHS | Change handshake |
| $FF0A7F | CH2 | Change 2 |
| $FF0AA0 | CH1 | Change 1 |
| $FF0AA6 | CH3 | Change 3 |
| $FF0AB5 | CH4 | Change 4 |
| $FF0AB9 | CH5 | Change 5 |
| $FF0ABB | DONOTHIN | Do nothing |
| $FF0AC0 | RECHARGE | Recharge |
| $FF0AC6 | RCH1 | Recharge 1 |
| $FF0AC8 | RCH2 | Recharge 2 |
| $FF0ADC | FPLUSR | F plus R |

## AppleTalk ($FF0B0F-$FF0B3D)

| Address | Label | Description |
|---------|-------|-------------|
| $FF0B0F | FPR1 | FPR 1 |
| $FF0B16 | ATDEQ | AppleTalk dequeue |
| $FF0B1F | IWSRITE | IWS write |
| $FF0B28 | ATBRP1 | AppleTalk BRP 1 |
| $FF0B2C | INTKILL | Interrupt kill |

## Queue Operations ($FF0B3E-$FF0BFF)

| Address | Label | Description |
|---------|-------|-------------|
| $FF0B3E | ENQUEUE | Enqueue |
| $FF0B53 | ENQ2 | Enqueue 2 |
| $FF0B67 | ENQ3 | Enqueue 3 |
| $FF0B87 | ENQ1 | Enqueue 1 |
| $FF0B8C | ENQ4 | Enqueue 4 |
| $FF0B9D | DEQUEUE | Dequeue |
| $FF0BB8 | DEQ2 | Dequeue 2 |
| $FF0BD7 | DEQ1 | Dequeue 1 |
| $FF0BDC | NOCHARS | No characters |
| $FF0BDE | DEQ3 | Dequeue 3 |
| $FF0BF5 | SWAPQBZP | Swap queue/zero page |

## Queue Utilities ($FF0C00-$FF0C25)

| Address | Label | Description |
|---------|-------|-------------|
| $FF0C0D | QLENGTH | Queue length |
| $FF0C20 | QL3 | Queue length 3 |
| $FF0C24 | QSPACE | Queue space |
| $FF0C34 | RESETQS | Reset queues |
| $FF0C56 | RQ2 | Reset queues 2 |
| $FF0C68 | RQ3 | Reset queues 3 |
| $FF0C70 | RQ4 | Reset queues 4 |
| $FF0C76 | RQ1 | Reset queues 1 |
| $FF0C87 | SETQUEUE | Set queue |
| $FF0C8C | SQ1 | Set queue 1 |
| $FF0C90 | SQOUT | Set queue output |

## Configuration ($FF0C26-$FF0CFF)

| Address | Label | Description |
|---------|-------|-------------|
| $FF0C26 | DEFAULT | Load defaults |
| $FF0C2D | WAITORCA | Wait for ORCA |
| $FF0C35 | PETER | Peter (main default loop) |
| $FF0C76 | TL1 | Table lookup 1 |
| $FF0C7D | TL2 | Table lookup 2 |
| $FF0C8C | DEFCOM | Default common |
| $FF0C9B | TL3 | Table lookup 3 |
| $FF0CA3 | TL4 | Table lookup 4 |
| $FF0CC6 | TL5 | Table lookup 5 |
| $FF0CCE | GETSYSDFLT | Get system default |
| $FF0CD4 | GSD1 | Get system default 1 |
| $FF0CD6 | ISOUT | Is output |
| $FF0CDA | FIGBAUD | Figure baud rate |
| $FF0CDE | STOREBAUD | Store baud rate |

## SCC Interface ($FF0D00-$FF0DFF)

| Address | Label | Description |
|---------|-------|-------------|
| $FF0CF3 | BITTAB | Bit table |
| $FF0D03 | RESETSCC | Reset SCC |
| $FF0D40 | DF1 | Default 1 |
| $FF0D7C | RESETTABL | Reset table |
| $FF0D81 | CLEARINT | Clear interrupt |
| $FF0D8C | CIOUT | Clear int output |
| $FF0DAF | INITSERIAL | Initialize serial |
| $FF0DC3 | WRITESCC | Write to SCC register |
| $FF0DD0 | READSCC | Read from SCC register |

## Utilities ($FF0DF7-$FF0EFF)

| Address | Label | Description |
|---------|-------|-------------|
| $FF0DF7 | POTPOURRI | Potpourri |
| $FF0E0E | FLAGOBB | Flag OBB |
| $FF0E18 | PPERR | PP error |
| $FF0E1F | BGPRINT | Background print |
| $FF0E25 | BGPOKAY | BG print OK |
| $FF0E54 | BP1 | BG print 1 |
| $FF0E74 | BP5 | BG print 5 |
| $FF0E79 | BP2 | BG print 2 |
| $FF0E7B | BP3 | BG print 3 |
| $FF0E82 | BP4 | BG print 4 |
| $FF0E93 | BP6 | BG print 6 |
| $FF0E9C | PORT | Port |
| $FF0EA5 | SETPORT | Set port |
| $FF0EA9 | SCC | SCC direct |
| $FF0EBD | DTR | DTR control |
| $FF0ECE | DTR2 | DTR 2 |
| $FF0ED3 | SPIT8BITS | Spit 8 bits |
| $FF0ED5 | SPIT16BITS | Spit 16 bits |
| $FF0EDB | OKEH | OK, eh |

## Tables ($FF0EEC-$FF0FFF)

| Address | Label | Description |
|---------|-------|-------------|
| $FF0EEC | BAUDTABL | Baud rate table (low bytes) |
| $FF0EF4 | BAUDTABH | Baud rate table (high bytes) |
| $FF0F13 | WHICH | Which port |
| $FF0F1B | NPOVR | NP overflow |
| $FF0F22 | NPNAS | NP NAS |
| $FF0F29 | FFDEVLBL | FF device label (SCC indices) |