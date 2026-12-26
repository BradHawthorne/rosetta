# Apple IIGS Monitor Function Map

| Property | Value |
|----------|-------|
| Component | Apple IIGS Monitor Function Map |
| Source Files | `GSFirmware/Monitor/autostart.aii`, `MON.DISPATCHER.aii`, `DEBUG.aii`, `DISASM.MINIASM.aii` |
| Address Range | $FF7600 - $FFBFFF |
| Size | 18,944 bytes |


Source: `GSFirmware/Monitor/autostart.aii`, `MON.DISPATCHER.aii`, `DEBUG.aii`, `DISASM.MINIASM.aii`
Verified against System 6.0.1 source code.

## Autostart ROM Functions ($F800-$FFFF)

### Graphics Routines ($F800-$F88B)

| Address | Name | Description |
|---------|------|-------------|
| $F800 | PLOT | Plot point at (Y, A/2) |
| $F80E | PLOT1 | Plot point (internal) |
| $F819 | HLINE | Draw horizontal line |
| $F828 | VLINE | Draw vertical line |
| $F832 | CLRSCR | Clear full screen |
| $F836 | CLRTOP | Clear top of screen |
| $F838 | CLRSC2 | Clear screen to V2 |
| $F847 | GBASCALC | Calculate graphics base address |
| $F85F | NXTCOL | Next color |
| $F864 | SETCOL | Set color |
| $F871 | SCRN | Read screen |
| $F879 | SCRN2 | Screen read helper |
| $F87D | RTMSKZ | Return masked value |
| $F880 | DBTOE1 | Set data bank to E1 |

### Utility Entry Points ($F88C-$F8D0)

| Address | Name | Description |
|---------|------|-------------|
| $F886 | GONEWGETNUM | New GETNUM entry |
| $F88C | INSDS1_2 | Fetch instruction opcode |
| $F88E | INSDS2 | Get 6502 instruction length |
| $F890 | GET816LEN | Get 65816 instruction length |
| $F893 | DOFFCOUT | Bank FF COUT entry |
| $F896 | DOFFCOUT1 | Bank FF COUT1 entry |
| $F899 | DONEWBELL2 | New speaker bell |
| $F89B | GOTOBANKFF | Dispatch to bank FF |
| $F8B5 | MAINSIDE | Return from bank FF |
| $F8BA | SETMEMORY00 | Memory fill for DOS |
| $F8D0 | INSTDSP | Instruction display |
| $F8D5 | MAINEXIT | Exit from bank FF |

### Reset and Boot ($F8D9-$F93A)

| Address | Name | Description |
|---------|------|-------------|
| $F8D9 | SPATFNS | Applesoft HLIN extension |
| $F8F4 | NEWRESET2 | Secondary reset handler |
| $F913 | SHOWCP | Show Control Panel |
| $F924 | JUMPERON | TS jumper check |
| $F925 | TRYAPTALK | Try AppleTalk boot |
| $F93A | GETAN3STATUS | Get AN3 status |

### Print Routines ($F940-$F953)

| Address | Name | Description |
|---------|------|-------------|
| $F940 | PRNTYX | Print Y then X |
| $F941 | PRNTAX | Print A then X |
| $F944 | PRNTX | Print X |
| $F948 | PRBLNK | Print 3 blanks |
| $F94A | PRBL2 | Print X blanks |
| $F953 | PCADJ | PC adjust |

### Text Copy and Mode ($F962-$F980)

| Address | Name | Description |
|---------|------|-------------|
| $F962 | TEXT2COPY | Text page 2 copy toggle |
| $F968 | SETP2REG | Set page 2 register |
| $F96E | GETLENGTH1 | Get instruction length |
| $F97B | NOTCR3 | Not CR processing |

### Character Tables ($F99A-$FA00)

