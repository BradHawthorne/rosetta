;-----------------------------------------------------------
; lives.macros.asm - Lives/Retry System
; Part of the Rosetta Standard Library
;
; Provides lives and continue mechanics:
; - Lives management
; - Continue system
; - Extra life thresholds
; - Game over handling
;-----------------------------------------------------------

;-----------------------------------------------------------
; LIVES SYSTEM STRUCTURE
;
;   +0: Current lives (word)
;   +2: Max lives (word)
;   +4: Starting lives (word)
;   +6: Continues (word)
;   +8: Max continues (word)
;  +10: Extra life score (long)
;  +12: Next extra life (long)
;  +16: Extra life increment (long)
;  +20: Death callback (long)
;  +24: Game over callback (long)
;  +28: Extra life callback (long)
;  +32: Flags (word)
;-----------------------------------------------------------

LIVES_CURRENT   equ 0
LIVES_MAX       equ 2
LIVES_START     equ 4
LIVES_CONTINUES equ 6
LIVES_MAXCONT   equ 8
LIVES_EXSCORE   equ 10
LIVES_NEXTEXT   equ 14
LIVES_EXTINC    equ 18
LIVES_DEATHCB   equ 22
LIVES_OVERCB    equ 26
LIVES_EXTRACB   equ 30
LIVES_FLAGS     equ 34
LIVES_SIZE      equ 36

; Lives flags
LIVESF_ACTIVE   equ $0001
LIVESF_GAMEOVER equ $0002
LIVESF_INFINITE equ $0004       ; Infinite lives
LIVESF_NOCONT   equ $0008       ; No continues

;-----------------------------------------------------------
; _LivesInit - Initialize lives system
;
; INPUT:
;   &sys = system structure
;   &startlives = starting lives
;   &maxlives = maximum lives
;   &continues = starting continues
;-----------------------------------------------------------
        MACRO
&lab    _LivesInit &sys,&startlives,&maxlives,&continues
&lab    lda #&startlives
        sta &sys+LIVES_CURRENT
        sta &sys+LIVES_START
        lda #&maxlives
        sta &sys+LIVES_MAX
        lda #&continues
        sta &sys+LIVES_CONTINUES
        sta &sys+LIVES_MAXCONT
        ; Default extra life at 10000 points
        lda #10000
        sta &sys+LIVES_EXSCORE
        stz &sys+LIVES_EXSCORE+2
        sta &sys+LIVES_NEXTEXT
        stz &sys+LIVES_NEXTEXT+2
        sta &sys+LIVES_EXTINC
        stz &sys+LIVES_EXTINC+2
        stz &sys+LIVES_DEATHCB
        stz &sys+LIVES_DEATHCB+2
        stz &sys+LIVES_OVERCB
        stz &sys+LIVES_OVERCB+2
        stz &sys+LIVES_EXTRACB
        stz &sys+LIVES_EXTRACB+2
        lda #LIVESF_ACTIVE
        sta &sys+LIVES_FLAGS
        MEND

;-----------------------------------------------------------
; _LivesLoseLife - Lose a life
;
; INPUT:
;   &sys = system structure
;
; OUTPUT:
;   A = 0 if game over, 1 if still alive
;-----------------------------------------------------------
        MACRO
&lab    _LivesLoseLife &sys
&lab    ; Check infinite mode
        lda &sys+LIVES_FLAGS
        and #LIVESF_INFINITE
        bne @ll_alive
        ; Decrement lives
        lda &sys+LIVES_CURRENT
        beq @ll_gameover
        dec a
        sta &sys+LIVES_CURRENT
        ; Call death callback
        lda &sys+LIVES_DEATHCB+2
        ora &sys+LIVES_DEATHCB
        beq @ll_chkalive
        jsr @ll_dcb
@ll_chkalive
        lda &sys+LIVES_CURRENT
        bne @ll_alive
@ll_gameover
        ; Check continues
        lda &sys+LIVES_FLAGS
        and #LIVESF_NOCONT
        bne @ll_over
        lda &sys+LIVES_CONTINUES
        beq @ll_over
        ; Has continues available
        lda #0                  ; Signal game over (but can continue)
        bra @ll_done
@ll_over
        ; Game over
        lda &sys+LIVES_FLAGS
        ora #LIVESF_GAMEOVER
        sta &sys+LIVES_FLAGS
        ; Call game over callback
        lda &sys+LIVES_OVERCB+2
        ora &sys+LIVES_OVERCB
        beq @ll_ret0
        jsr @ll_ocb
@ll_ret0
        lda #0
        bra @ll_done
@ll_alive
        lda #1
@ll_done
        bra @ll_exit
@ll_dcb jml [&sys+LIVES_DEATHCB]
@ll_ocb jml [&sys+LIVES_OVERCB]
@ll_exit
        MEND

;-----------------------------------------------------------
; _LivesContinue - Use a continue
;
; INPUT:
;   &sys = system structure
;
; OUTPUT:
;   C = set if continue successful
;-----------------------------------------------------------
        MACRO
&lab    _LivesContinue &sys
&lab    lda &sys+LIVES_FLAGS
        and #LIVESF_NOCONT
        bne @lc_fail
        lda &sys+LIVES_CONTINUES
        beq @lc_fail
        dec a
        sta &sys+LIVES_CONTINUES
        ; Reset lives
        lda &sys+LIVES_START
        sta &sys+LIVES_CURRENT
        ; Clear game over flag
        lda &sys+LIVES_FLAGS
        and #$FFFF-LIVESF_GAMEOVER
        sta &sys+LIVES_FLAGS
        sec
        bra @lc_done
@lc_fail
        clc
@lc_done
        MEND

