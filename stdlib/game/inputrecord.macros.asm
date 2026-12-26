;-----------------------------------------------------------
; inputrecord.macros.asm - Input Recording System
; Part of the Rosetta Standard Library
;
; Provides input recording and playback:
; - Frame-accurate input capture
; - RLE compression
; - Demo playback
; - Ghost replay support
;-----------------------------------------------------------

;-----------------------------------------------------------
; INPUT FRAME STRUCTURE (compressed)
;
;   +0: Frame count (word, frames with same input)
;   +2: Button state (word)
;   +4: Direction X (byte, signed)
;   +5: Direction Y (byte, signed)
;-----------------------------------------------------------

INPFRM_COUNT    equ 0
INPFRM_BUTTONS  equ 2
INPFRM_DIRX     equ 4
INPFRM_DIRY     equ 5
INPFRM_SIZE     equ 6

;-----------------------------------------------------------
; INPUT RECORDER STRUCTURE
;
;   +0: Buffer pointer (long)
;   +4: Buffer size (word, in frames)
;   +6: Current index (word)
;   +8: Frame count (word, total frames)
;  +10: Current buttons (word)
;  +12: Current dir X (word)
;  +14: Current dir Y (word)
;  +16: Run length (word, frames at current input)
;  +18: Mode (word, 0=idle, 1=record, 2=playback)
;  +20: Playback frame (word)
;  +22: RNG seed (long, for determinism)
;  +26: Flags (word)
;-----------------------------------------------------------

INPREC_BUFFER   equ 0
INPREC_SIZE     equ 4
INPREC_INDEX    equ 6
INPREC_FRAMES   equ 8
INPREC_BUTTONS  equ 10
INPREC_DIRX     equ 12
INPREC_DIRY     equ 14
INPREC_RUNLEN   equ 16
INPREC_MODE     equ 18
INPREC_PLAYFRM  equ 20
INPREC_SEED     equ 22
INPREC_FLAGS    equ 26
INPREC_RECSIZE  equ 28

; Modes
INPREC_IDLE     equ 0
INPREC_RECORD   equ 1
INPREC_PLAY     equ 2

; Flags
INPRECF_ACTIVE  equ $0001
INPRECF_LOOP    equ $0002       ; Loop playback
INPRECF_DONE    equ $0004       ; Playback finished

;-----------------------------------------------------------
; _InputRecordInit - Initialize input recorder
;
; INPUT:
;   &rec = recorder structure
;   &buffer = frame buffer
;   &size = buffer size (in frame entries)
;-----------------------------------------------------------
        MACRO
&lab    _InputRecordInit &rec,&buffer,&size
&lab    lda #<&buffer
        sta &rec+INPREC_BUFFER
        lda #>&buffer
        sta &rec+INPREC_BUFFER+2
        lda #&size
        sta &rec+INPREC_SIZE
        stz &rec+INPREC_INDEX
        stz &rec+INPREC_FRAMES
        stz &rec+INPREC_BUTTONS
        stz &rec+INPREC_DIRX
        stz &rec+INPREC_DIRY
        stz &rec+INPREC_RUNLEN
        lda #INPREC_IDLE
        sta &rec+INPREC_MODE
        stz &rec+INPREC_PLAYFRM
        stz &rec+INPREC_SEED
        stz &rec+INPREC_SEED+2
        lda #INPRECF_ACTIVE
        sta &rec+INPREC_FLAGS
        MEND

;-----------------------------------------------------------
; _InputRecordStart - Start recording
;
; INPUT:
;   &rec = recorder structure
;   A = RNG seed low
;   X = RNG seed high
;-----------------------------------------------------------
        MACRO
&lab    _InputRecordStart &rec
&lab    sta &rec+INPREC_SEED
        stx &rec+INPREC_SEED+2
        stz &rec+INPREC_INDEX
        stz &rec+INPREC_FRAMES
        stz &rec+INPREC_BUTTONS
        stz &rec+INPREC_DIRX
        stz &rec+INPREC_DIRY
        stz &rec+INPREC_RUNLEN
        lda #INPREC_RECORD
        sta &rec+INPREC_MODE
        lda &rec+INPREC_FLAGS
        and #$FFFF-INPRECF_DONE
        sta &rec+INPREC_FLAGS
        MEND

;-----------------------------------------------------------
; _InputRecordFrame - Record a frame of input
;
; INPUT:
;   &rec = recorder structure
;   A = button state
;   X = direction X (signed byte)
;   Y = direction Y (signed byte)
;
; Call once per game frame while recording.
;-----------------------------------------------------------
        MACRO