| Address | Name | Description |
|---------|------|-------------|
| $F99A | CHRTBL | Command character table |
| $F9BA | SUBTBL | Subroutine dispatch table |
| $F9DA | WARMUPAPTALK | Warm start AppleTalk |
| $F9E9 | ENBDATAREG | Enable data register ints |
| $F9F3 | D2D | Disk II detect |
| $FA28 | T480CARD | Test for 80-col card |
| $FA2A | T480CARD2 | 80-col card test (internal) |

### Interrupt Handlers ($FA40-$FA62)

| Address | Name | Description |
|---------|------|-------------|
| $FA40 | OLDIRQ | Old IRQ entry |
| $FA43 | OLDBRK2 | Old BRK continuation |
| $FA4C | BREAK | Break entry |
| $FA54 | GOBRK | Go to break vector |
| $FA57 | (BRKV) | Break vector jump |
| $FA59 | OLDBRK | Old break handler |

### Reset Entry ($FA62-$FAA6)

| Address | Name | Description |
|---------|------|-------------|
| $FA62 | RESET | Main reset entry |
| $FA67 | FBBYTE | FB byte location |
| $FAA6 | PWRUP | Power-up routine |

### Boot Scanning ($FAA6-$FB2F)

| Address | Name | Description |
|---------|------|-------------|
| $FAB2 | SETPLP2 | Set pointer for scan |
| $FABA | SLOOP | Slot scan loop |
| $FACF | NODISK | No disk handler |
| $FAD7 | REGDSP | Register display |
| $FADC | NODISK1 | No disk continuation |
| $FADF | NOFIX | No fix needed |
| $FAE5 | WHO2BOOT | Who to boot |
| $FAF0 | BOOTSMART | Boot SmartPort |
| $FAF2 | WHO2BOOT2 | Boot from slot |
| $FAF8 | SCAN2BOOT | Scan to boot |
| $FAFD | PWRCON | Power-up constants |

### Identification ($FB00-$FB2F)

| Address | Name | Description |
|---------|------|-------------|
| $FAFF | (0) | Must be $00 |
| $FB00 | DISKID | Disk ID bytes |
| $FB09 | APPLEMSG | "Apple ][" message |
| $FB11 | XLTBL | ESC key translation |
| $FB19 | RTBL | Register names "AXYPS" |
| $FB1E | PREAD | Paddle read |
| $FB21 | PREAD4 | Paddle read with timeout |
| $FB24 | MAYBEAPTALK | Maybe AppleTalk boot |
| $FB2A | DOFFSVK | Set video/keyboard |
| $FB2F | INIT | Initialize |

### Video Mode ($FB2F-$FB5B)

| Address | Name | Description |
|---------|------|-------------|
| $FB39 | SETTXT | Set text mode |
| $FB40 | SETGR | Set graphics mode |
| $FB4B | SETWND | Set window |
| $FB51 | SETWND2 | Set window (40-col) |
| $FB55 | REGIDA | Register ID A |
| $FB57 | REGIDX | Register ID X |
| $FB59 | REGIDY | Register ID Y |
| $FB5B | TABV | Vertical tab to row |

### Display Messages ($FB60-$FB78)

| Address | Name | Description |
|---------|------|-------------|
| $FB60 | APPLEII | Display "Apple II" |
| $FB68 | MCOFFSET | Mouse card offset |
| $FB6C | MIDVALUE | Mouse ID values |
| $FB6F | SETPWRC | Set power-up check |
| $FB78 | VIDWAIT | Video wait (Ctrl-S) |
| $FB88 | KBDWAIT | Keyboard wait |
| $FB91 | NOWAIT | No wait |

### ESC Handling ($FB93-$FBB3)

| Address | Name | Description |
|---------|------|-------------|
| $FB93 | ESCNOW | ESC immediate |
| $FB9E | ESCNEW | ESC new handler |
| $FBA8 | ESCOLD | ESC old handler |
| $FBB3 | VERSION | Version byte ($06) |
| $FBB4 | ESC1 | ESC sequence 1 |
| $FBBF | ZIDBYTE2 | ID byte 2 ($00) |
| $FBC0 | ZIDBYTE | ID byte ($E0) |

