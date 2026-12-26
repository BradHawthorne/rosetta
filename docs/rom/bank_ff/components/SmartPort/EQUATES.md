# SmartPort Driver Equates

| Property | Value |
|----------|-------|
| Component | SmartPort Driver Equates |
| Source Files | `GSFirmware/SmartPort/equates.aii` |
| Address Range | $FF5600 - $FF63FF |
| Size | 3,584 bytes |


Source: `GSFirmware/SmartPort/equates.aii`
Verified against System 6.0.1 source code.

## Direct Page Layout ($40-$62)

The SmartPort driver uses direct page $40-$62 as its workspace. This area is saved/restored on entry/exit.

```
SMART_ZPAGE  EQU $40          ; Start of SmartPort zero page workspace

$40  CHECKSUM     DS.B 1      ; Packet checksum accumulator
$41  TOPBITS      DS.B 1      ; MSB collection for 7-in-8 encoding
$42  EXTBUFF      DS.B 3      ; Extended buffer address (3 bytes)
$45  CMDCODE      DS.B 1      ; ProDOS/SmartPort command code
$46  CMDPCOUNT    EQU *       ; Parameter count
$46  CMDUNIT      DS.B 1      ; Unit number
$47  CMDBUFFER    EQU *       ; Buffer address low
$47  CMDBUFFERL   DS.B 1
$47  EXTBLOCK     EQU *       ; Extended block address
$47  CMDSCODE     EQU *       ; Status/Control code
$48  CMDBUFFERH   DS.B 1      ; Buffer address high
$49  CMDBLOCK     EQU *       ; Block address
$49  CMDBLOCKL    DS.B 1      ; Block address low
$4A  CMDBLOCKH    DS.B 1      ; Block address high
$4B  CMDBLOCKS    DS.B 1      ; Block address bank
$4C  CMDSPARE1    DS.B 1      ; Spare byte 1
$4D  CMDSPARE2    DS.B 1      ; Spare byte 2

; Receive buffer overlay (shares space with above)
$4E  RCVBUF       EQU *       ; Receive buffer start
$4E  GRP7CTR      DS.B 1      ; Groups of 7 counter
$4F  ODDBYTES     DS.B 1      ; Odd bytes count (bytecount MOD 7)
$4E  STATBYTE     EQU *       ; Status byte from device
$4E  BYTECOUNT    EQU *       ; Byte count
$4E  BYTECOUNTL   EQU *
$4E  NEXT         EQU *       ; "Next" byte pipeline
$4E  NEXT1        DS.B 1
$4F  AUXTYPE      EQU *
$4F  BYTECOUNTH   EQU *
$50  NEXT2        DS.B 1
$51  RPACKETTYPE  EQU *       ; Received packet type
$51  NEXT3        DS.B 1
$52  DEVICEID     EQU *       ; Device ID from packet
$52  NEXT4        DS.B 1
$53  HOSTID       EQU *       ; Host ID from packet
$53  NEXT5        DS.B 1
$54  POINTER      EQU *
$54  NEXT6        DS.B 1
$55  NEXT7        DS.B 1
$56  BUFFER       DS.W 1      ; Buffer pointer (2 bytes)
$58               DS.W 1      ; Buffer bank (2 bytes)
$5A  AUXPTR       EQU *       ; Auxiliary pointer for checksumming
$5A  BUFFER2      DS.W 1      ; Secondary buffer pointer
$5C               DS.W 1
$5E  TEMP         EQU *
$5E  TBODD        DS.B 1      ; Topbits for odd bytes
$5F  UNIT         DS.B 1      ; Current target unit number
$60  WPACKETTYPE  DS.B 1      ; Write packet type

; Parameter list lengths
PLENGTH   EQU RCVBUF-CMDCODE  ; Max parameter list length
EPLENGTH  EQU PLENGTH+3       ; Max extended parameter list length

; Space reserved through $62 for RAM/ROM disk drivers
ZPSIZE    EQU $63-SMART_ZPAGE ; Zero page size to save/restore
```

## Screenhole Storage ($E10FB0-$E10FCF)

SmartPort uses Bank $E1 screenhole storage for persistent state across calls.