&lab    _InputRecordFrame &rec
&lab    sta @irf_btn
        stx @irf_dx
        sty @irf_dy
        ; Check recording mode
        lda &rec+INPREC_MODE
        cmp #INPREC_RECORD
        bne @irf_done
        ; Check if input changed
        lda @irf_btn
        cmp &rec+INPREC_BUTTONS
        bne @irf_flush
        lda @irf_dx
        and #$00FF
        cmp &rec+INPREC_DIRX
        bne @irf_flush
        lda @irf_dy
        and #$00FF
        cmp &rec+INPREC_DIRY
        bne @irf_flush
        ; Same input, extend run
        inc &rec+INPREC_RUNLEN
        inc &rec+INPREC_FRAMES
        bra @irf_done
@irf_flush
        ; Flush previous run if any
        lda &rec+INPREC_RUNLEN
        beq @irf_newrun
        ; Check buffer space
        lda &rec+INPREC_INDEX
        cmp &rec+INPREC_SIZE
        bcs @irf_done           ; Buffer full
        ; Write frame
        lda &rec+INPREC_INDEX
        asl a
        sta @irf_off
        asl a                   ; *4
        clc
        adc @irf_off            ; *6
        tay
        lda &rec+INPREC_RUNLEN
        sta [&rec+INPREC_BUFFER],y
        iny
        iny
        lda &rec+INPREC_BUTTONS
        sta [&rec+INPREC_BUFFER],y
        iny
        iny
        lda &rec+INPREC_DIRX
        sta [&rec+INPREC_BUFFER],y       ; Stores both X and Y
        inc &rec+INPREC_INDEX
@irf_newrun
        ; Start new run
        lda @irf_btn
        sta &rec+INPREC_BUTTONS
        lda @irf_dx
        and #$00FF
        sta &rec+INPREC_DIRX
        lda @irf_dy
        and #$00FF
        sta &rec+INPREC_DIRY
        lda #1
        sta &rec+INPREC_RUNLEN
        inc &rec+INPREC_FRAMES
@irf_done
        bra @irf_exit
@irf_btn ds 2
@irf_dx ds 2
@irf_dy ds 2
@irf_off ds 2
@irf_exit
        MEND

;-----------------------------------------------------------
; _InputRecordStop - Stop recording
;
; INPUT:
;   &rec = recorder structure
;
; OUTPUT:
;   A = number of frame entries recorded
;-----------------------------------------------------------
        MACRO
&lab    _InputRecordStop &rec
&lab    lda &rec+INPREC_MODE
        cmp #INPREC_RECORD
        bne @irs_ret
        ; Flush final run
        lda &rec+INPREC_RUNLEN
        beq @irs_setmode
        lda &rec+INPREC_INDEX
        cmp &rec+INPREC_SIZE
        bcs @irs_setmode
        ; Write final frame
        lda &rec+INPREC_INDEX
        asl a
        sta @irs_off
        asl a
        clc
        adc @irs_off
        tay
        lda &rec+INPREC_RUNLEN
        sta [&rec+INPREC_BUFFER],y
        iny
        iny
        lda &rec+INPREC_BUTTONS
        sta [&rec+INPREC_BUFFER],y
        iny
        iny
        lda &rec+INPREC_DIRX
        sta [&rec+INPREC_BUFFER],y
        inc &rec+INPREC_INDEX
@irs_setmode
        lda #INPREC_IDLE
        sta &rec+INPREC_MODE
@irs_ret
        lda &rec+INPREC_INDEX
        bra @irs_exit
@irs_off ds 2
@irs_exit
        MEND

;-----------------------------------------------------------
; _InputPlayStart - Start playback
;
; INPUT:
;   &rec = recorder structure
;
; OUTPUT:
;   A = RNG seed low
;   X = RNG seed high
;-----------------------------------------------------------
        MACRO
&lab    _InputPlayStart &rec
&lab    stz &rec+INPREC_PLAYFRM
        lda #INPREC_PLAY
        sta &rec+INPREC_MODE
        ; Load first frame
        ldy #INPFRM_COUNT
        lda [&rec+INPREC_BUFFER],y
        sta &rec+INPREC_RUNLEN
        iny
        iny
        lda [&rec+INPREC_BUFFER],y
        sta &rec+INPREC_BUTTONS
        iny
        iny
        lda [&rec+INPREC_BUFFER],y
        sta &rec+INPREC_DIRX
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        sta &rec+INPREC_DIRY
        lda &rec+INPREC_DIRX
        and #$00FF
        sta &rec+INPREC_DIRX
        ; Reset index
        stz &rec+INPREC_INDEX
        lda &rec+INPREC_FLAGS
        and #$FFFF-INPRECF_DONE
        sta &rec+INPREC_FLAGS
        ; Return seed
        ldx &rec+INPREC_SEED+2
        lda &rec+INPREC_SEED
        MEND