### Base Calculation ($FBC1-$FBDD)

| Address | Name | Description |
|---------|------|-------------|
| $FBC1 | BASCALC | Calculate base address |
| $FBD4 | CHKBELL | Check for bell char |
| $FBDD | BELL1 | Bell routine |
| $FBE2 | BELL1_2 | Bell alternate |
| $FBE4 | BELL2 | Bell via speaker |
| $FBE6 | DOPREAD4 | Do paddle read |
| $FBEB | DOPREAD | Paddle read entry |

### Store/Advance ($FBF0-$FC10)

| Address | Name | Description |
|---------|------|-------------|
| $FBF0 | STORADV | Store and advance |
| $FBF4 | ADVANCE | Advance cursor |
| $FBFB | RTS3 | Return |
| $FBFD | VIDOUT | Video output |
| $FBFF | VIDOUT2 | Video output internal |
| $FC0B | BS | Backspace |
| $FC10 | (BS entry) | Backspace entry |

### Cursor Movement ($FC1A-$FC70)

| Address | Name | Description |
|---------|------|-------------|
| $FC1A | UP | Cursor up |
| $FC22 | VTAB | Vertical tab |
| $FC24 | VTABZ | VTAB with address |
| $FC26 | GOTOFF | Go to bank FF |
| $FC2D | ESC1_2 | ESC sequence 2 |
| $FC42 | CLREOP | Clear end of page |
| $FC46 | NEWVW | New video wait |
| $FC58 | HOME | Home cursor |
| $FC5D | TSTFORCUR | Test for cursor |
| $FC62 | CR | Carriage return |
| $FC66 | LF | Line feed |
| $FC70 | SCROLL | Scroll screen |

### Clear/BS Helpers ($FC70-$FCA8)

| Address | Name | Description |
|---------|------|-------------|
| $FC73 | DOCOUT1 | Do COUT1 |
| $FC7A | BS2 | Backspace continuation |
| $FC85 | TSTCTL | Test control char |
| $FC93 | TSTCTL3 | Test for 80 cols |
| $FC98 | TSTCTL4 | Test control 4 |
| $FC9B | INSDS1 | Instruction display |
| $FC9C | CLREOL | Clear end of line |
| $FC9E | CLREOLZ | Clear EOL with Y |
| $FCA8 | WAIT | Delay loop |

### Address Increment ($FCB4-$FCC9)

| Address | Name | Description |
|---------|------|-------------|
| $FCB4 | NXTA4 | Increment A4 |
| $FCBA | NXTA1 | Increment A1, compare A2 |
| $FCC9 | HEADR | (Tape header - dummy RTS) |

### Input Wait ($FCCA-$FD0C)

| Address | Name | Description |
|---------|------|-------------|
| $FCCA | UPMON | Upshift monitor char |
| $FCD4 | WAITNEW1 | New wait routine |
| $FCE9 | TSTFORCUR2 | Test cursor 2 |
| $FD02 | RDESC | Read ESC sequence |
| $FD05 | TOGOTOFF2 | Go to bank FF |
| $FD0B | NEWRDKEY | New read key |
| $FD0C | RDKEY | Read key |
| $FD10 | FD10 | Read key internal |

### Key Input ($FD12-$FD35)

| Address | Name | Description |
|---------|------|-------------|
| $FD12 | TSTFORCUR4 | Enter 80 columns |
| $FD18 | RDKEY1 | Read key via hooks |
| $FD1B | KEYIN | Key input |
| $FD1F | RDKEY0 | Read key setup |
| $FD24 | NOTCR2 | Not CR processing |
| $FD2F | ESC | ESC handler |
| $FD35 | RDCHAR | Read character |

### Line Input ($FD3B-$FD92)

