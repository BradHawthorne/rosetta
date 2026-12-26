;-----------------------------------------------------------
; inputbuffer.macros.asm - Input Buffer System
; Part of the Rosetta Standard Library
;
; Provides buffered input handling:
; - Command sequence detection
; - Input history
; - Pre-buffering (input windows)
; - Fighting game style combos
;-----------------------------------------------------------

;-----------------------------------------------------------
; INPUT ENTRY STRUCTURE
;
;   +0: Input value (word, button mask)
;   +2: Time (word, frame when pressed)
;-----------------------------------------------------------

IBENT_INPUT     equ 0
IBENT_TIME      equ 2
IBENT_SIZE      equ 4

;-----------------------------------------------------------
; COMMAND PATTERN STRUCTURE
;
;   +0: Input sequence (long pointer)
;   +2: Sequence length (word)
;   +4: Time window (word, max frames between inputs)
;   +6: Command ID (word)
;-----------------------------------------------------------

IBCMD_SEQ       equ 0
IBCMD_LEN       equ 4
IBCMD_WINDOW    equ 6
IBCMD_ID        equ 8
IBCMD_SIZE      equ 10

;-----------------------------------------------------------
; INPUT BUFFER STRUCTURE
;
;   +0: Buffer pointer (long)
;   +4: Buffer size (word)
;   +6: Head (word)
;   +8: Frame counter (word)
;  +10: Commands pointer (long)
;  +14: Command count (word)
;  +16: Pre-buffer time (word, frames to buffer ahead)
;  +18: Last input (word)
;  +20: Pending command (word, $FFFF=none)
;  +22: Pending time (word, frames until consumed)
;  +24: Flags (word)
;-----------------------------------------------------------

IBUF_BUFFER     equ 0
IBUF_SIZE       equ 4
IBUF_HEAD       equ 6
IBUF_FRAME      equ 8
IBUF_COMMANDS   equ 10
IBUF_CMDCOUNT   equ 14
IBUF_PREBUF     equ 16
IBUF_LASTINPUT  equ 18
IBUF_PENDING    equ 20
IBUF_PENDTIME   equ 22
IBUF_FLAGS      equ 24
IBUF_MGRSIZE    equ 26

; Buffer flags
IBUFF_ACTIVE    equ $0001
IBUFF_HASPEND   equ $0002       ; Has pending command

;-----------------------------------------------------------
; _InputBufferInit - Initialize input buffer
;
; INPUT:
;   &buf = buffer structure
;   &entries = entry array
;   &size = buffer size
;   &prebuf = pre-buffer frames
;-----------------------------------------------------------
        MACRO
&lab    _InputBufferInit &buf,&entries,&size,&prebuf
&lab    lda #<&entries
        sta &buf+IBUF_BUFFER
        lda #>&entries
        sta &buf+IBUF_BUFFER+2
        lda #&size
        sta &buf+IBUF_SIZE
        stz &buf+IBUF_HEAD
        stz &buf+IBUF_FRAME
        stz &buf+IBUF_COMMANDS
        stz &buf+IBUF_COMMANDS+2
        stz &buf+IBUF_CMDCOUNT
        lda #&prebuf
        sta &buf+IBUF_PREBUF
        stz &buf+IBUF_LASTINPUT
        lda #$FFFF
        sta &buf+IBUF_PENDING
        stz &buf+IBUF_PENDTIME
        lda #IBUFF_ACTIVE
        sta &buf+IBUF_FLAGS
        MEND

;-----------------------------------------------------------
; _InputBufferSetCommands - Set command patterns
;
; INPUT:
;   &buf = buffer structure
;   &commands = command array
;   &count = number of commands
;-----------------------------------------------------------
        MACRO
&lab    _InputBufferSetCommands &buf,&commands,&count
&lab    lda #<&commands
        sta &buf+IBUF_COMMANDS
        lda #>&commands
        sta &buf+IBUF_COMMANDS+2
        lda #&count
        sta &buf+IBUF_CMDCOUNT
        MEND

