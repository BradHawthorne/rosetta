;-----------------------------------------------------------
; serial.macros.asm - Serial Communications Controller
; Part of the Rosetta Standard Library
;
; Provides direct access to the Zilog 8530 SCC:
; - Port initialization and configuration
; - Baud rate setting
; - Read/write operations
; - Modem control signals
;-----------------------------------------------------------

;-----------------------------------------------------------
; SCC REGISTER ADDRESSES
;
; The Apple IIgs has two serial ports controlled by the
; Zilog 8530 SCC (Serial Communications Controller):
; - Port A: Modem port (printer on earlier models)
; - Port B: Printer port
;-----------------------------------------------------------

; SCC base addresses (from official Apple sys.equs.asm)
; Note: Registers are interleaved by type, not grouped by channel
SCC_CTRL_B      equ $C038       ; Channel B control (SCCBREG)
SCC_CTRL_A      equ $C039       ; Channel A control (SCCAREG)
SCC_DATA_B      equ $C03A       ; Channel B data (SCCBDATA)
SCC_DATA_A      equ $C03B       ; Channel A data (SCCADATA)

; SCC Read Registers
SCC_RR0         equ 0           ; Transmit/Receive buffer status
SCC_RR1         equ 1           ; Special receive condition status
SCC_RR2         equ 2           ; Interrupt vector (Ch B only)
SCC_RR3         equ 3           ; Interrupt pending (Ch A only)
SCC_RR8         equ 8           ; Receive data
SCC_RR10        equ 10          ; Misc status
SCC_RR12        equ 12          ; Baud rate low byte
SCC_RR13        equ 13          ; Baud rate high byte
SCC_RR15        equ 15          ; External/status interrupt

; SCC Write Registers
SCC_WR0         equ 0           ; Command register
SCC_WR1         equ 1           ; Transmit/Receive interrupt enable
SCC_WR2         equ 2           ; Interrupt vector (Ch B only)
SCC_WR3         equ 3           ; Receive parameters
SCC_WR4         equ 4           ; Transmit/Receive misc parameters
SCC_WR5         equ 5           ; Transmit parameters
SCC_WR6         equ 6           ; Sync characters / SDLC address
SCC_WR7         equ 7           ; Sync character / SDLC flag
SCC_WR8         equ 8           ; Transmit buffer
SCC_WR9         equ 9           ; Master interrupt control
SCC_WR10        equ 10          ; Misc transmit/receive control
SCC_WR11        equ 11          ; Clock mode control
SCC_WR12        equ 12          ; Baud rate low byte
SCC_WR13        equ 13          ; Baud rate high byte
SCC_WR14        equ 14          ; Misc control
SCC_WR15        equ 15          ; External/status interrupt control

; RR0 bit definitions
RR0_RX_AVAIL    equ $01         ; Receive character available
RR0_ZERO_COUNT  equ $02         ; Zero count
RR0_TX_EMPTY    equ $04         ; Transmit buffer empty
RR0_DCD         equ $08         ; Data carrier detect
RR0_SYNC        equ $10         ; Sync/Hunt
RR0_CTS         equ $20         ; Clear to send
RR0_TX_UNDER    equ $40         ; Transmit underrun
RR0_BREAK       equ $80         ; Break/Abort

; WR3 bit definitions
WR3_RX_ENABLE   equ $01         ; Receiver enable
WR3_AUTO_ENABLE equ $20         ; Auto enables
WR3_RX_5BIT     equ $00         ; 5 bits/char
WR3_RX_7BIT     equ $40         ; 7 bits/char
WR3_RX_6BIT     equ $80         ; 6 bits/char
WR3_RX_8BIT     equ $C0         ; 8 bits/char

; WR4 bit definitions
WR4_PARITY_EN   equ $01         ; Parity enable
WR4_PARITY_EVEN equ $02         ; Even parity (else odd)
WR4_STOP_1      equ $04         ; 1 stop bit
WR4_STOP_1_5    equ $08         ; 1.5 stop bits
WR4_STOP_2      equ $0C         ; 2 stop bits
WR4_CLK_X1      equ $00         ; Clock x1
WR4_CLK_X16     equ $40         ; Clock x16
WR4_CLK_X32     equ $80         ; Clock x32
WR4_CLK_X64     equ $C0         ; Clock x64

; WR5 bit definitions
WR5_RTS         equ $02         ; RTS output
WR5_TX_ENABLE   equ $08         ; Transmitter enable
WR5_SEND_BREAK  equ $10         ; Send break
WR5_TX_5BIT     equ $00         ; 5 bits/char
WR5_TX_7BIT     equ $20         ; 7 bits/char
WR5_TX_6BIT     equ $40         ; 6 bits/char
WR5_TX_8BIT     equ $60         ; 8 bits/char
WR5_DTR         equ $80         ; DTR output