| Address | Name | Description |
|---------|------|-------------|
| $FD3B | GOIRQ | Go to IRQ vector |
| $FD3E | PICKFIX | Fix pick for 80 cols |
| $FD47 | NOTCR | Not carriage return |
| $FD4B | NOTCR4 | Not CR continuation |
| $FD5F | BCKSPC | Backspace in input |
| $FD67 | GETLNZ | Get line with CR |
| $FD6A | GETLN | Get line |
| $FD6C | GETLN0 | Get line with prompt |
| $FD6F | GETLN1 | Get line core |
| $FD7B | NXTCHAR | Next character in input |
| $FD88 | CROUT1 | CR with clear EOL |
| $FD8E | CROUT | Carriage return out |

### Address Print ($FD92-$FDDA)

| Address | Name | Description |
|---------|------|-------------|
| $FD92 | PRA1 | Print CR, A1 in hex |
| $FD9A | XPRADDR | Print address |
| $FD9E | XAM8 | Examine 8 bytes |
| $FDA4 | XAM | Examine memory |
| $FDA7 | XAMPM | Examine ± mode |
| $FDB5 | TESTDEL | Test for delete key |
| $FDCB | TONEWVW | To new video wait |

### Hex Output ($FDDA-$FE1F)

| Address | Name | Description |
|---------|------|-------------|
| $FDDA | PRBYTE | Print byte in hex |
| $FDE3 | PRHEX | Print hex nibble |
| $FDE5 | PRHEXZ | Print hex (masked) |
| $FDED | COUT | Character output |
| $FDF0 | COUT1 | Character output 1 |
| $FDF6 | COUTZ | Character output Z |
| $FDF7 | COUTZ1 | Character output internal |
| $FDFF | BL1 | Blank 1 |
| $FE04 | BLANK | Blank handler |
| $FE0B | SETMODE | Set monitor mode |
| $FE10 | SETMDZ | Set mode Z |
| $FE14 | USR | User vector call |
| $FE1F | IDROUTINE | ID routine entry |

### Memory Operations ($FE2C-$FE80)

| Address | Name | Description |
|---------|------|-------------|
| $FE2C | MOVE | Move memory |
| $FE35 | NEWRESET | New reset handler |
| $FE45 | SETVIDKBD | Set video and keyboard |
| $FE4D | GOTXT1 | Go to text page 1 |
| $FE55 | GOTXT11 | Go to text page 1 (alt) |
| $FE5E | VFY | Verify memory |
| $FE63 | A1PC | Address 1 to PC |
| $FE6C | TONEWRTNS | To new routines |
| $FE73 | TONEWRTNS2 | To new routines 2 |
| $FE75 | DSPCOUNT | Display count |

### Video Mode Set ($FE80-$FEB6)

| Address | Name | Description |
|---------|------|-------------|
| $FE80 | SETINV | Set inverse mode |
| $FE84 | SETNORM | Set normal mode |
| $FE87 | SETIFLG | Set inverse flag |
| $FE89 | SETKBD | Set keyboard |
| $FE8B | INPORT | Input port |
| $FE8D | INPRT | IN# handler |
| $FE93 | SETVID | Set video |
| $FE95 | OUTPORT | Output port |
| $FE97 | OUTPRT | PR# handler |
| $FE99 | IOPRT | I/O port setup |
| $FEAA | IOPRT2 | I/O port internal |
| $FEAC | BASCONT | BASIC continue |
| $FEAF | GOTXT2 | Go text 2 |
| $FEB3 | MONDSKACC | Monitor desk accessory |

### Go/Resume ($FEB6-$FECD)

| Address | Name | Description |
|---------|------|-------------|
| $FEB6 | GO | Go command |
| $FEBD | QUITMON | Quit monitor |
| $FEC8 | NEWREGZ | New register display |
| $FECD | WRITE | (Tape write - dummy) |

### Monitor Commands ($FECE-$FF13)

