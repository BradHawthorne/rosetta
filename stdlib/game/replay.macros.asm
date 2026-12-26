;-----------------------------------------------------------
; replay.macros.asm - Input Recording and Replay System
; Part of the Rosetta Standard Library
;
; Provides gameplay recording:
; - Input capture and storage
; - Deterministic replay
; - Demo playback
; - Ghost/shadow recording
;-----------------------------------------------------------

;-----------------------------------------------------------
; REPLAY INPUT FRAME STRUCTURE
;
;   +0: Frame number (word)
;   +2: Input state (word, button bits)
;   +4: Delta X (word, for analog/mouse)
;   +6: Delta Y (word)
;-----------------------------------------------------------

RINP_FRAME      equ 0
RINP_STATE      equ 2
RINP_DX         equ 4
RINP_DY         equ 6
RINP_SIZE       equ 8

; Input state bits (match your input system)
RINP_UP         equ $0001
RINP_DOWN       equ $0002
RINP_LEFT       equ $0004
RINP_RIGHT      equ $0008
RINP_BTN1       equ $0010
RINP_BTN2       equ $0020
RINP_BTN3       equ $0040
RINP_START      equ $0080

;-----------------------------------------------------------
; REPLAY MANAGER STRUCTURE
;
;   +0: Input buffer pointer (long)
;   +4: Buffer size (word, max frames)
;   +6: Current frame (word)
;   +8: Total frames recorded (word)
;  +10: Mode (word)
;  +12: Last input state (word)
;  +14: Random seed at start (long)
;  +18: Checksum (word)
;-----------------------------------------------------------

REPMGR_DATA     equ 0
REPMGR_SIZE     equ 4
REPMGR_FRAME    equ 6
REPMGR_TOTAL    equ 8
REPMGR_MODE     equ 10
REPMGR_LASTINP  equ 12
REPMGR_SEED     equ 14
REPMGR_CHECKSUM equ 18
REPMGR_STRUCTSIZE equ 20

; Replay modes
REPMODE_IDLE    equ 0
REPMODE_RECORD  equ 1
REPMODE_PLAY    equ 2
REPMODE_PAUSE   equ 3

;-----------------------------------------------------------
; _ReplayMgrInit - Initialize replay manager
;
; INPUT:
;   &mgr = manager structure
;   &buffer = input buffer
;   &size = max frames to store
;-----------------------------------------------------------
        MACRO
&lab    _ReplayMgrInit &mgr,&buffer,&size
&lab    lda #<&buffer
        sta &mgr+REPMGR_DATA
        lda #>&buffer
        sta &mgr+REPMGR_DATA+2
        lda #&size
        sta &mgr+REPMGR_SIZE
        stz &mgr+REPMGR_FRAME
        stz &mgr+REPMGR_TOTAL
        lda #REPMODE_IDLE
        sta &mgr+REPMGR_MODE
        stz &mgr+REPMGR_LASTINP
        stz &mgr+REPMGR_SEED
        stz &mgr+REPMGR_SEED+2
        stz &mgr+REPMGR_CHECKSUM
        MEND

;-----------------------------------------------------------
; _ReplayStartRecord - Begin recording
;
; INPUT:
;   &mgr = manager structure
;   A = random seed low word
;   X = random seed high word
;-----------------------------------------------------------
        MACRO
&lab    _ReplayStartRecord &mgr
&lab    sta &mgr+REPMGR_SEED
        stx &mgr+REPMGR_SEED+2
        stz &mgr+REPMGR_FRAME
        stz &mgr+REPMGR_TOTAL
        stz &mgr+REPMGR_LASTINP
        stz &mgr+REPMGR_CHECKSUM
        lda #REPMODE_RECORD
        sta &mgr+REPMGR_MODE
        MEND

;-----------------------------------------------------------
; _ReplayRecordFrame - Record input for current frame
;
; INPUT:
;   &mgr = manager structure
;   A = input state
;   X = delta X (optional)
;   Y = delta Y (optional)
;
; Only records if input changed (delta compression).
;-----------------------------------------------------------
        MACRO
&lab    _ReplayRecordFrame &mgr
&lab    sta @rrf_inp
        stx @rrf_dx
        sty @rrf_dy
        ; Check mode
        lda &mgr+REPMGR_MODE
        cmp #REPMODE_RECORD
        bne @rrf_done
        ; Check if input changed
        lda @rrf_inp
        cmp &mgr+REPMGR_LASTINP
        beq @rrf_nochange
        ; Check buffer space
        lda &mgr+REPMGR_TOTAL
        cmp &mgr+REPMGR_SIZE
        bcs @rrf_full
        ; Calculate offset
        asl a                   ; *2
        sta @rrf_t
        asl a                   ; *4
        asl a                   ; *8 = RINP_SIZE
        tay
        ; Store frame data
        lda &mgr+REPMGR_FRAME
        sta [&mgr+REPMGR_DATA],y
        iny
        iny
        lda @rrf_inp
        sta [&mgr+REPMGR_DATA],y
        sta &mgr+REPMGR_LASTINP
        iny
        iny
        lda @rrf_dx
        sta [&mgr+REPMGR_DATA],y
        iny
        iny
        lda @rrf_dy
        sta [&mgr+REPMGR_DATA],y
        inc &mgr+REPMGR_TOTAL
        ; Update checksum
        lda &mgr+REPMGR_CHECKSUM
        eor @rrf_inp
        eor &mgr+REPMGR_FRAME
        sta &mgr+REPMGR_CHECKSUM