;-----------------------------------------------------------
; _InputPlayFrame - Get playback frame
;
; INPUT:
;   &rec = recorder structure
;
; OUTPUT:
;   A = button state
;   X = direction X
;   Y = direction Y
;   C = clear if playing, set if done
;-----------------------------------------------------------
        MACRO
&lab    _InputPlayFrame &rec
&lab    ; Check playback mode
        lda &rec+INPREC_MODE
        cmp #INPREC_PLAY
        bne @ipf_notplay
        ; Check if done
        lda &rec+INPREC_FLAGS
        and #INPRECF_DONE
        bne @ipf_checkloop
        ; Decrement run counter
        dec &rec+INPREC_RUNLEN
        bne @ipf_return
        ; Move to next frame
        inc &rec+INPREC_INDEX
        lda &rec+INPREC_INDEX
        cmp &rec+INPREC_SIZE
        bcs @ipf_finished
        ; Load next frame
        asl a
        sta @ipf_off
        asl a
        clc
        adc @ipf_off
        tay
        lda [&rec+INPREC_BUFFER],y
        beq @ipf_finished       ; Zero count = end
        sta &rec+INPREC_RUNLEN
        iny
        iny
        lda [&rec+INPREC_BUFFER],y
        sta &rec+INPREC_BUTTONS
        iny
        iny
        lda [&rec+INPREC_BUFFER],y
        pha
        and #$00FF
        sta &rec+INPREC_DIRX
        pla
        xba
        and #$00FF
        sta &rec+INPREC_DIRY
@ipf_return
        ldx &rec+INPREC_DIRX
        ldy &rec+INPREC_DIRY
        lda &rec+INPREC_BUTTONS
        clc
        bra @ipf_exit
@ipf_finished
        lda &rec+INPREC_FLAGS
        ora #INPRECF_DONE
        sta &rec+INPREC_FLAGS
@ipf_checkloop
        lda &rec+INPREC_FLAGS
        and #INPRECF_LOOP
        beq @ipf_done
        ; Restart playback
        _InputPlayStart &rec
        bra @ipf_return
@ipf_done
        lda #0
        tax
        tay
        sec
        bra @ipf_exit
@ipf_notplay
        ; Not playing, return zeros
        lda #0
        tax
        tay
        sec
@ipf_exit
        bra @ipf_end
@ipf_off ds 2
@ipf_end
        MEND

;-----------------------------------------------------------
; _InputPlayStop - Stop playback
;
; INPUT:
;   &rec = recorder structure
;-----------------------------------------------------------
        MACRO
&lab    _InputPlayStop &rec
&lab    lda #INPREC_IDLE
        sta &rec+INPREC_MODE
        MEND

;-----------------------------------------------------------
; _InputRecordSetLoop - Set loop mode
;
; INPUT:
;   &rec = recorder structure
;   A = 1=loop, 0=no loop
;-----------------------------------------------------------
        MACRO
&lab    _InputRecordSetLoop &rec
&lab    cmp #0
        beq @irsl_off
        lda &rec+INPREC_FLAGS
        ora #INPRECF_LOOP
        bra @irsl_store
@irsl_off
        lda &rec+INPREC_FLAGS
        and #$FFFF-INPRECF_LOOP
@irsl_store
        sta &rec+INPREC_FLAGS
        MEND

;-----------------------------------------------------------
; _InputRecordGetFrames - Get total frame count
;
; INPUT:
;   &rec = recorder structure
;
; OUTPUT:
;   A = total frames recorded
;-----------------------------------------------------------
        MACRO
&lab    _InputRecordGetFrames &rec
&lab    lda &rec+INPREC_FRAMES
        MEND

;-----------------------------------------------------------
; _InputRecordIsPlaying - Check if playing
;
; INPUT:
;   &rec = recorder structure
;
; OUTPUT:
;   Z = clear if playing
;-----------------------------------------------------------
        MACRO
&lab    _InputRecordIsPlaying &rec
&lab    lda &rec+INPREC_MODE
        cmp #INPREC_PLAY
        bne @irip_no
        lda &rec+INPREC_FLAGS
        and #INPRECF_DONE
        bne @irip_no
        lda #1
        bra @irip_done
@irip_no
        lda #0
@irip_done
        MEND

;-----------------------------------------------------------
; _InputRecordIsRecording - Check if recording
;
; INPUT:
;   &rec = recorder structure
;
; OUTPUT:
;   Z = clear if recording
;-----------------------------------------------------------
        MACRO
&lab    _InputRecordIsRecording &rec
&lab    lda &rec+INPREC_MODE
        cmp #INPREC_RECORD
        beq @irir_yes
        lda #0
        bra @irir_done
@irir_yes
        lda #1
@irir_done
        MEND




