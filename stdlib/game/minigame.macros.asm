;-----------------------------------------------------------
; minigame.macros.asm - Minigame Framework
; Part of the Rosetta Standard Library
;
; Provides common minigame patterns:
; - Timing-based (button press at right moment)
; - Meter-based (stop meter in target zone)
; - Sequence-based (repeat button sequences)
; - QTE (quick time events)
;-----------------------------------------------------------

;-----------------------------------------------------------
; MINIGAME STRUCTURE
;
;   +0: Type (word)
;   +2: State (word)
;   +4: Timer (word)
;   +6: Value (word, current meter/position)
;   +8: Target low (word)
;  +10: Target high (word)
;  +12: Speed (word, 8.8)
;  +14: Direction (word, 1=up, -1=down)
;  +16: Attempts (word)
;  +18: Max attempts (word)
;  +20: Score (word)
;  +22: Difficulty (word)
;  +24: Callback (long)
;  +28: Flags (word)
;-----------------------------------------------------------

MG_TYPE         equ 0
MG_STATE        equ 2
MG_TIMER        equ 4
MG_VALUE        equ 6
MG_TARGLO       equ 8
MG_TARGHI       equ 10
MG_SPEED        equ 12
MG_DIR          equ 14
MG_ATTEMPTS     equ 16
MG_MAXATTEMPTS  equ 18
MG_SCORE        equ 20
MG_DIFFICULTY   equ 22
MG_CALLBACK     equ 24
MG_FLAGS        equ 28
MG_SIZE         equ 30

; Minigame types
MGT_METER       equ 0           ; Stop the meter in zone
MGT_TIMING      equ 1           ; Press at right time
MGT_SEQUENCE    equ 2           ; Repeat sequence
MGT_MASH        equ 3           ; Button mash
MGT_RHYTHM      equ 4           ; Hit beats

; Minigame states
MGST_INACTIVE   equ 0
MGST_READY      equ 1           ; Waiting to start
MGST_ACTIVE     equ 2           ; In progress
MGST_SUCCESS    equ 3           ; Won
MGST_FAIL       equ 4           ; Lost
MGST_PAUSED     equ 5

; Minigame flags
MGF_ACTIVE      equ $0001
MGF_AUTOSTART   equ $0002       ; Start immediately
MGF_MULTISHOT   equ $0004       ; Multiple attempts

;-----------------------------------------------------------
; SEQUENCE ENTRY (for sequence minigame)
;
;   +0: Button (word)
;   +2: Time window (word)
;-----------------------------------------------------------

MGSEQ_BTN       equ 0
MGSEQ_WINDOW    equ 2
MGSEQ_SIZE      equ 4

;-----------------------------------------------------------
; _MinigameInit - Initialize a minigame
;
; INPUT:
;   &mg = minigame structure
;   &type = minigame type
;   &difficulty = difficulty (0-10)
;-----------------------------------------------------------
        MACRO
&lab    _MinigameInit &mg,&type,&difficulty
&lab    lda #&type
        sta &mg+MG_TYPE
        lda #MGST_READY
        sta &mg+MG_STATE
        stz &mg+MG_TIMER
        stz &mg+MG_VALUE
        ; Set target based on difficulty
        lda #&difficulty
        sta &mg+MG_DIFFICULTY
        ; Target zone shrinks with difficulty
        ; Low = 128 - (10-diff)*5, High = 128 + (10-diff)*5
        lda #10
        sec
        sbc &mg+MG_DIFFICULTY
        asl a
        asl a
        sta @mgi_range          ; range = (10-diff)*4
        clc
        adc @mgi_range          ; range = (10-diff)*5
        lsr a
        sta @mgi_half
        lda #128
        sec
        sbc @mgi_half
        sta &mg+MG_TARGLO
        lda #128
        clc
        adc @mgi_half
        sta &mg+MG_TARGHI
        ; Speed increases with difficulty
        lda #&difficulty
        inc a
        asl a                   ; (diff+1)*2
        xba                     ; Convert to 8.8
        sta &mg+MG_SPEED
        lda #1
        sta &mg+MG_DIR
        stz &mg+MG_ATTEMPTS
        lda #3
        sta &mg+MG_MAXATTEMPTS
        stz &mg+MG_SCORE
        stz &mg+MG_CALLBACK
        stz &mg+MG_CALLBACK+2
        lda #MGF_ACTIVE
        sta &mg+MG_FLAGS
        bra @mgi_exit
