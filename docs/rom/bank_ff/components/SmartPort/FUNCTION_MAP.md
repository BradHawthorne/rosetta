# SmartPort Driver Function Map

| Property | Value |
|----------|-------|
| Component | SmartPort Driver Function Map |
| Source Files | `GSFirmware/SmartPort/smartdrvr.aii` |
| Address Range | $FF5600 - $FF63FF |
| Size | 3,584 bytes |


ROM Address: $FF5600-$FF63FF
Source: `GSFirmware/SmartPort/smartdrvr.aii`

All addresses verified against System 6.0.1 source listings.

## Jump Table ($FF5600-$FF5608)

| Address | Label | Description |
|---------|-------|-------------|
| $FF5600 | RESET | JMP Reset - Cold start initialization |
| $FF5603 | OPENWNDW | JMP OpenWndw - Open interrupt window |
| $FF5606 | ENTRY | JMP Entry - Main entry from slot firmware |

## Disk II Support ($FF5609-$FF56FF)

| Address | Label | Description |
|---------|-------|-------------|
| $FF5609 | D2RECAL | Recalibrate Disk II head to track 0 |
| $FF560C | | LDA #$60; TAX - set slot*16 |
| $FF5610 | | STX slotz; STA bootdev |
| $FF5618 | | LDA $C08E,x - IWM read mode |
| $FF5620 | SEEKZERO | Head seek loop (80 steps inward) |
| $FF5640 | DSKCHK0 | Check for disk presence |
| $FF5650 | DSKCHK1 | PHP after disk check |
| $FF5652 | MAKTBL | Build denibblize table at $356 |
| $FF5660 | TBLLOOP | Nibble table generation loop |
| $FF5678 | NOPATRN | Table loop branch target |
| $FF5680 | | LDA #$08; STA $27 - set buffer page |
| $FF5686 | D2BOOTERR | Disk II boot error handler |
| $FF568C | | JMP booterr |

## Packet Send ($FF5700-$FF58FF)

### SendOnePack

| Address | Label | Description |
|---------|-------|-------------|
| $FF5700 | SENDONEPACK | Main packet send entry |
| $FF5703 | | JSR WritePrep - prepare for transmission |
| $FF5708 | | LDX #$60 - slot*16 |
| $FF570C | | LDY #$07 - IWM mode |
| $FF5710 | | JSR SetIWMode |
| $FF5718 | | LDA enable1,x - disable Unified |
| $FF5720 | | JSR enablechain |
| $FF5728 | | LDA enable1,x - SmartPort is drive 1 |
| $FF5730 | UBSY1 | Wait for bus unbusy loop |
| $FF5740 | CHAINUNBSY | Bus is unbusy, begin transmission |
| $FF5748 | | LDA reqset,x - raise REQ |
| $FF5750 | SSB | Send sync bytes loop |
| $FF5758 | SSD | Wait for buffer empty |
| $FF5760 | | STA l6set,x - write sync byte |
| $FF5768 | | LDA Unit; ORA #$80 - send device ID |
| $FF5770 | | JSR sendbyte |
| $FF5778 | | JSR send80 - send host ID |
| $FF5780 | | LDA Wpackettype; JSR sendbyte |
| $FF5788 | | JSR Send80 - aux type |
| $FF5790 | | JSR send80 - status byte |
| $FF5798 | | LDA oddbytes; ORA #$80 |
| $FF57A0 | SOB1 | Send odd bytes loop |
| $FF57B0 | SOB2 | Groups of 7 start |
| $FF57B8 | SOB3 | Check if groups to send |
| $FF57C0 | START | Send topbits for group |
| $FF57D0 | | Send first byte of group |
| $FF57E0 | SKIP1 | Page boundary check |
| $FF57F0 | SKIP2 | Continue after boundary |
| $FF5800 | | Send bytes 2-4 |
| $FF5820 | SKIP3 | Second page boundary |
| $FF5830 | SKIP4 | Continue |
| $FF5840 | | Send bytes 5-7 |
| $FF5860 | DATDONE | All data sent, send checksum |
| $FF5870 | | LDA checksum; ORA #$AA |
| $FF5878 | | JSR WritIWM - checksum byte 1 |
| $FF5880 | | Checksum byte 2 |
| $FF5888 | | LDA #packetend; JSR sendbyte |
| $FF5890 | SD7 | Wait for write underflow |
| $FF58A0 | | Wait for device acknowledge |
| $FF58B0 | SD9 | Timeout error path |
| $FF58C0 | DBERROR | Report bus error |
| $FF58D0 | SD10 | Normal exit path |
| $FF58E0 | SD11 | Lower REQ, back to read mode |

