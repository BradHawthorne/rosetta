;-----------------------------------------------------------
; scoremult.macros.asm - Score Multiplier System
; Part of the Rosetta Standard Library
;
; Provides scoring with multipliers:
; - Chain/combo multipliers
; - Time-based decay
; - Bonus events
; - High score tracking
;-----------------------------------------------------------

;-----------------------------------------------------------
; SCORE SYSTEM STRUCTURE
;
;   +0: Current score (long)
;   +4: Display score (long, smoothly approaches current)
;   +8: Multiplier (word, 8.8, 1.0 = $0100)
;  +10: Max multiplier (word, 8.8)
;  +12: Chain count (word)
;  +14: Chain timer (word, frames until chain breaks)
;  +16: Chain window (word, frames per chain extension)
;  +18: Base points (word, last point value before mult)
;  +20: High score (long)
;  +24: Flags (word)
;-----------------------------------------------------------

SCRMLT_SCORE    equ 0
SCRMLT_DISPLAY  equ 4
SCRMLT_MULT     equ 8
SCRMLT_MAXMULT  equ 10
SCRMLT_CHAIN    equ 12
SCRMLT_TIMER    equ 14
SCRMLT_WINDOW   equ 16
SCRMLT_BASE     equ 18
SCRMLT_HIGH     equ 20
SCRMLT_FLAGS    equ 24
SCRMLT_SIZE     equ 26

; Score system flags
SCRMLTF_ACTIVE  equ $0001
SCRMLTF_PAUSED  equ $0002
SCRMLTF_NEWHIGH equ $0004       ; New high score achieved

;-----------------------------------------------------------
; _ScoreMultInit - Initialize score system
;
; INPUT:
;   &sys = system structure
;   &maxmult = maximum multiplier (8.8)
;   &window = chain window (frames)
;-----------------------------------------------------------
        MACRO
&lab    _ScoreMultInit &sys,&maxmult,&window
&lab    stz &sys+SCRMLT_SCORE
        stz &sys+SCRMLT_SCORE+2
        stz &sys+SCRMLT_DISPLAY
        stz &sys+SCRMLT_DISPLAY+2
        lda #$0100              ; 1.0 multiplier
        sta &sys+SCRMLT_MULT
        lda #&maxmult
        sta &sys+SCRMLT_MAXMULT
        stz &sys+SCRMLT_CHAIN
        stz &sys+SCRMLT_TIMER
        lda #&window
        sta &sys+SCRMLT_WINDOW
        stz &sys+SCRMLT_BASE
        stz &sys+SCRMLT_HIGH
        stz &sys+SCRMLT_HIGH+2
        lda #SCRMLTF_ACTIVE
        sta &sys+SCRMLT_FLAGS
        MEND

;-----------------------------------------------------------
; _ScoreAddPoints - Add points (applies multiplier)
;
; INPUT:
;   &sys = system structure
;   A = base points
;
; OUTPUT:
;   A = actual points added (after multiplier)
;-----------------------------------------------------------
        MACRO
&lab    _ScoreAddPoints &sys
&lab    sta @sap_base
        sta &sys+SCRMLT_BASE
        ; Apply multiplier: points * mult / 256
        lda &sys+SCRMLT_MULT
        sta @sap_mult
        ; 16x16 multiply (simplified)
        lda @sap_base
        sta @sap_prod
        stz @sap_prod+2
        ldx #8
@sap_mloop
        lsr @sap_mult
        bcc @sap_mnext
        lda @sap_prod+2
        clc
        adc @sap_base
        sta @sap_prod+2
@sap_mnext
        asl @sap_prod
        rol @sap_prod+2
        dex
        bne @sap_mloop
        ; Result in high word
        lda @sap_prod+2
        sta @sap_final
        ; Add to score
        clc
        adc &sys+SCRMLT_SCORE
        sta &sys+SCRMLT_SCORE
        lda &sys+SCRMLT_SCORE+2
        adc #0
        sta &sys+SCRMLT_SCORE+2
        ; Extend chain
        inc &sys+SCRMLT_CHAIN
        lda &sys+SCRMLT_WINDOW
        sta &sys+SCRMLT_TIMER
        ; Increase multiplier
        lda &sys+SCRMLT_MULT
        clc
        adc #$0010              ; +0.0625 per hit
        cmp &sys+SCRMLT_MAXMULT
        bcc @sap_storemult
        lda &sys+SCRMLT_MAXMULT
@sap_storemult
        sta &sys+SCRMLT_MULT
        ; Check high score
        lda &sys+SCRMLT_SCORE+2
        cmp &sys+SCRMLT_HIGH+2
        bcc @sap_nothigh
        bne @sap_newhigh
        lda &sys+SCRMLT_SCORE
        cmp &sys+SCRMLT_HIGH
        bcc @sap_nothigh
@sap_newhigh
        lda &sys+SCRMLT_SCORE
        sta &sys+SCRMLT_HIGH
        lda &sys+SCRMLT_SCORE+2
        sta &sys+SCRMLT_HIGH+2
        lda &sys+SCRMLT_FLAGS
        ora #SCRMLTF_NEWHIGH
        sta &sys+SCRMLT_FLAGS
@sap_nothigh
        lda @sap_final
        bra @sap_exit
@sap_base ds 2
@sap_mult ds 2
@sap_prod ds 4
@sap_final ds 2
@sap_exit
        MEND