;-----------------------------------------------------------
; Baud rate divisor values (for 3.6864 MHz clock, x16)
;-----------------------------------------------------------

BAUD_300        equ 766         ; 300 baud
BAUD_600        equ 382         ; 600 baud
BAUD_1200       equ 190         ; 1200 baud
BAUD_2400       equ 94          ; 2400 baud
BAUD_4800       equ 46          ; 4800 baud
BAUD_9600       equ 22          ; 9600 baud
BAUD_19200      equ 10          ; 19200 baud
BAUD_38400      equ 4           ; 38400 baud
BAUD_57600      equ 2           ; 57600 baud

;-----------------------------------------------------------
; SERIAL PORT STRUCTURE
;
;   +0: Control register address (word)
;   +2: Data register address (word)
;   +4: Flags (word)
;   +6: Baud divisor (word)
;-----------------------------------------------------------

SERIAL_CTRL     equ 0
SERIAL_DATA     equ 2
SERIAL_FLAGS    equ 4
SERIAL_BAUD     equ 6
SERIAL_SIZE     equ 8

SERIALF_OPEN    equ $0001       ; Port is open
SERIALF_PORTA   equ $0002       ; Is port A (modem)

;-----------------------------------------------------------
; _SerialPortA - Get Port A (modem) addresses
;
; INPUT:
;   &port = port structure to initialize
;-----------------------------------------------------------
        MACRO
&lab    _SerialPortA &port
&lab    lda #SCC_CTRL_A
        sta &port+SERIAL_CTRL
        lda #SCC_DATA_A
        sta &port+SERIAL_DATA
        lda #SERIALF_PORTA
        sta &port+SERIAL_FLAGS
        MEND

;-----------------------------------------------------------
; _SerialPortB - Get Port B (printer) addresses
;
; INPUT:
;   &port = port structure to initialize
;-----------------------------------------------------------
        MACRO
&lab    _SerialPortB &port
&lab    lda #SCC_CTRL_B
        sta &port+SERIAL_CTRL
        lda #SCC_DATA_B
        sta &port+SERIAL_DATA
        stz &port+SERIAL_FLAGS
        MEND

;-----------------------------------------------------------
; _SerialInit - Initialize serial port
;
; INPUT:
;   &port = port structure (pre-initialized with PortA/PortB)
;   &baud = baud rate divisor (use BAUD_* constants)
;
; Initializes port for 8N1 (8 data bits, no parity, 1 stop)
;
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _SerialInit &port,&baud
&lab    sep #$20
        longa off
        ldx &port+SERIAL_CTRL
        ; Reset channel
        lda #$09                ; WR9 pointer
        sta 0,x
        lda #$C0                ; Hardware reset
        sta 0,x
        ; Wait for reset
        nop
        nop
        nop
        ; WR4: x16 clock, 1 stop bit, no parity
        lda #$04                ; WR4 pointer
        sta 0,x
        lda #WR4_CLK_X16+WR4_STOP_1
        sta 0,x
        ; WR3: Rx 8 bits, enable
        lda #$03                ; WR3 pointer
        sta 0,x
        lda #WR3_RX_8BIT+WR3_RX_ENABLE
        sta 0,x
        ; WR5: Tx 8 bits, enable, DTR, RTS
        lda #$05                ; WR5 pointer
        sta 0,x
        lda #WR5_TX_8BIT+WR5_TX_ENABLE+WR5_DTR+WR5_RTS
        sta 0,x
        ; WR11: Clock mode - BRG out on TRxC, BRG for Tx/Rx
        lda #$0B                ; WR11 pointer
        sta 0,x
        lda #$56                ; TRxC = BRG, Tx/Rx = BRG
        sta 0,x
        ; WR12/13: Baud rate divisor
        lda #$0C                ; WR12 pointer
        sta 0,x
        lda #<&baud
        sta 0,x
        lda #$0D                ; WR13 pointer
        sta 0,x
        lda #>&baud
        sta 0,x
        ; WR14: Enable baud rate generator
        lda #$0E                ; WR14 pointer
        sta 0,x
        lda #$03                ; BRG enable, BRG source = PCLK
        sta 0,x
        rep #$20
        longa on
        ; Store baud and mark open
        lda #&baud
        sta &port+SERIAL_BAUD
        lda &port+SERIAL_FLAGS
        ora #SERIALF_OPEN
        sta &port+SERIAL_FLAGS
        MEND