### Timing Helpers

| Address | Label | Description |
|---------|-------|-------------|
| $FF58F0 | WASTE32 | JSR waste14 - 32 cycle delay |
| $FF58F4 | WASTE18 | NOP - 18 cycle delay |
| $FF58F6 | WASTE16 | NOP - 16 cycle delay |
| $FF58F8 | WASTE14 | NOP - 14 cycle delay |
| $FF58FA | WASTE12 | RTS - 12 cycle delay |
| $FF58FC | MARKERR | JMP dberror - marker error |
| $FF5900 | WRITIWM | BIT l6clr,x; BPL *-3 - wait for IWM ready |
| $FF5908 | | STA l6set,x; RTS - write byte |

## Packet Receive ($FF5910-$FF5AFF)

### ReceivePack

| Address | Label | Description |
|---------|-------|-------------|
| $FF5910 | GRABSTATUS | Receive packet entry (alias) |
| $FF5910 | RECEIVEPACK | Main receive entry |
| $FF5914 | | LDA #$00; STA checksum |
| $FF5920 | | Copy buffer → buffer2 |
| $FF5930 | | JSR enablechain |
| $FF5938 | | LDA l6set,x - prep for sense |
| $FF5940 | RDH0 | Wait for /BSY high loop |
| $FF5948 | | JSR OpenWndw - interrupt window |
| $FF5950 | RDH1 | /BSY high, ready to receive |
| $FF5954 | | LDA reqset,x - raise REQ |
| $FF5960 | RDH2 | Wait for packet begin |
| $FF5968 | | LDA IWMl6clr - read IWM |
| $FF5970 | RDH21 | CMP #packetbeg |
| $FF5978 | RDH5 | Found packet begin |
| $FF5980 | RDH3 | Read 7 header bytes loop |
| $FF5990 | | Store in rcvbuf, update checksum |
| $FF59A0 | | Set up buffer2 for groups of 7 |
| $FF59B0 | START1 | Read odd bytes loop |
| $FF59C0 | GOB1 | Store odd byte |
| $FF59D0 | SLOTDEPRD | (alias) |
| $FF59D0 | START25 | Begin groups of 7 |
| $FF59E0 | START35 | Read topbits for group |
| $FF59F0 | | Split topbits into indices |
| $FF5A00 | | Read and store byte 1 |
| $FF5A10 | | Page boundary check |
| $FF5A20 | | Read bytes 2-4 |
| $FF5A40 | | Page boundary check |
| $FF5A50 | | Read bytes 5-7 |
| $FF5A70 | | DEC grp7ctr; check done |
| $FF5A80 | DONE5 | Read checksum |
| $FF5A90 | | JSR RdIWM - checksum byte 1 |
| $FF5AA0 | | Checksum byte 2, verify |
| $FF5AB0 | | Read packet end mark |
| $FF5AC0 | ICBT15 | Verify checksum = 0 |
| $FF5AD0 | LSTBSYWAIT5 | Wait for /BSY low |
| $FF5AE0 | RDH45 | Poll /BSY loop |
| $FF5AF0 | | LDA reqclr - lower REQ, exit |
| $FF5AF8 | RDHBYE | PHK; PLB; RTS - return |

### Error Paths

| Address | Label | Description |
|---------|-------|-------------|
| $FF5B00 | NPENDERR5 | LDA #nopackend - no packet end |
| $FF5B08 | CSERROR5 | LDA #csumerr - checksum error |
| $FF5B10 | GSERROR5 | SEC; BRA rdhbye |

### RdIWM

| Address | Label | Description |
|---------|-------|-------------|
| $FF5B18 | RDIWM | PEA $FFE1; PLB - set bank $E1 |
| $FF5B20 | | LDA l6clr+TheOff; BPL *-3 |
| $FF5B28 | | PLB; RTS - restore bank, return |