```
EQUSECT $E10FB0

$E10FB0  PROFLAG      DS.B 1   ; ProDOS/SmartPort mode flags
                               ;   Bit 7: 1=ProDOS, 0=SmartPort
                               ;   Bit 6: 1=Boot entry
$E10FB1  RETRY        DS.B 1   ; Retry counter
$E10FB2  SHTEMP1      DS.B 1   ; Temporary storage 1
$E10FB3  RETRY2       DS.B 1   ; Secondary retry counter
$E10FB4  SHTEMPX      DS.B 1   ; X register save
$E10FB5  SHTEMPY      DS.B 1   ; Y register save
$E10FB6  POWER1       DS.B 1   ; Power-up byte 1 (=$A5 when initialized)
$E10FB7  POWER2       DS.B 1   ; Power-up byte 2 (=~$A5 when initialized)
$E10FB8  NUMDEVICES   DS.B 1   ; Number of SmartPort devices
$E10FB9  SVBCL        DS.B 1   ; Saved byte count low
$E10FBA  SVBCH        DS.B 1   ; Saved byte count high
$E10FBB  ASSIGNFLG    DS.B 1   ; AssignID mode flag
$E10FBC  RAMUNIT      DS.B 1   ; RAM Disk unit number
$E10FBD  ROMUNIT      DS.B 1   ; ROM Disk unit number
$E10FBE  DUMBUNIT     DS.B 1   ; AppleDisk 3.5 starting unit
$E10FBF  SMARTUNIT    DS.B 1   ; SmartPort bus starting unit
$E10FC0  REMAP        DS.L 1   ; Unit remapping table (4 bytes)
$E10FC4  SAVROMSEL    DS.B 1   ; Saved slot ROM select register
$E10FC5  SAVSLTARB    DS.W 1   ; Saved slot arbiter config word
$E10FC7  INTENBL      DS.B 1   ; Interrupt enable state on entry
$E10FC8  BRAMFLAG     DS.B 1   ; Last battery RAM boot device value
$E10FC9  CMDRETRY     DS.B 1   ; Command retry counter
$E10FCA  CYASAVE      DS.B 1   ; Saved CYA register state
$E10FCB  ACCESSFLG    DS.W 1   ; Access flags
```

## Other Bank $E1 Storage

```
$E114E2  SYSSAVRAM    DS.B $30  ; System zero page save area
$E11512  FWSAVRAM     DS.B $30  ; Firmware zero page save area
$E11542  ENVSAV       DS.B 8    ; Environment save area
$E102C0  BRAMBUFFER   DS.B 256  ; Battery RAM buffer
```

## IWM (Integrated Woz Machine) Registers

Base address: $C080 + (slot * 16)

```
IWM        EQU $C080       ; IWM base address (slot 6 = $C0E0)

; Phase control (stepper motor)
REQCLR     EQU IWM+0       ; Clear REQ line (CA0)
REQSET     EQU IWM+1       ; Set REQ line
CA1CLR     EQU IWM+2       ; Clear CA1
CA1SET     EQU IWM+3       ; Set CA1
CA2CLR     EQU IWM+4       ; Clear CA2
CA2SET     EQU IWM+5       ; Set CA2
LSTRBCLR   EQU IWM+6       ; Clear LSTRB
LSTRBSET   EQU IWM+7       ; Set LSTRB

; Motor and enable
MONCLR     EQU IWM+8       ; Motor off
MONSET     EQU IWM+9       ; Motor on
ENABLE1    EQU IWM+10      ; Enable drive 1 / disable Unified
ENABLE2    EQU IWM+11      ; Enable drive 2

; Data latch
L6CLR      EQU IWM+12      ; Read data / clear Q6
L6SET      EQU IWM+13      ; Write data / set Q6
L7CLR      EQU IWM+14      ; Read handshake / clear Q7
L7SET      EQU IWM+15      ; Write handshake / set Q7

; Fast access (for bank $E1)
IWML6CLR   EQU $E1C0EC     ; IWM L6CLR for slot 6 in bank $E1
```

## System Registers