;-----------------------------------------------------------
; _LivesAddLife - Add an extra life
;
; INPUT:
;   &sys = system structure
;
; OUTPUT:
;   C = set if life added (not at max)
;-----------------------------------------------------------
        MACRO
&lab    _LivesAddLife &sys
&lab    lda &sys+LIVES_CURRENT
        cmp &sys+LIVES_MAX
        bcs @lal_max
        inc a
        sta &sys+LIVES_CURRENT
        ; Call extra life callback
        lda &sys+LIVES_EXTRACB+2
        ora &sys+LIVES_EXTRACB
        beq @lal_ok
        jsr @lal_ecb
@lal_ok sec
        bra @lal_done
@lal_ecb jml [&sys+LIVES_EXTRACB]
@lal_max
        clc
@lal_done
        MEND

;-----------------------------------------------------------
; _LivesCheckScore - Check score for extra life
;
; INPUT:
;   &sys = system structure
;   A = score low word
;   X = score high word
;-----------------------------------------------------------
        MACRO
&lab    _LivesCheckScore &sys
&lab    sta @lcs_lo
        stx @lcs_hi
        ; Check if score >= next threshold
        lda @lcs_hi
        cmp &sys+LIVES_NEXTEXT+2
        bcc @lcs_done
        bne @lcs_award
        lda @lcs_lo
        cmp &sys+LIVES_NEXTEXT
        bcc @lcs_done
@lcs_award
        ; Award life
        _LivesAddLife &sys
        ; Update threshold
        lda &sys+LIVES_NEXTEXT
        clc
        adc &sys+LIVES_EXTINC
        sta &sys+LIVES_NEXTEXT
        lda &sys+LIVES_NEXTEXT+2
        adc &sys+LIVES_EXTINC+2
        sta &sys+LIVES_NEXTEXT+2
@lcs_done
        bra @lcs_exit
@lcs_lo ds 2
@lcs_hi ds 2
@lcs_exit
        MEND

;-----------------------------------------------------------
; _LivesGetCount - Get current lives
;
; INPUT:
;   &sys = system structure
;
; OUTPUT:
;   A = current lives
;-----------------------------------------------------------
        MACRO
&lab    _LivesGetCount &sys
&lab    lda &sys+LIVES_CURRENT
        MEND

;-----------------------------------------------------------
; _LivesGetContinues - Get remaining continues
;
; INPUT:
;   &sys = system structure
;
; OUTPUT:
;   A = continues
;-----------------------------------------------------------
        MACRO
&lab    _LivesGetContinues &sys
&lab    lda &sys+LIVES_CONTINUES
        MEND

;-----------------------------------------------------------
; _LivesIsGameOver - Check if game is over
;
; INPUT:
;   &sys = system structure
;
; OUTPUT:
;   Z = clear if game over
;-----------------------------------------------------------
        MACRO
&lab    _LivesIsGameOver &sys
&lab    lda &sys+LIVES_FLAGS
        and #LIVESF_GAMEOVER
        MEND

;-----------------------------------------------------------
; _LivesCanContinue - Check if can continue
;
; INPUT:
;   &sys = system structure
;
; OUTPUT:
;   Z = clear if can continue
;-----------------------------------------------------------
        MACRO
&lab    _LivesCanContinue &sys
&lab    lda &sys+LIVES_FLAGS
        and #LIVESF_NOCONT
        bne @lcc_no
        lda &sys+LIVES_CONTINUES
        bra @lcc_done
@lcc_no lda #0
@lcc_done
        MEND

;-----------------------------------------------------------
; _LivesSetCallbacks - Set all callbacks
;
; INPUT:
;   &sys = system structure
;   &deathcb = death callback
;   &overcb = game over callback
;   &extracb = extra life callback
;-----------------------------------------------------------
        MACRO
&lab    _LivesSetCallbacks &sys,&deathcb,&overcb,&extracb
&lab    lda #<&deathcb
        sta &sys+LIVES_DEATHCB
        lda #>&deathcb
        sta &sys+LIVES_DEATHCB+2
        lda #<&overcb
        sta &sys+LIVES_OVERCB
        lda #>&overcb
        sta &sys+LIVES_OVERCB+2
        lda #<&extracb
        sta &sys+LIVES_EXTRACB
        lda #>&extracb
        sta &sys+LIVES_EXTRACB+2
        MEND

;-----------------------------------------------------------
; _LivesReset - Reset for new game
;
; INPUT:
;   &sys = system structure
;-----------------------------------------------------------
        MACRO
&lab    _LivesReset &sys
&lab    lda &sys+LIVES_START
        sta &sys+LIVES_CURRENT
        lda &sys+LIVES_MAXCONT
        sta &sys+LIVES_CONTINUES
        lda &sys+LIVES_EXSCORE
        sta &sys+LIVES_NEXTEXT
        lda &sys+LIVES_EXSCORE+2
        sta &sys+LIVES_NEXTEXT+2
        lda &sys+LIVES_FLAGS
        and #$FFFF-LIVESF_GAMEOVER
        sta &sys+LIVES_FLAGS
        MEND

;-----------------------------------------------------------
; _LivesSetInfinite - Enable/disable infinite lives
;
; INPUT:
;   &sys = system structure
;   A = 1=infinite, 0=normal
;-----------------------------------------------------------
        MACRO
&lab    _LivesSetInfinite &sys
&lab    cmp #0
        beq @lsi_off
        lda &sys+LIVES_FLAGS
        ora #LIVESF_INFINITE
        bra @lsi_store
@lsi_off
        lda &sys+LIVES_FLAGS
        and #$FFFF-LIVESF_INFINITE
@lsi_store
        sta &sys+LIVES_FLAGS
        MEND