### OpenWndw (Interrupt Window)

| Address | Label | Description |
|---------|-------|-------------|
| $FF5B30 | OPENWNDW | LDA IntEnbl - check if IRQ enabled |
| $FF5B38 | | AND #$04; BNE CloseWndw |
| $FF5B40 | | JSR SavFWzp |
| $FF5B44 | | JSR ResSysZp |
| $FF5B48 | | LDA CyaSave; STA CyaReg |
| $FF5B50 | | CLI - enable interrupts |
| $FF5B52 | | NOP - brief window |
| $FF5B54 | | SEI - disable interrupts |
| $FF5B58 | | Restore CYA, mode |
| $FF5B68 | | JSR SavSyszp; JSR ResFwZp |
| $FF5B70 | CLOSEWNDW | RTS |

## Packet Helpers ($FF5B80-$FF5BFF)

| Address | Label | Description |
|---------|-------|-------------|
| $FF5B80 | SEND80 | LDA #$80 - send $80 byte |
| $FF5B84 | SENDBYTE | LDY l6clr,x; BPL SendByte |
| $FF5B8C | | STA l6set,x; EOR checksum; RTS |
| $FF5BA0 | RESETCHAIN | JSR ClrPhases - reset SmartPort bus |
| $FF5BA8 | | LDA reqset,x; LDA ca2set,x |
| $FF5BB0 | | LDY #80; JSR YMSWait - 80ms delay |
| $FF5BB8 | | JSR ClrPhases; PHK; PLB; RTS |
| $FF5BC0 | YMSWAIT | JSR OneMS; DEY; BNE YMSWait; RTS |
| $FF5BD0 | ONEMS | 1 millisecond delay loop |
| $FF5BF0 | ENABLECHAIN | LDX #$60 |
| $FF5BF4 | | JSR SetBankE1 |
| $FF5BF8 | | LDA ca1set,x; LDA lstrbset,x |
| $FF5C00 | | PHK; PLB; RTS |
| $FF5C08 | CLRPHASES | LDX #$60 - clear all IWM phases |
| $FF5C10 | | LDA reqclr,x; LDA ca1clr,x |
| $FF5C18 | | LDA ca2clr,x; LDA lstrbclr,x |
| $FF5C20 | | PHK; PLB; RTS |

## SendData / SendPack ($FF5C30-$FF5CFF)

| Address | Label | Description |
|---------|-------|-------------|
| $FF5C30 | SENDDATA | LDA #<RC2; LDY #>RC2 |
| $FF5C38 | | JSR SendPile |
| $FF5C40 | | BCC sdoubt |
| $FF5C44 | COMRST | LDA #CommReset; JSR AssignID |
| $FF5C50 | SDOUBT | RTS |
| $FF5C58 | SENDPACK | JSR SendPile - try to send |
| $FF5C60 | | BCC sdoubt |
| $FF5C64 | | JSR ComRst - reset on failure |
| $FF5C70 | | Restore bytecount |
| $FF5C80 | SENDPILE | LDA #<RC1; LDY #>RC1 |
| $FF5C88 | ALTSENDPILE | STA Retry; TYA; STA Retry2 |
| $FF5C98 | SPILE1 | Save bytecount |
| $FF5CA0 | | JSR SendOnePack |
| $FF5CA8 | | Restore bytecount |
| $FF5CB0 | | BCC spilout |
| $FF5CB8 | | DEC retry; BNE spile2 |
| $FF5CC0 | | DEC retry2; BPL spile2 |
| $FF5CC8 | SPILOUT | RTS |
| $FF5CD0 | SPILE2 | BRA spile1 - retry |
| $FF5CD8 | RECPACK | LDA #<RC2; STA Retry |
| $FF5CE0 | RPK1 | JSR ReceivePack |
| $FF5CE8 | | BCC rpout |
| $FF5CF0 | | LDY #1; JSR YMSWait |
| $FF5CF8 | | JSR dberror |
| $FF5D00 | RPOUT | RTS |

## Divide7 / Checksum ($FF5D10-$FF5DFF)

### Lookup Tables