;-----------------------------------------------------------
; _SerialReset - Reset serial channel
;
; INPUT:
;   &port = port structure
;
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _SerialReset &port
&lab    sep #$20
        longa off
        ldx &port+SERIAL_CTRL
        lda #$09                ; WR9 pointer
        sta 0,x
        lda #$40                ; Channel reset
        sta 0,x
        rep #$20
        longa on
        lda &port+SERIAL_FLAGS
        and #$FFFF-SERIALF_OPEN
        sta &port+SERIAL_FLAGS
        MEND

;-----------------------------------------------------------
; _SerialSetBaud - Set baud rate
;
; INPUT:
;   &port = port structure
;   &baud = baud rate divisor
;
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _SerialSetBaud &port,&baud
&lab    sep #$20
        longa off
        ldx &port+SERIAL_CTRL
        ; Disable BRG first
        lda #$0E
        sta 0,x
        lda #$00
        sta 0,x
        ; Set new divisor
        lda #$0C                ; WR12
        sta 0,x
        lda #<&baud
        sta 0,x
        lda #$0D                ; WR13
        sta 0,x
        lda #>&baud
        sta 0,x
        ; Re-enable BRG
        lda #$0E
        sta 0,x
        lda #$03
        sta 0,x
        rep #$20
        longa on
        lda #&baud
        sta &port+SERIAL_BAUD
        MEND

;-----------------------------------------------------------
; _SerialAvailable - Check if data available
;
; INPUT:
;   &port = port structure
;
; OUTPUT:
;   C = set if data available
;
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _SerialAvailable &port
&lab    sep #$20
        longa off
        ldx &port+SERIAL_CTRL
        lda 0,x                 ; RR0
        rep #$20
        longa on
        and #RR0_RX_AVAIL
        beq @sa_no
        sec
        bra @sa_done
@sa_no  clc
@sa_done
        MEND

;-----------------------------------------------------------
; _SerialRead - Read byte from serial port
;
; INPUT:
;   &port = port structure
;
; OUTPUT:
;   A = received byte (low byte)
;   C = set if data was available
;
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _SerialRead &port
&lab    sep #$20
        longa off
        ldx &port+SERIAL_CTRL
        lda 0,x                 ; RR0
        and #RR0_RX_AVAIL
        beq @sr_empty
        ; Data available
        ldx &port+SERIAL_DATA
        lda 0,x                 ; Read data
        rep #$20
        longa on
        and #$00FF
        sec
        bra @sr_done
@sr_empty
        rep #$20
        longa on
        lda #0
        clc
@sr_done
        MEND

;-----------------------------------------------------------
; _SerialReadWait - Read byte, waiting if necessary
;
; INPUT:
;   &port = port structure
;
; OUTPUT:
;   A = received byte
;
; Blocks until data is available.
;
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _SerialReadWait &port
&lab    sep #$20
        longa off
        ldx &port+SERIAL_CTRL
@srw_wait
        lda 0,x                 ; RR0
        and #RR0_RX_AVAIL
        beq @srw_wait
        ldx &port+SERIAL_DATA
        lda 0,x
        rep #$20
        longa on
        and #$00FF
        MEND

;-----------------------------------------------------------
; _SerialWrite - Write byte to serial port
;
; INPUT:
;   &port = port structure
;   A = byte to send (low byte)
;
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _SerialWrite &port
&lab    sta @sw_data
        sep #$20
        longa off
        ldx &port+SERIAL_CTRL
        ; Wait for transmit buffer empty
@sw_wait
        lda 0,x                 ; RR0
        and #RR0_TX_EMPTY
        beq @sw_wait
        ; Send data
        ldx &port+SERIAL_DATA
        lda @sw_data
        sta 0,x
        rep #$20
        longa on
        bra @sw_exit
@sw_data ds 2
@sw_exit
        MEND

;-----------------------------------------------------------
; _SerialWriteStr - Write null-terminated string
;
; INPUT:
;   &port = port structure
;   &str = string to send
;
; CLOBBERS: A, X, Y
;-----------------------------------------------------------
        MACRO
&lab    _SerialWriteStr &port,&str
&lab    ldy #0
@sws_loop
        lda &str,y
        and #$00FF
        beq @sws_done
        _SerialWrite &port
        iny
        bra @sws_loop
@sws_done
        MEND

;-----------------------------------------------------------
; _SerialFlush - Flush receive buffer
;
; INPUT:
;   &port = port structure
;
; Reads and discards all pending data.
;
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _SerialFlush &port
&lab    sep #$20
        longa off
        ldx &port+SERIAL_CTRL