;-----------------------------------------------------------
; _ScoreUpdate - Update score system
;
; INPUT:
;   &sys = system structure
;
; Call once per frame.
;-----------------------------------------------------------
        MACRO
&lab    _ScoreUpdate &sys
&lab    ; Check chain timer
        lda &sys+SCRMLT_TIMER
        beq @su_display
        dec a
        sta &sys+SCRMLT_TIMER
        bne @su_display
        ; Chain broken
        stz &sys+SCRMLT_CHAIN
        lda #$0100              ; Reset multiplier to 1.0
        sta &sys+SCRMLT_MULT
@su_display
        ; Smooth display score toward actual score
        lda &sys+SCRMLT_DISPLAY
        cmp &sys+SCRMLT_SCORE
        bne @su_approach
        lda &sys+SCRMLT_DISPLAY+2
        cmp &sys+SCRMLT_SCORE+2
        beq @su_done
@su_approach
        ; Add difference / 8
        lda &sys+SCRMLT_SCORE
        sec
        sbc &sys+SCRMLT_DISPLAY
        sta @su_diff
        lda &sys+SCRMLT_SCORE+2
        sbc &sys+SCRMLT_DISPLAY+2
        sta @su_diff+2
        ; Divide by 8
        lsr @su_diff+2
        ror @su_diff
        lsr @su_diff+2
        ror @su_diff
        lsr @su_diff+2
        ror @su_diff
        ; At least 1
        lda @su_diff
        ora @su_diff+2
        bne @su_add
        lda #1
        sta @su_diff
@su_add
        lda &sys+SCRMLT_DISPLAY
        clc
        adc @su_diff
        sta &sys+SCRMLT_DISPLAY
        lda &sys+SCRMLT_DISPLAY+2
        adc @su_diff+2
        sta &sys+SCRMLT_DISPLAY+2
@su_done
        bra @su_exit
@su_diff ds 4
@su_exit
        MEND

;-----------------------------------------------------------
; _ScoreGetDisplay - Get display score
;
; INPUT:
;   &sys = system structure
;
; OUTPUT:
;   A = low word
;   X = high word
;-----------------------------------------------------------
        MACRO
&lab    _ScoreGetDisplay &sys
&lab    ldx &sys+SCRMLT_DISPLAY+2
        lda &sys+SCRMLT_DISPLAY
        MEND

;-----------------------------------------------------------
; _ScoreGetMultiplier - Get current multiplier
;
; INPUT:
;   &sys = system structure
;
; OUTPUT:
;   A = multiplier (8.8)
;-----------------------------------------------------------
        MACRO
&lab    _ScoreGetMultiplier &sys
&lab    lda &sys+SCRMLT_MULT
        MEND

;-----------------------------------------------------------
; _ScoreGetChain - Get current chain
;
; INPUT:
;   &sys = system structure
;
; OUTPUT:
;   A = chain count
;-----------------------------------------------------------
        MACRO
&lab    _ScoreGetChain &sys
&lab    lda &sys+SCRMLT_CHAIN
        MEND

;-----------------------------------------------------------
; _ScoreGetHigh - Get high score
;
; INPUT:
;   &sys = system structure
;
; OUTPUT:
;   A = low word
;   X = high word
;-----------------------------------------------------------
        MACRO
&lab    _ScoreGetHigh &sys
&lab    ldx &sys+SCRMLT_HIGH+2
        lda &sys+SCRMLT_HIGH
        MEND

;-----------------------------------------------------------
; _ScoreSetHigh - Set high score
;
; INPUT:
;   &sys = system structure
;   A = low word
;   X = high word
;-----------------------------------------------------------
        MACRO
&lab    _ScoreSetHigh &sys
&lab    sta &sys+SCRMLT_HIGH
        stx &sys+SCRMLT_HIGH+2
        MEND

;-----------------------------------------------------------
; _ScoreReset - Reset score (keep high score)
;
; INPUT:
;   &sys = system structure
;-----------------------------------------------------------
        MACRO
&lab    _ScoreReset &sys
&lab    stz &sys+SCRMLT_SCORE
        stz &sys+SCRMLT_SCORE+2
        stz &sys+SCRMLT_DISPLAY
        stz &sys+SCRMLT_DISPLAY+2
        lda #$0100
        sta &sys+SCRMLT_MULT
        stz &sys+SCRMLT_CHAIN
        stz &sys+SCRMLT_TIMER
        lda &sys+SCRMLT_FLAGS
        and #$FFFF-SCRMLTF_NEWHIGH
        sta &sys+SCRMLT_FLAGS
        MEND

;-----------------------------------------------------------
; _ScoreBonus - Apply bonus multiplier
;
; INPUT:
;   &sys = system structure
;   A = bonus amount (8.8, added to multiplier)
;-----------------------------------------------------------
        MACRO
&lab    _ScoreBonus &sys
&lab    clc
        adc &sys+SCRMLT_MULT
        cmp &sys+SCRMLT_MAXMULT
        bcc @sb_store
        lda &sys+SCRMLT_MAXMULT
@sb_store
        sta &sys+SCRMLT_MULT
        MEND

;-----------------------------------------------------------
; _ScoreIsNewHigh - Check if new high score
;
; INPUT:
;   &sys = system structure
;
; OUTPUT:
;   Z = clear if new high
;-----------------------------------------------------------
        MACRO
&lab    _ScoreIsNewHigh &sys
&lab    lda &sys+SCRMLT_FLAGS
        and #SCRMLTF_NEWHIGH
        MEND