| Address | Name | Description |
|---------|------|-------------|
| $FECE | MAKENATIVE | Make native mode |
| $FECF | UTILITY | Utility call |
| $FED0 | X816 | JSL execute |
| $FED1 | GO816 | JSR execute |
| $FED2 | LITASC | Literal ASCII |
| $FED3 | CMDZAP | Zap command |
| $FED4 | PTRNSET | Pattern set |
| $FED5 | LIST | List/disassemble |
| $FED6 | EQUALS | Equals delimiter |
| $FED7 | RESUME | Resume (JMP) |
| $FED8 | STEP | Step |
| $FED9 | TRACE | Trace |
| $FEDA | STOR | Store |
| $FEDB | MINI | Mini-assembler |
| $FEDC | XVERIFY | Verify |
| $FEDD | XMOVE | Move |
| $FEDE | SEARCH | Pattern search |
| $FEE0 | TONEWRTNS | Dispatch to routines |
| $FEE3 | REGSET | Register setup |
| $FEE6 | GOTOFF4 | Go to bank FF |
| $FEE9 | NEWFIXSEV | New fix soft entry |
| $FEEE | XBASIC | BASIC entry |
| $FEF1 | ESC1_1 | ESC sequence |
| $FEFA | CRMON | CR in monitor |
| $FEFD | READ | (Tape read - dummy) |
| $FEFE | LT | Less-than delimiter |

### Monitor Desk Acc ($FF0A-$FF13)

| Address | Name | Description |
|---------|------|-------------|
| $FF0A | MONDSKACC2 | Monitor desk acc 2 |
| $FF13 | NNBL | Next non-blank |

### Input Parsing ($FF1A-$FF65)

| Address | Name | Description |
|---------|------|-------------|
| $FF1A | LOOKASC | Look for ASCII |
| $FF2D | PRERR | Print "ERR" |
| $FF3A | BELL | Bell sound |
| $FF3F | RESTORE | Restore registers |
| $FF4A | SAVE | Save registers |
| $FF4C | SAV1 | Save 1 |
| $FF58 | IORTS | RTS instruction |
| $FF59 | OLDRST | Old reset |
| $FF5F | SETPRMPT | Set prompt |

### Monitor Core ($FF65-$FFBE)

| Address | Name | Description |
|---------|------|-------------|
| $FF65 | MON | Monitor entry |
| $FF69 | MONZ | Monitor Z entry |
| $FF6C | MONZ2 | Monitor Z2 entry |
| $FF70 | MONZ4 | Monitor Z4 entry |
| $FF73 | NXTITM | Next item |
| $FF8A | DIG | Digit handler |
| $FF90 | NXTBIT | Next bit shift |
| $FFA0 | (mode copy) | Mode copy loop |
| $FFA7 | GETNUM | Get number |
| $FFAD | NXTCHR | Next character |
| $FFB9 | (lookup) | ASCII lookup |
| $FFBE | TOSUB | To subroutine |

### Monitor Exit ($FFC7-$FFE3)

| Address | Name | Description |
|---------|------|-------------|
| $FFC7 | ZMODE | Zero mode |
| $FFCB | PRODOSRTS | ProDOS RTS |
| $FFCC | GETLENGTH | Get instruction length |
| $FFD0 | DOSEF | DO SEF (verify cmd) |
| $FFD1 | ZMODEYSAV | Zero mode and YSAV |
| $FFD5 | FIXSPEED | Fix system speed |
| $FFDC | FIXSPEED2 | Fix speed (internal) |

### Interrupt Vectors ($FFE4-$FFFF)

| Address | Name | Content |
|---------|------|---------|
| $FFE4 | NCOP | Native COP vector |
| $FFE6 | NBREAK | Native BRK vector |
| $FFE8 | NABORT | Native ABORT vector |
| $FFEA | NNMI | Native NMI vector |
| $FFEC | (reserved) | Reserved |
| $FFEE | NIRQ | Native IRQ vector |
| $FFF0 | TOGETLENGTH | To get length |
| $FFF4 | ECOP | Emulation COP vector |
| $FFF6 | CHKSUMTWEAK | Checksum tweak bytes |
| $FFF8 | EABORT | Emulation ABORT vector |
| $FFFA | ENMI | Emulation NMI vector |
| $FFFC | ERESET | Emulation RESET vector |
| $FFFE | EBRKIRQ | Emulation BRK/IRQ vector |