;-----------------------------------------------------------
; _InputBufferAdd - Add input to buffer
;
; INPUT:
;   &buf = buffer structure
;   A = input value
;
; Call when button(s) pressed.
;-----------------------------------------------------------
        MACRO
&lab    _InputBufferAdd &buf
&lab    sta @iba_input
        ; Skip if same as last
        cmp &buf+IBUF_LASTINPUT
        beq @iba_done
        sta &buf+IBUF_LASTINPUT
        ; Add to buffer
        lda &buf+IBUF_HEAD
        asl a
        asl a
        tay
        lda @iba_input
        sta [&buf+IBUF_BUFFER],y
        iny
        iny
        lda &buf+IBUF_FRAME
        sta [&buf+IBUF_BUFFER],y
        ; Advance head
        lda &buf+IBUF_HEAD
        inc a
        cmp &buf+IBUF_SIZE
        bcc @iba_sethead
        lda #0
@iba_sethead
        sta &buf+IBUF_HEAD
@iba_done
        bra @iba_exit
@iba_input ds 2
@iba_exit
        MEND

;-----------------------------------------------------------
; _InputBufferUpdate - Update buffer state
;
; INPUT:
;   &buf = buffer structure
;
; Call once per frame.
;-----------------------------------------------------------
        MACRO
&lab    _InputBufferUpdate &buf
&lab    inc &buf+IBUF_FRAME
        ; Update pending timeout
        lda &buf+IBUF_PENDTIME
        beq @ibu_done
        dec a
        sta &buf+IBUF_PENDTIME
        bne @ibu_done
        ; Pending expired
        lda #$FFFF
        sta &buf+IBUF_PENDING
        lda &buf+IBUF_FLAGS
        and #$FFFF-IBUFF_HASPEND
        sta &buf+IBUF_FLAGS
@ibu_done
        MEND

;-----------------------------------------------------------
; _InputBufferCheck - Check for command
;
; INPUT:
;   &buf = buffer structure
;
; OUTPUT:
;   A = command ID ($FFFF if none)
;-----------------------------------------------------------
        MACRO
&lab    _InputBufferCheck &buf
&lab    ; Check pending first
        lda &buf+IBUF_FLAGS
        and #IBUFF_HASPEND
        beq @ibc_scan
        lda &buf+IBUF_PENDING
        bra @ibc_done
@ibc_scan
        ; Scan commands
        lda &buf+IBUF_CMDCOUNT
        beq @ibc_none
        sta @ibc_ccnt
        ldy #0
@ibc_cmdloop
        sty @ibc_coff
        ; Get command info
        lda [&buf+IBUF_COMMANDS],y
        sta @ibc_seqlo
        iny
        iny
        lda [&buf+IBUF_COMMANDS],y
        sta @ibc_seqhi
        iny
        iny
        lda [&buf+IBUF_COMMANDS],y
        sta @ibc_seqlen
        iny
        iny
        lda [&buf+IBUF_COMMANDS],y
        sta @ibc_window
        iny
        iny
        lda [&buf+IBUF_COMMANDS],y
        sta @ibc_cmdid
        ; Check this command
        jsr @ibc_match
        bcc @ibc_nextcmd
        ; Found match
        lda @ibc_cmdid
        sta &buf+IBUF_PENDING
        lda &buf+IBUF_PREBUF
        sta &buf+IBUF_PENDTIME
        lda &buf+IBUF_FLAGS
        ora #IBUFF_HASPEND
        sta &buf+IBUF_FLAGS
        lda @ibc_cmdid
        bra @ibc_done
@ibc_nextcmd
        ldy @ibc_coff
        tya
        clc
        adc #IBCMD_SIZE
        tay
        dec @ibc_ccnt
        bne @ibc_cmdloop
@ibc_none
        lda #$FFFF
        bra @ibc_done