| Address | Label | Description |
|---------|-------|-------------|
| $FF5D10 | PDIV7TAB | DC.B 0,36,73 - DIV 7 for pages |
| $FF5D14 | PMOD7TAB | DC.B 0,4,1 - MOD 7 for pages |
| $FF5D18 | DIV7TAB | DC.B 0,1,2,4,9,18 - DIV 7 bits |
| $FF5D20 | MOD7TAB | DC.B 0,1,2,4,1,2 - MOD 7 bits |
| $FF5D28 | AUXPTRINC | DC.B 0,$7F,$FF |

### WritePrep / Divide7

| Address | Label | Description |
|---------|-------|-------------|
| $FF5D30 | WRITEPREP | (alias for Divide7) |
| $FF5D30 | DIVIDE7 | Set up auxptr, calculate DIV/MOD 7 |
| $FF5D40 | | LDX bytecounth |
| $FF5D48 | SAP1 | Adjust auxptr for page count |
| $FF5D58 | NOAUXPTR | Look up first-order DIV/MOD |
| $FF5D68 | DIVIDE3 | Loop for 5 high bits |
| $FF5D70 | DIVIDE4 | Add MOD7 contribution |
| $FF5D80 | DIVIDE1 | Store updated MOD |
| $FF5D90 | DIVIDE2 | Next bit |
| $FF5DA0 | DIVIDE5 | Done with DIV/MOD |

### PreCheck

| Address | Label | Description |
|---------|-------|-------------|
| $FF5DB0 | PRECHECK | Calculate XOR checksum |
| $FF5DB8 | | LDA buffer+1; PHA |
| $FF5DC0 | | LDA #0; LDX bytecounth |
| $FF5DC8 | XOR2 | Full page checksum loop |
| $FF5DD0 | XOR1 | EOR [buffer],y; EOR [auxptr],y |
| $FF5DE0 | XOR5 | Advance buffer |
| $FF5DF0 | LASTPASS | Final partial page |
| $FF5E00 | XOR3 | Remaining bytes loop |
| $FF5E10 | XOR4 | Store checksum, restore buffer |

## DetTopBits / Sun ($FF5E20-$FF5EFF)

| Address | Label | Description |
|---------|-------|-------------|
| $FF5E20 | DETTOPBITS | Calculate topbits for odd bytes |
| $FF5E28 | | LDY oddbytes; DEY |
| $FF5E30 | GTBOB | Loop: get MSBs |
| $FF5E40 | | Set up buffer2 = buffer + oddbytes |
| $FF5E60 | SUN | Prime write pump for groups of 7 |
| $FF5E68 | | JSR setbank0 |
| $FF5E70 | SUN2 | Copy first 7 bytes to pipeline |
| $FF5E80 | SUN1 | ROR topbits |
| $FF5E90 | SUN3 | Advance buffer2 by 7 |

## IWM Control ($FF5EA0-$FF5EFF)

| Address | Label | Description |
|---------|-------|-------------|
| $FF5EA0 | SETIWMODE | Set IWM mode register |
| $FF5EA8 | | JSR SetBankE1 |
| $FF5EB0 | | LDA monclr+$60 - motor off |
| $FF5EB8 | | LDA l6set+$60 - mode reg access |
| $FF5EC0 | BIZ | TYA; STA l7set+$60 - try setting |
| $FF5EC8 | CAREFUL | TYA; EOR l7clr+$60 - verify |
| $FF5ED0 | | AND #$1F; BNE biz - retry if wrong |
| $FF5ED8 | | PHK; PLB; RTS |
| $FF5EE0 | WAITIWMOFF | Wait for Disk II motor off |
| $FF5EE8 | | LDX #$60; JSR SetBankE1 |
| $FF5EF0 | | LDA l7clr,x; LDA l6set,x |
| $FF5EF8 | WIWM1 | LDA l7clr,x; AND #$20; BNE wiwm1 |
| $FF5F08 | WIWM2 | 700µs additional delay |
| $FF5F18 | | PHK; PLB; RTS |
| $FF5F20 | RCVCOUNT | Calculate received byte count |
| $FF5F28 | | LDA grp7ctr; TAY |
| $FF5F30 | TIMES7 | ASL a; ROL grp7ctr loop |
| $FF5F40 | T71 | Subtract oddbytes |
| $FF5F50 | T72 | LDY grp7ctr; RTS |