## Monitor Dispatcher Functions (Bank $FF)

### SPELRESET Initialization

| Address | Name | Description |
|---------|------|-------------|
| $FF7600 | SPELRESET | Special cold start reset |

### MONPATCH Dispatcher

| Address | Name | Description |
|---------|------|-------------|
| $FF76xx | MONPATCH | Main monitor patch entry |
| $FF76xx | DISPATCHTBL | Video dispatch table |
| $FF76xx | DISPATCHTBL2 | Extended dispatch table |

### FFEXIT Handler

| Address | Name | Description |
|---------|------|-------------|
| $FF76xx | FFEXIT | Common bank FF exit |

## Disassembler Functions (DISASM.MINIASM.aii)

### Main Entry Points

| Name | Description |
|------|-------------|
| LISTFF | List/disassemble multiple instructions |
| CHKWAIT | Check for Ctrl-S pause |
| DISASEM | Disassemble one instruction |
| DISASEM2 | Disassemble without operand |
| INSDS3 | Get instruction format and length |
| XINSDS1 | Instruction display with address |

### Disassembler Support

| Name | Description |
|------|-------------|
| PRAEQX | Print A=X in hex |
| PRPCADDR | Print PC address |
| PR1BLNKFF | Print one blank |
| FIXPC | Fix PC after disassembly |
| DOMLIDATA | Display MLI data |
| DO1MLIDATA | Display 1 MLI data byte |

### Mini-Assembler Entry Points

| Name | Description |
|------|-------------|
| MINIFF | Mini-assembler entry |
| REL | Calculate relative address |
| BRANCHLONG | Handle BRL/PER instructions |
| MOVINST | Move assembled instruction to memory |
| MOVINST1 | Move instruction (internal) |
| GETOP | Get opcode from tables |
| TESTLEN | Test instruction length |

### Data Tables

| Name | Description |
|------|-------------|
| FMT1 | Format index table (64 bytes) |
| FMT2 | Address mode format table |
| FMT3 | Instruction length table |
| MNEML | Mnemonic left bytes |
| MNEMR | Mnemonic right bytes |
| CHAR1 | Format characters 1 |
| CHAR2 | Format characters 2 |
| CHAR3 | Format characters 3 (long modes) |

## Debug Functions (DEBUG.aii)

### Memory Operations

| Name | Description |
|------|-------------|
| ZMEMORY | Zap (fill) memory |
| XMOVE1 | Move memory (cross-bank capable) |
| XVFY | Verify memory |
| XSEARCH | Pattern search |
| SETPTRN | Set search pattern |

### MEMMOVER (Block Move)

| Name | Description |
|------|-------------|
| MEMMOVER | Main memory mover entry |
| MSINCDINC | Source inc, dest inc (MVN) |
| MSDECDDEC | Source dec, dest dec (MVP) |
| MSCONDCON | Source const, dest const |
| MSINCDCON | Source inc, dest const |
| MSDECDCON | Source dec, dest const |
| MSCONDINC | Source const, dest inc |
| MSDECDINC | Source dec, dest inc |
| MSCONDDEC | Source const, dest dec |
| MSINCDDEC | Source inc, dest dec |
| SETUPFORMVX | Setup for MVN/MVP |
| DOMVXONSTACK | Execute move on stack |

### Memory Access

| Name | Description |
|------|-------------|
| READBYT1 | Read byte from A1 |
| READBYTE | Read byte via X index |
| STORBYTE | Store byte |
| MEMACC1 | Memory access core |
| MEMEXIT | Memory exit with state restore |

## Key Micro Functions (KEYMICRO.CP.RESET.aii)

### Entry Points