@rrf_nochange
@rrf_full
        ; Advance frame counter
        inc &mgr+REPMGR_FRAME
@rrf_done
        bra @rrf_exit
@rrf_inp ds 2
@rrf_dx ds 2
@rrf_dy ds 2
@rrf_t  ds 2
@rrf_exit
        MEND

;-----------------------------------------------------------
; _ReplayStopRecord - Stop recording
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = total frames recorded
;-----------------------------------------------------------
        MACRO
&lab    _ReplayStopRecord &mgr
&lab    lda #REPMODE_IDLE
        sta &mgr+REPMGR_MODE
        lda &mgr+REPMGR_TOTAL
        MEND

;-----------------------------------------------------------
; _ReplayStartPlay - Begin playback
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = seed low word
;   X = seed high word
;
; Returns random seed to restore game state.
;-----------------------------------------------------------
        MACRO
&lab    _ReplayStartPlay &mgr
&lab    stz &mgr+REPMGR_FRAME
        stz &mgr+REPMGR_LASTINP
        lda #REPMODE_PLAY
        sta &mgr+REPMGR_MODE
        ldx &mgr+REPMGR_SEED+2
        lda &mgr+REPMGR_SEED
        MEND

;-----------------------------------------------------------
; _ReplayGetFrame - Get input for current frame during playback
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = input state
;   X = delta X
;   Y = delta Y
;   C = set if replay ended
;-----------------------------------------------------------
        MACRO
&lab    _ReplayGetFrame &mgr
&lab    ; Check mode
        lda &mgr+REPMGR_MODE
        cmp #REPMODE_PLAY
        bne @rgf_end
        ; Search for input at current frame
        ; (Binary search would be faster, linear for simplicity)
        stz @rgf_idx
@rgf_lp lda @rgf_idx
        cmp &mgr+REPMGR_TOTAL
        bcs @rgf_noinp
        ; Calculate offset
        asl a
        sta @rgf_t
        asl a
        asl a
        tay
        ; Check frame number
        lda [&mgr+REPMGR_DATA],y
        cmp &mgr+REPMGR_FRAME
        beq @rgf_found
        bcs @rgf_noinp          ; Past current frame
        inc @rgf_idx
        bra @rgf_lp
@rgf_found
        ; Get input
        iny
        iny
        lda [&mgr+REPMGR_DATA],y
        sta @rgf_inp
        sta &mgr+REPMGR_LASTINP
        iny
        iny
        lda [&mgr+REPMGR_DATA],y
        sta @rgf_dx
        iny
        iny
        lda [&mgr+REPMGR_DATA],y
        sta @rgf_dy
        bra @rgf_ret
@rgf_noinp
        ; No change - return last input
        lda &mgr+REPMGR_LASTINP
        sta @rgf_inp
        stz @rgf_dx
        stz @rgf_dy
@rgf_ret
        ; Advance frame
        inc &mgr+REPMGR_FRAME
        ; Check if replay ended
        lda &mgr+REPMGR_FRAME
        cmp &mgr+REPMGR_TOTAL
        bcc @rgf_notend
        ; Check last recorded frame number
        lda &mgr+REPMGR_TOTAL
        beq @rgf_end
        dec a
        asl a
        sta @rgf_t
        asl a
        asl a
        tay
        lda [&mgr+REPMGR_DATA],y        ; Last frame number
        cmp &mgr+REPMGR_FRAME
        bcc @rgf_end
@rgf_notend
        ldy @rgf_dy
        ldx @rgf_dx
        lda @rgf_inp
        clc
        bra @rgf_done
@rgf_end
        lda #REPMODE_IDLE
        sta &mgr+REPMGR_MODE
        lda #0
        tax
        tay
        sec
@rgf_done
        bra @rgf_exit
@rgf_idx ds 2
@rgf_t  ds 2
@rgf_inp ds 2
@rgf_dx ds 2
@rgf_dy ds 2
@rgf_exit
        MEND

;-----------------------------------------------------------
; _ReplayIsRecording - Check if recording
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   Z = clear if recording
;-----------------------------------------------------------
        MACRO
&lab    _ReplayIsRecording &mgr
&lab    lda &mgr+REPMGR_MODE
        cmp #REPMODE_RECORD
        MEND

;-----------------------------------------------------------
; _ReplayIsPlaying - Check if playing back
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   Z = clear if playing
;-----------------------------------------------------------
        MACRO
&lab    _ReplayIsPlaying &mgr
&lab    lda &mgr+REPMGR_MODE
        cmp #REPMODE_PLAY
        MEND

;-----------------------------------------------------------
; _ReplayGetProgress - Get playback progress
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = current frame
;   X = total frames
;-----------------------------------------------------------
        MACRO
&lab    _ReplayGetProgress &mgr
&lab    ldx &mgr+REPMGR_TOTAL
        lda &mgr+REPMGR_FRAME
        MEND

;-----------------------------------------------------------
; _ReplayStop - Stop recording or playback
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _ReplayStop &mgr
&lab    lda #REPMODE_IDLE
        sta &mgr+REPMGR_MODE
        MEND

;-----------------------------------------------------------
; _ReplayGetChecksum - Get replay checksum for verification
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = checksum
;-----------------------------------------------------------
        MACRO
&lab    _ReplayGetChecksum &mgr
&lab    lda &mgr+REPMGR_CHECKSUM
        MEND