```
MSLOT      EQU $07F8       ; Current slot * 16 + $C0
CYAREG     EQU $C036       ; CYA (speed/motor detect) register
                           ;   Bit 7: System speed (1=fast)
                           ;   Bit 6: Reserved (0)
                           ;   Bit 5: Reserved (0)
                           ;   Bit 4: Shadow all RAM
                           ;   Bit 3: Slot 7 motor detect
                           ;   Bit 2: Slot 6 motor detect
                           ;   Bit 1: Slot 5 motor detect
                           ;   Bit 0: Slot 4 motor detect

SLTROMSEL  EQU $C02D       ; Slot ROM select register
                           ;   Bit 7: 0=Slot 7 internal ROM
                           ;   Bit 6: 0=Slot 6 internal ROM
                           ;   Bit 5: 0=Slot 5 internal ROM
                           ;   Bit 4: 0=Slot 4 internal ROM
                           ;   Bit 3: 0=Slot 3 internal ROM
                           ;   Bit 2: 0=Slot 2 internal ROM
                           ;   Bit 1: 0=Slot 1 internal ROM
                           ;   Bit 0: Reserved

STATEREG   EQU $C068       ; State register
                           ;   Bit 7: ALTZP
                           ;   Bit 6: PAGE2
                           ;   Bit 5: RAMRD
                           ;   Bit 4: RAMWRT
                           ;   Bit 3: RDROM
                           ;   Bit 2: BANK2
                           ;   Bit 1: ROMBANK
                           ;   Bit 0: INTCXROM

SHADOW     EQU $C035       ; Shadow register
DISKREG    EQU $C031       ; Disk register
```

## Packet Protocol Constants

```
; Packet markers
PACKETBEG  EQU $C3         ; Beginning of packet mark
PACKETEND  EQU $C8         ; End of packet mark
CMDMARK    EQU $80         ; Command packet identifier
STATMARK   EQU $81         ; Status packet identifier
DATAMARK   EQU $82         ; Data packet identifier

; Packet structure
CMDLENGTH  EQU 9           ; Command packet length (bytes)

; Timeouts
BSYTO1     EQU 50          ; 0.55ms timeout on /BSY before send
BSYTO2     EQU 10          ; 0.12ms timeout on /BSY after send
STATMTO    EQU 30          ; 30 byte status mark timeout

; Retry counts
RC1        EQU 1000        ; Command packet retry count (~1 second)
RC2        EQU 5           ; Data packet retry count
```

## SmartPort Command Codes

```
; Standard commands (0-5)
STATUSCMD   EQU $00        ; Get device status
READCMD     EQU $01        ; Read block(s)
WRITECMD    EQU $02        ; Write block(s)
FORMATCMD   EQU $03        ; Format device
CONTROLCMD  EQU $04        ; Control call
INITCMD     EQU $05        ; Initialize device

; Extended commands (6-9, Apple IIGS additions)
; OPENCMD   EQU $06        ; Open (character devices)
; CLOSECMD  EQU $07        ; Close (character devices)
; CHARREAD  EQU $08        ; Character read
; CHARWRITE EQU $09        ; Character write

; Additional commands (A-D)
ADDNLCMDS  EQU $0A         ; Additional commands start
SETFMTCMD  EQU $0A         ; Set format options
GETFMTCMD  EQU $0B         ; Get format options
RAWRDCMD   EQU $0C         ; Raw read
TNRFLAGCMD EQU $0D         ; TNR flag command

SPCMDCNT   EQU 13          ; Total SmartPort commands

; Status subcodes
SCDEVICESTAT EQU 0         ; Get device-specific status
SCGETDCB     EQU 1         ; Get device control block
SCRETNLSTAT  EQU 2         ; Return newline status
SCGETDEVINFO EQU 3         ; Get device info block
```

## Error Codes

```
; Communication errors (Error0)
NOANSWER   EQU $01         ; No answer from device
NOMARK     EQU $02         ; No packet mark found
WASRESET   EQU $04         ; Device was reset
BYTECMP    EQU $08         ; Byte compare error
CSUMERR    EQU $10         ; Checksum error
NOPACKEND  EQU $20         ; No packet end mark
BUSHOG     EQU $40         ; Bus hog error

; SmartPort errors
BADCMD     EQU $01         ; Bad command
BADPCNT    EQU $04         ; Bad parameter count
BUSERR     EQU $06         ; Bus error
BADUNIT    EQU $11         ; Bad unit number
NOINT      EQU $1F         ; No interrupt support
BADCTL     EQU $21         ; Bad control code
BADCTLPARM EQU $22         ; Bad control parameter
IOERROR    EQU $27         ; I/O error
NODRIVE    EQU $28         ; No drive connected
WRITEPROT  EQU $2B         ; Write protected
BADBLOCK   EQU $2D         ; Bad block
OFFLINE    EQU $2F         ; Device offline

; Soft error bit
SOFT       EQU %01000000   ; Soft error flag (bit 6)
LASTONE    EQU SOFT+NODRIVE
SOFTERROR  EQU SOFT+IOERROR
```

## Reset Types