## Main Entry ($FF5F60-$FF60FF)

| Address | Label | Description |
|---------|-------|-------------|
| $FF5F60 | ENTRY | PHK; PLB - set bank $FF |
| $FF5F64 | | BCC bentry - branch if not boot |
| $FF5F68 | | JMP bootcode |
| $FF5F70 | BENTRY | CLD - clear decimal |
| $FF5F74 | | PHP; save interrupt state |
| $FF5F78 | | LDA 1,s; STA IntEnbl |
| $FF5F80 | | SEI - disable interrupts |
| $FF5F84 | | JSR SavSysZP - save zero page |
| $FF5F90 | | Check for SmartPort vs ProDOS |
| $FF5FA0 | NOPLAY | JSR WaitIWMOff |
| $FF5FB0 | | Check Power1/Power2 for init |
| $FF5FC0 | | ProDOS parameter copy |
| $FF5FE0 | SKIPC1 | BRL skipcopy |
| $FF5FE8 | SP1 | SmartPort parameter handling |
| $FF5FF0 | | LDY #1; LDA [buffer],y - get command |
| $FF6000 | | Check for extended call |
| $FF6010 | NONEXTPL | STX buffer - set parm pointer |
| $FF6020 | | Validate command code |
| $FF6030 | ERRBADC | LDA #BadCmd |
| $FF6038 | ERRORHITCH | JMP Error |
| $FF6040 | NOEH | Check parameter count |
| $FF6050 | OKAYCNT | REP #$20; copy parameters |
| $FF6060 | COPYLOOP | Copy parameter bytes |
| $FF6080 | NOMASH | PHK; PLB |
| $FF6088 | | Check for unit 0 calls |
| $FF60A0 | | JSR NONtoEXT - convert format |
| $FF60B0 | NOTINIT | Check for Status command |
| $FF60C0 | NIN1 | Clear status buffer |
| $FF60D0 | | Return NumDevices, interrupt status |
| $FF60E0 | MAYBECTRL | Check for Control command |
| $FF60F0 | ENABINT | (not supported) |
| $FF60F0 | DISABINT | LDA #NoInt |
| $FF60F8 | BUNIT | LDA #badUnit |

## Command Dispatch ($FF6100-$FF61FF)

| Address | Label | Description |
|---------|-------|-------------|
| $FF6100 | SKIPCOPY | LDA NumDevices; verify unit |
| $FF6110 | RESENDCMD | Set up command packet |
| $FF6120 | | LDA #cmdlength; STA bytecountl |
| $FF6130 | NOTSTAT | Swap Unit/ParmCount |
| $FF6140 | | Check unit remapping |
| $FF6150 | | LDA ReMap,x - get remapped unit |
| $FF6160 | NOREMAP | Dispatch to device driver |
| $FF6168 | | CMP RamUnit; BEQ RamDsptch |
| $FF6170 | | CMP RomUnit; BEQ RomDsptch |
| $FF6178 | | JSR AppleDisk - 3.5" drive |
| $FF6180 | DEXIT | JMP SonyRet |
| $FF6188 | RAMDSPTCH | JSR StatSet; JSR RamDisk |
| $FF6198 | RRET | Save transfer count |
| $FF61A0 | ROMDSPTCH | JSR StatSet; JSR RomDisk |
| $FF61B0 | SMARTBUSS | UniDisk 3.5 / SmartPort bus |
| $FF61B8 | | LDA CMDCode; AND #$40; ORA #$80 |
| $FF61C0 | | STA WPacketType |
| $FF61C8 | | JSR ClrPhases; JSR SendPack |
| $FF61D0 | | BCS behitch |
| $FF61D8 | | Set up buffer for data transfer |
| $FF61F0 | BUFFOK | Check if data send required |

## Results Handling ($FF6200-$FF62FF)