| Name | Description |
|------|-------------|
| RESETFDB | Reset entry for key micro init |
| PANELFDB | Control Panel entry |

### Communication

| Name | Description |
|------|-------------|
| CMDSEND | Send command to key micro |
| SENDDATA | Send data byte |
| SENDDATA0 | Send data with error cleanup |
| RCVDATA | Receive data from key micro |
| COMMSEND | Common send routine |

### Configuration

| Name | Description |
|------|-------------|
| SETUPMODE | Setup mode byte |
| SETUPCNFG | Setup configuration bytes |
| SETKBDMSE | Setup keyboard mouse params |
| SETDISKEJ | Setup disk eject options |

### Error Handling

| Name | Description |
|------|-------------|
| NOTEMPTY | Command register not empty error |
| TIMEOUTERR | Timeout error |
| ADBERR | ADB error ($0911) |
| CLEAN4 | Clean 4 bytes from stack |

### Support Routines

| Name | Description |
|------|-------------|
| PUSH6 | Push 6 bytes on stack |
| RETSEC | Return with SEC |
| HISPEED | Set high-res mouse |
| SENDID | Send mouse handler ID |

## Control Panel Functions

### Screen Management

| Name | Description |
|------|-------------|
| CPSCREEN | Draw control panel screen |
| DRAWBOX | Draw screen box |
| DRAWLINE | Draw line of options |
| UPDATEOPT | Update current option |
| HIGHLIGHT | Highlight current line |

### Navigation

| Name | Description |
|------|-------------|
| KBDPOLL | Poll keyboard for input |
| MOVEUP | Move selection up |
| MOVEDOWN | Move selection down |
| MOVELEFT | Move option left |
| MOVERIGHT | Move option right |
| SELECTOPT | Select current option |

### Battery RAM

| Name | Description |
|------|-------------|
| READBRAM | Read Battery RAM |
| WRITEBRAM | Write Battery RAM |
| SETUPBR | Setup Battery RAM parameters |
| SAVECP | Save Control Panel settings |
| LOADCP | Load Control Panel settings |

## Miscellaneous Functions (MISC.MON.aii)

### Video Firmware

| Name | Description |
|------|-------------|
| BOUT | 80-column output |
| B_HOME | 80-column HOME |
| B_KEYIN | 80-column key input |
| B_RESETX | 40/80-column reset |
| SCROLLUP | 80-column scroll |
| X_GS | 80-column clear line |
| X_VT | 80-column clear EOP |

### Step/Trace

| Name | Description |
|------|-------------|
| TRACEFF | Trace one instruction |
| STEPFF | Step one instruction |
| RESUMEFF | Resume execution |

### Register Display

| Name | Description |
|------|-------------|
| REGDSP2 | Display 65816 registers |
| DECDISASM | Disassemble break point |
| REGSETFF | Setup registers for monitor |

### Utility Calls

| Name | Description |
|------|-------------|
| UTILITYFF | Tool Locator utility call |
| MAKEMXE0 | Set m/x/e to 0 |
| ENMONDSKACC | Enable monitor desk accessory |

### Math Functions

| Name | Description |
|------|-------------|
| MATH | 32-bit math operations |

### Text/Video

| Name | Description |
|------|-------------|
| TEXT2COPYFF | Copy text page 2 |
| SETTEXT2REG | Set text page 2 shadow |
| APPLEIIGSMSG | Display Apple IIgs message |
| SPLASH | Display splash screen |
| SETPAG1 | Set text page 1 |
| TEXTPAGE1 | Enable text page 1 |
| ENTER80 | Enter 80-column mode |

### Misc Helpers

| Name | Description |
|------|-------------|
| NEWBELL1 | Bell for 40/80 columns |
| NEWBELL2 | Speaker bell |
| DECCHFF | Decrement all CH's |
| WDTCHFF | Width-1 for all CH's |
| RAMVCTRS | Setup RAM vectors |
| NODISK2 | No bootable disk message |