```
PWRUPRESET EQU $00         ; Power-up reset (first time)
COLDRESET  EQU $40         ; CTRL-OpenApple-Reset or INIT cmd
COMMRESET  EQU $80         ; Communication reset (CBus only)

PBBVALUE   EQU $A5         ; Power-up Byte Base value
```

## ProDOS Interface

```
PDIDBYTE   EQU $BF         ; ProDOS attributes byte location
PCID2      EQU $C0         ; Extended & additional SmartPort commands
THEOFF     EQU $60         ; Slot offset (slot * 16)
```

## Driver Entry Points

```
SPDRIVER   EQU $FF5600     ; SmartPort driver in ROM
APPLEDISK  EQU $FF3400     ; AppleDisk 3.5 driver
ROMDRIVER  EQU $F00007     ; Expansion ROM driver linkage
```

## System Vectors

```
INCRBUSLY  EQU $E10064     ; Increment busy flag vector
DECRBUSLY  EQU $E10068     ; Decrement busy flag and dispatch
SLOT_ARBITER EQU $E10208   ; Slot arbiter call vector
RDFMTFLAG  EQU $E1164A     ; RAM Disk format flag
FORMSELECT EQU $00BF00     ; RAM Disk format select flag
```

## Other Constants

```
; Boot sources
BOOTDISK   EQU $04         ; Boot from disk
BOOTRAM    EQU $01         ; Boot from RAM Disk
BOOTROM    EQU $00         ; Boot from ROM Disk

; IWM mode
IWMMODE    EQU $07         ; No timer, async, latch

; Video/system
BOOTSCRN   EQU $7DB        ; Boot screen flag
PRINTMSG   EQU $C080       ; Message display from bank $FF
STACK      EQU $0100       ; Stack base
CLEARIOROMS EQU $CFFF      ; Clear I/O ROM space
```

## Monitor/BASIC Entry Points

```
VTAB       EQU $FC22       ; VTAB routine
VTABZ      EQU $FC24       ; VTAB with A=row
COUT       EQU $FDED       ; Character output
SETVID     EQU $FE93       ; Set video hooks
SETKBD     EQU $FE89       ; Set keyboard hooks
AUTOSCAN   EQU $FABA       ; Auto slot scan
HOME       EQU $FC58       ; Home cursor & clear screen
TEXT       EQU $FB39       ; Set text mode
BASIC      EQU $E000       ; BASIC entry point
WAIT       EQU $FCA8       ; Wait routine
```

## Bank Addresses

```
BANK00     EQU $000000     ; Bank 0
BANK1      EQU $010000     ; Bank 1
BANKE1     EQU $E10000     ; Bank $E1
BANKFF     EQU $FF0000     ; Bank $FF
```

## Zero Page Locations (System)

```
LOC0       EQU $00         ; Boot parameters
LOC1       EQU $01         ; Boot parameters
CV         EQU $25         ; Cursor vertical position
CH         EQU $24         ; Cursor horizontal position
SLOTZ      EQU $2B         ; Slot * 16
BOOTTMP    EQU $3C         ; Boot temporary
BOOTDEV    EQU $04         ; Boot device

; Disk II specific
DNIBBLE    EQU $356        ; Denibblize table
NBUF1      EQU $300        ; Nibble buffer 1

; Slot 6 interrupt
S6INTFLAG  EQU $07FE       ; Slot 6 interrupt flag
```

## Parameter Count Table Encoding

The PARMCTAB table encodes parameter counts and data direction:

```
; Bit 7: 1=Data send required, 0=No data send
; Bits 0-6: Parameter count

PARMCTAB:
  DC.B %00000011   ; Status:  3 parms, no data send
  DC.B %00000011   ; Read:    3 parms, no data send
  DC.B %10000011   ; Write:   3 parms, data send
  DC.B %00000001   ; Format:  1 parm,  no data send
  DC.B %10000011   ; Control: 3 parms, data send
  DC.B %00000001   ; Init:    1 parm,  no data send
  DC.B %00000001   ; Open:    1 parm,  no data send
  DC.B %00000001   ; Close:   1 parm,  no data send
  DC.B %00000100   ; CharRead: 4 parms, no data send
  DC.B %10000100   ; CharWrite: 4 parms, data send
  DC.B %10000011   ; SetFmtOpts: 3 parms, data send
  DC.B %00000011   ; GetFmtOpts: 3 parms, no data send
  DC.B %10000100   ; RawRead: 4 parms, data send
```