| Address | Label | Description |
|---------|-------|-------------|
| $FF6200 | NOXTRASEND | Check for ProDOS status call |
| $FF6210 | GETRESULTS | JSR RecPack |
| $FF6220 | | BCC RxPack1 |
| $FF6228 | | Retry logic |
| $FF6240 | RXPACK1 | JSR Rcvcount; JSR squirrel |
| $FF6250 | | JSR SetBankE1 |
| $FF6258 | SONYRET | Check for ProDOS status call |
| $FF6270 | | Return block count for ProDOS |
| $FF6280 | NOERROR | LDA statbyte |
| $FF6288 | ERROR | JSR SetBankE1; error handling |
| $FF62A0 | | ProDOS error mapping |
| $FF62C0 | SA2 | STA SHTemp1 - save error |
| $FF62C8 | | PHB; JSR RestoreIWM |
| $FF62D0 | | JSR ResSysZP - restore ZP |
| $FF62E0 | | PLB; PLP - restore state |
| $FF62E8 | | Load X, Y from SHTempX/Y |
| $FF62F0 | | Set carry if error |
| $FF62F8 | | RTL - return to caller |

## NONtoEXT ($FF6300-$FF633F)

| Address | Label | Description |
|---------|-------|-------------|
| $FF6300 | NONTOEXT | Convert non-extended to extended format |
| $FF6308 | | LDA CmdCode; CMP #8 |
| $FF6310 | MAPEXT | REP #$20 - 16-bit mode |
| $FF6318 | | Remap parameters |
| $FF6338 | | SEP #$30; RTS |

## RestoreIWM ($FF6340-$FF637F)

| Address | Label | Description |
|---------|-------|-------------|
| $FF6340 | RESTOREIWM | JSR SetBankE1 |
| $FF6348 | | LDA monclr+$60 - motor off |
| $FF6350 | | BIT l6set+$60 - mode reg access |
| $FF6358 | | LDA #$2B; STA l7set+$60 - speed up |
| $FF6360 | | LDY #5; delay loop |
| $FF6368 | WAITOFF | LDA l7clr+$60; wait motor off |
| $FF6378 | | LDY #0; LDX #$60; JSR SetIWMode |
| $FF6388 | | Clear phases; PHK; PLB; RTS |

## AssignID ($FF6390-$FF64FF)

| Address | Label | Description |
|---------|-------|-------------|
| $FF6390 | ASSIGNID | STA assignflg - save init type |
| $FF6398 | | Save command state |
| $FF63B0 | NOTLDINIT | Initialize ReMap table |
| $FF63C0 | INITMAP | STA RamUnit,x loop |
| $FF63D0 | INITMAP0 | TXA; STA ReMap-1,x loop |
| $FF63E0 | | INC Unit; JSR RamDisk |
| $FF63F0 | | BCS RomTime |
| $FF63F8 | | STA RamUnit; INC Unit |
| $FF6400 | ROMTIME | JSR RomDisk |
| $FF6410 | | BCS DoDSony |
| $FF6418 | | STA RomUnit; INC Unit |
| $FF6420 | DODSONY | JSR AppleDisk (loop) |
| $FF6440 | SMARTTIME | LDA #00; STA diskreg |
| $FF6448 | | JSR resetchain |
| $FF6460 | MDEV0 | INC Unit |
| $FF6468 | MORDEVICES | JSR SendOnePack |
| $FF6480 | MDEV2 | JSR ReceivePack |
| $FF6490 | MDEV1 | Store NumDevices |
| $FF64A0 | | Restore command state |
| $FF64C0 | | Set Power1/Power2 |
| $FF64D0 | GOMAP | Boot device remapping |
| $FF64E0 | RRMAP | RAM/ROM disk remap |
| $FF64F0 | DISKMAP | Disk remap |
| $FF6500 | MAPTIME | STA ReMap |
| $FF6510 | DOMAP | TXA; STA ReMap,x loop |
| $FF6520 | DONEIT | RTS |

## Utility Functions ($FF6530-$FF65FF)

| Address | Label | Description |
|---------|-------|-------------|
| $FF6530 | SQUIRREL | STA SHTempX; TYA; STA SHTempY; RTS |
| $FF6540 | SETBANK0 | PEA $0000; BRA SetBank |
| $FF6548 | SETBANKE1 | PEA $E1E1 |
| $FF6550 | SETBANK | PLB; PLB; RTS |

## Zero Page Save/Restore ($FF6560-$FF65FF)