@ibc_match
        ; Check if buffer matches sequence
        ; Start from most recent
        lda @ibc_seqlen
        sta @ibc_spos
        lda &buf+IBUF_HEAD
        sta @ibc_bpos
        lda &buf+IBUF_FRAME
        sta @ibc_lasttime
@ibc_mloop
        ; Move back in buffer
        lda @ibc_bpos
        dec a
        bpl @ibc_mwrap
        lda &buf+IBUF_SIZE
        dec a
@ibc_mwrap
        sta @ibc_bpos
        ; Get buffer entry
        asl a
        asl a
        tay
        lda [&buf+IBUF_BUFFER],y
        sta @ibc_binput
        iny
        iny
        lda [&buf+IBUF_BUFFER],y
        sta @ibc_btime
        ; Check time window
        lda @ibc_lasttime
        sec
        sbc @ibc_btime
        cmp @ibc_window
        bcs @ibc_mfail          ; Too old
        ; Update last time
        lda @ibc_btime
        sta @ibc_lasttime
        ; Get sequence entry
        lda @ibc_spos
        dec a
        asl a
        tay
        lda [@ibc_seqlo],y
        ; Compare
        cmp @ibc_binput
        bne @ibc_mfail
        ; Next in sequence
        dec @ibc_spos
        bne @ibc_mloop
        ; All matched
        sec
        rts
@ibc_mfail
        clc
        rts
@ibc_done
        bra @ibc_exit
@ibc_ccnt ds 2
@ibc_coff ds 2
@ibc_seqlo ds 2
@ibc_seqhi ds 2
@ibc_seqlen ds 2
@ibc_window ds 2
@ibc_cmdid ds 2
@ibc_spos ds 2
@ibc_bpos ds 2
@ibc_lasttime ds 2
@ibc_binput ds 2
@ibc_btime ds 2
@ibc_exit
        MEND

;-----------------------------------------------------------
; _InputBufferConsume - Consume pending command
;
; INPUT:
;   &buf = buffer structure
;
; OUTPUT:
;   A = consumed command ID ($FFFF if none)
;
; Call when command is executed.
;-----------------------------------------------------------
        MACRO
&lab    _InputBufferConsume &buf
&lab    lda &buf+IBUF_FLAGS
        and #IBUFF_HASPEND
        beq @ibcons_none
        lda &buf+IBUF_PENDING
        sta @ibcons_id
        lda #$FFFF
        sta &buf+IBUF_PENDING
        stz &buf+IBUF_PENDTIME
        lda &buf+IBUF_FLAGS
        and #$FFFF-IBUFF_HASPEND
        sta &buf+IBUF_FLAGS
        lda @ibcons_id
        bra @ibcons_done
@ibcons_none
        lda #$FFFF
@ibcons_done
        bra @ibcons_exit
@ibcons_id ds 2
@ibcons_exit
        MEND

;-----------------------------------------------------------
; _InputBufferClear - Clear buffer
;
; INPUT:
;   &buf = buffer structure
;-----------------------------------------------------------
        MACRO
&lab    _InputBufferClear &buf
&lab    stz &buf+IBUF_HEAD
        stz &buf+IBUF_LASTINPUT
        lda #$FFFF
        sta &buf+IBUF_PENDING
        stz &buf+IBUF_PENDTIME
        lda &buf+IBUF_FLAGS
        and #$FFFF-IBUFF_HASPEND
        sta &buf+IBUF_FLAGS
        MEND

;-----------------------------------------------------------
; _InputBufferHasPending - Check for pending command
;
; INPUT:
;   &buf = buffer structure
;
; OUTPUT:
;   C = set if pending
;-----------------------------------------------------------
        MACRO
&lab    _InputBufferHasPending &buf
&lab    lda &buf+IBUF_FLAGS
        and #IBUFF_HASPEND
        beq @ibhp_no
        sec
        bra @ibhp_done
@ibhp_no clc
@ibhp_done
        MEND