@mgi_range ds 2
@mgi_half ds 2
@mgi_exit
        MEND

;-----------------------------------------------------------
; _MinigameStart - Start the minigame
;
; INPUT:
;   &mg = minigame structure
;-----------------------------------------------------------
        MACRO
&lab    _MinigameStart &mg
&lab    lda #MGST_ACTIVE
        sta &mg+MG_STATE
        stz &mg+MG_VALUE
        lda #1
        sta &mg+MG_DIR
        stz &mg+MG_TIMER
        MEND

;-----------------------------------------------------------
; _MinigameUpdate - Update minigame
;
; INPUT:
;   &mg = minigame structure
;
; Call once per frame when active.
;-----------------------------------------------------------
        MACRO
&lab    _MinigameUpdate &mg
&lab    lda &mg+MG_STATE
        cmp #MGST_ACTIVE
        bne @mgu_done
        lda &mg+MG_TYPE
        cmp #MGT_METER
        beq @mgu_meter
        cmp #MGT_MASH
        beq @mgu_mash
        bra @mgu_done
@mgu_meter
        ; Oscillating meter
        lda &mg+MG_VALUE
        clc
        adc &mg+MG_DIR
        sta @mgu_new
        ; Check bounds
        cmp #255
        bcs @mgu_bounce
        cmp #0
        beq @mgu_bounce
        sta &mg+MG_VALUE
        bra @mgu_done
@mgu_bounce
        ; Reverse direction
        lda &mg+MG_DIR
        eor #$FFFF
        inc a
        sta &mg+MG_DIR
        ; Clamp value
        lda @mgu_new
        bmi @mgu_zero
        lda #255
        bra @mgu_clamp
@mgu_zero
        lda #0
@mgu_clamp
        sta &mg+MG_VALUE
        bra @mgu_done
@mgu_mash
        ; Timer countdown
        lda &mg+MG_TIMER
        beq @mgu_done
        dec a
        sta &mg+MG_TIMER
        bne @mgu_done
        ; Time's up, check score
        lda &mg+MG_VALUE
        cmp &mg+MG_TARGLO
        bcc @mgu_mfail
        lda #MGST_SUCCESS
        bra @mgu_mset
@mgu_mfail
        lda #MGST_FAIL
@mgu_mset
        sta &mg+MG_STATE
@mgu_done
        bra @mgu_exit
@mgu_new ds 2
@mgu_exit
        MEND

;-----------------------------------------------------------
; _MinigameInput - Process player input
;
; INPUT:
;   &mg = minigame structure
;   A = button pressed (0 if none)
;
; OUTPUT:
;   A = result (0=nothing, 1=success, 2=fail)
;-----------------------------------------------------------
        MACRO
&lab    _MinigameInput &mg
&lab    sta @mginp_btn
        lda &mg+MG_STATE
        cmp #MGST_ACTIVE
        bne @mginp_none
        lda @mginp_btn
        beq @mginp_none
        ; Handle based on type
        lda &mg+MG_TYPE
        cmp #MGT_METER
        beq @mginp_meter
        cmp #MGT_MASH
        beq @mginp_mash
        bra @mginp_none
@mginp_meter
        ; Check if value in target zone
        lda &mg+MG_VALUE
        cmp &mg+MG_TARGLO
        bcc @mginp_miss
        cmp &mg+MG_TARGHI
        bcs @mginp_miss
        ; Success!
        lda #MGST_SUCCESS
        sta &mg+MG_STATE
        ; Calculate score based on how centered
        lda &mg+MG_TARGHI
        clc
        adc &mg+MG_TARGLO
        lsr a                   ; Center
        sta @mginp_center
        lda &mg+MG_VALUE
        sec
        sbc @mginp_center
        bpl @mginp_abs
        eor #$FFFF
        inc a