| Address | Label | Description |
|---------|-------|-------------|
| $FF6560 | SAVSYSZP | PHB; REP #$30 |
| $FF6568 | | LDA #ZPsize-1; MVN Bank00,BankE1 |
| $FF6580 | | Save slot ROM select |
| $FF6590 | | JSL Slot_Arbiter |
| $FF65A0 | | Configure slot 6 internal |
| $FF65B0 | | PLB; RTS |
| $FF65C0 | RESSYSZP | PHB; REP #$30 |
| $FF65C8 | | MVN BankE1,Bank00 - restore ZP |
| $FF65E0 | | Restore slot arbiter |
| $FF65F0 | | Restore slot ROM select |
| $FF6600 | | PLB; RTS |
| $FF6610 | SAVFWZP | PHB; REP #$30 |
| $FF6618 | | MVN Bank00,BankE1 to FWSavRam |
| $FF6630 | | SEP #$30; PLB; RTS |
| $FF6640 | RESFWZP | PHB; REP #$30 |
| $FF6648 | | MVN BankE1,Bank00 from FWSavRam |
| $FF6660 | | SEP #$30; PLB; RTS |
| $FF6670 | STATSET | LDA ProFlag; status redirection |
| $FF6680 | RDGO | LDX Unit; LDA CmdPCount; RTS |

## Boot Code ($FF6690-$FF66FF)

| Address | Label | Description |
|---------|-------|-------------|
| $FF6690 | BOOTCODE | LDA BramBuffer+$28 - check boot device |
| $FF66A0 | | Copy boot command table |
| $FF66B0 | | Check for RAM disk format |
| $FF66C0 | | JSL bentry - read block 0 |
| $FF66D0 | | BCS booterr |
| $FF66D8 | | LDA $800; verify boot block |
| $FF66E0 | | LDA $801; BEQ booterr |
| $FF66E8 | | LDX #$50; CLC; RTL |
| $FF66F0 | BOOTERR | Error handling |
| $FF6710 | BEND1 | Error type determination |
| $FF6720 | BEND2 | |
| $FF6730 | BEND3 | |
| $FF6740 | | JSR PrintMsg |
| $FF6750 | AUTO0 | LDA #$27; RTL |
| $FF6760 | BOOTTAB | DC.B READCMD,$50,0,8,0,0 |

## Cold Reset ($FF6770-$FF67FF)

| Address | Label | Description |
|---------|-------|-------------|
| $FF6770 | RESET | PHP; SEI - save/disable interrupts |
| $FF6778 | | LDA 1,s; STA IntEnbl |
| $FF6780 | | PHB; JSR SetBankE1 |
| $FF6788 | | JSR SavSysZP |
| $FF6790 | | Save/set CYA register |
| $FF67A0 | | Clear AccessFlg |
| $FF67B0 | | Determine reset type |
| $FF67C0 | | JSR AssignID |
| $FF67D0 | | JSR RestoreIWM |
| $FF67E0 | | Restore CYA, ZP |
| $FF67F0 | | PLB; PLP; RTS |

## RAM Disk ($FF6800-$FF68FF)

| Address | Label | Description |
|---------|-------|-------------|
| $FF6800 | RAMDISK | PHB; JSR SetBankE1 |
| $FF6808 | | LDA StateReg; PHA |
| $FF6810 | | Check command code |
| $FF6820 | | Check parameter count |
| $FF6830 | | Determine transfer direction |
| $FF6850 | | Check RAMRD/RAMWRT state |
| $FF6860 | FUTZADDR | Adjust address for aux mem |
| $FF6880 | | JSL $E10000 (tool call $0A0D) |
| $FF6890 | | Restore state; PLB |
| $FF68A0 | FUTZIT | Address adjustment |
| $FF68B0 | NOADDFUTZ | RTS |

## ROM Disk ($FF68C0-$FF68FF)

| Address | Label | Description |
|---------|-------|-------------|
| $FF68C0 | ROMDISK | LDA CMDCode - check for init |
| $FF68D0 | | Search for "ROMDIS" signature |
| $FF68E0 | | JSL RomDriver |
| $FF68F0 | | CLC; LDA statbyte; RTS |
| $FF6900 | | SEC; LDA #$28; RTS - no ROM disk |
| $FF6908 | RDID | DC.B 'ROMDIS' |