@sf_loop
        lda 0,x                 ; RR0
        and #RR0_RX_AVAIL
        beq @sf_done
        ; Discard data
        ldx &port+SERIAL_DATA
        lda 0,x
        ldx &port+SERIAL_CTRL
        bra @sf_loop
@sf_done
        rep #$20
        longa on
        MEND

;-----------------------------------------------------------
; MODEM CONTROL SIGNALS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _SerialSetDTR - Set DTR line high
;
; INPUT:
;   &port = port structure
;
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _SerialSetDTR &port
&lab    sep #$20
        longa off
        ldx &port+SERIAL_CTRL
        lda #$05                ; WR5 pointer
        sta 0,x
        lda #WR5_TX_8BIT+WR5_TX_ENABLE+WR5_DTR+WR5_RTS
        sta 0,x
        rep #$20
        longa on
        MEND

;-----------------------------------------------------------
; _SerialClearDTR - Set DTR line low
;
; INPUT:
;   &port = port structure
;
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _SerialClearDTR &port
&lab    sep #$20
        longa off
        ldx &port+SERIAL_CTRL
        lda #$05                ; WR5 pointer
        sta 0,x
        lda #WR5_TX_8BIT+WR5_TX_ENABLE+WR5_RTS ; No DTR
        sta 0,x
        rep #$20
        longa on
        MEND

;-----------------------------------------------------------
; _SerialSetRTS - Set RTS line high
;
; INPUT:
;   &port = port structure
;
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _SerialSetRTS &port
&lab    sep #$20
        longa off
        ldx &port+SERIAL_CTRL
        lda #$05
        sta 0,x
        lda #WR5_TX_8BIT+WR5_TX_ENABLE+WR5_DTR+WR5_RTS
        sta 0,x
        rep #$20
        longa on
        MEND

;-----------------------------------------------------------
; _SerialClearRTS - Set RTS line low
;
; INPUT:
;   &port = port structure
;
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _SerialClearRTS &port
&lab    sep #$20
        longa off
        ldx &port+SERIAL_CTRL
        lda #$05
        sta 0,x
        lda #WR5_TX_8BIT+WR5_TX_ENABLE+WR5_DTR  ; No RTS
        sta 0,x
        rep #$20
        longa on
        MEND

;-----------------------------------------------------------
; _SerialGetCTS - Get CTS status
;
; INPUT:
;   &port = port structure
;
; OUTPUT:
;   C = set if CTS is active (high)
;
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _SerialGetCTS &port
&lab    sep #$20
        longa off
        ldx &port+SERIAL_CTRL
        lda 0,x                 ; RR0
        rep #$20
        longa on
        and #RR0_CTS
        beq @gcts_no
        sec
        bra @gcts_done
@gcts_no
        clc
@gcts_done
        MEND

;-----------------------------------------------------------
; _SerialGetDCD - Get DCD (carrier detect) status
;
; INPUT:
;   &port = port structure
;
; OUTPUT:
;   C = set if DCD is active
;
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _SerialGetDCD &port
&lab    sep #$20
        longa off
        ldx &port+SERIAL_CTRL
        lda 0,x                 ; RR0
        rep #$20
        longa on
        and #RR0_DCD
        beq @gdcd_no
        sec
        bra @gdcd_done
@gdcd_no
        clc
@gdcd_done
        MEND

;-----------------------------------------------------------
; _SerialSendBreak - Send break signal
;
; INPUT:
;   &port = port structure
;
; Sends break for approximately 200ms.
;
; CLOBBERS: A, X, Y
;-----------------------------------------------------------
        MACRO
&lab    _SerialSendBreak &port
&lab    sep #$20
        longa off
        ldx &port+SERIAL_CTRL
        ; Enable break
        lda #$05
        sta 0,x
        lda #WR5_TX_8BIT+WR5_TX_ENABLE+WR5_DTR+WR5_RTS+WR5_SEND_BREAK
        sta 0,x
        rep #$20
        longa on
        ; Delay ~200ms
        ldy #200
@sb_delay
        ldx #0
@sb_inner
        dex
        bne @sb_inner
        dey
        bne @sb_delay
        ; Disable break
        sep #$20
        longa off
        ldx &port+SERIAL_CTRL
        lda #$05
        sta 0,x
        lda #WR5_TX_8BIT+WR5_TX_ENABLE+WR5_DTR+WR5_RTS
        sta 0,x
        rep #$20
        longa on
        MEND