@mginp_abs
        ; Score = 100 - distance
        sta @mginp_dist
        lda #100
        sec
        sbc @mginp_dist
        sta &mg+MG_SCORE
        lda #1                  ; Success
        bra @mginp_done
@mginp_miss
        inc &mg+MG_ATTEMPTS
        lda &mg+MG_ATTEMPTS
        cmp &mg+MG_MAXATTEMPTS
        bcc @mginp_retry
        ; Out of attempts
        lda #MGST_FAIL
        sta &mg+MG_STATE
        lda #2                  ; Fail
        bra @mginp_done
@mginp_retry
        ; Can try again
        lda #0
        bra @mginp_done
@mginp_mash
        ; Add to value
        lda &mg+MG_VALUE
        inc a
        sta &mg+MG_VALUE
        lda #0
        bra @mginp_done
@mginp_none
        lda #0
@mginp_done
        bra @mginp_exit
@mginp_btn ds 2
@mginp_center ds 2
@mginp_dist ds 2
@mginp_exit
        MEND

;-----------------------------------------------------------
; _MinigameGetValue - Get current value/position
;
; INPUT:
;   &mg = minigame structure
;
; OUTPUT:
;   A = current value (0-255)
;-----------------------------------------------------------
        MACRO
&lab    _MinigameGetValue &mg
&lab    lda &mg+MG_VALUE
        MEND

;-----------------------------------------------------------
; _MinigameGetTarget - Get target zone
;
; INPUT:
;   &mg = minigame structure
;
; OUTPUT:
;   A = target low
;   X = target high
;-----------------------------------------------------------
        MACRO
&lab    _MinigameGetTarget &mg
&lab    ldx &mg+MG_TARGHI
        lda &mg+MG_TARGLO
        MEND

;-----------------------------------------------------------
; _MinigameIsComplete - Check if minigame ended
;
; INPUT:
;   &mg = minigame structure
;
; OUTPUT:
;   Z = clear if complete (success or fail)
;-----------------------------------------------------------
        MACRO
&lab    _MinigameIsComplete &mg
&lab    lda &mg+MG_STATE
        cmp #MGST_SUCCESS
        beq @mgic_yes
        cmp #MGST_FAIL
        beq @mgic_yes
        lda #0
        bra @mgic_done
@mgic_yes
        lda #1
@mgic_done
        MEND

;-----------------------------------------------------------
; _MinigameIsSuccess - Check if won
;
; INPUT:
;   &mg = minigame structure
;
; OUTPUT:
;   Z = clear if success
;-----------------------------------------------------------
        MACRO
&lab    _MinigameIsSuccess &mg
&lab    lda &mg+MG_STATE
        cmp #MGST_SUCCESS
        beq @mgis_yes
        lda #0
        bra @mgis_done
@mgis_yes
        lda #1
@mgis_done
        MEND

;-----------------------------------------------------------
; _MinigameGetScore - Get score
;
; INPUT:
;   &mg = minigame structure
;
; OUTPUT:
;   A = score (0-100)
;-----------------------------------------------------------
        MACRO
&lab    _MinigameGetScore &mg
&lab    lda &mg+MG_SCORE
        MEND

;-----------------------------------------------------------
; _MinigameReset - Reset for another attempt
;
; INPUT:
;   &mg = minigame structure
;-----------------------------------------------------------
        MACRO
&lab    _MinigameReset &mg
&lab    lda #MGST_READY
        sta &mg+MG_STATE
        stz &mg+MG_VALUE
        stz &mg+MG_ATTEMPTS
        stz &mg+MG_SCORE
        lda #1
        sta &mg+MG_DIR
        MEND

;-----------------------------------------------------------
; _MinigameMashSetup - Setup button mash minigame
;
; INPUT:
;   &mg = minigame structure
;   A = target (presses needed)
;   X = time limit (frames)
;-----------------------------------------------------------
        MACRO
&lab    _MinigameMashSetup &mg
&lab    sta &mg+MG_TARGLO
        stx &mg+MG_TIMER
        lda #MGT_MASH
        sta &mg+MG_TYPE
        stz &mg+MG_VALUE
        lda #MGST_ACTIVE
        sta &mg+MG_STATE
        MEND



