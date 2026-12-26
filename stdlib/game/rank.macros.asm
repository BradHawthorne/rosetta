;-----------------------------------------------------------
; rank.macros.asm - Performance Ranking System
; Part of the Rosetta Standard Library
;
; Provides grade-based scoring:
; - Letter ranks (S, A, B, C, D, F)
; - Multiple criteria (score, time, accuracy)
; - Weighted scoring
; - Unlock thresholds
;-----------------------------------------------------------

;-----------------------------------------------------------
; RANK CRITERIA STRUCTURE
;
;   +0: Type (word)
;   +2: Weight (word, percentage out of 100)
;   +4: Current value (word)
;   +6: S threshold (word)
;   +8: A threshold (word)
;  +10: B threshold (word)
;  +12: C threshold (word)
;  +14: D threshold (word)
;-----------------------------------------------------------

RANKCRIT_TYPE   equ 0
RANKCRIT_WEIGHT equ 2
RANKCRIT_VALUE  equ 4
RANKCRIT_S      equ 6
RANKCRIT_A      equ 8
RANKCRIT_B      equ 10
RANKCRIT_C      equ 12
RANKCRIT_D      equ 14
RANKCRIT_SIZE   equ 16

; Criteria types
CRITT_SCORE     equ 0           ; Higher is better
CRITT_TIME      equ 1           ; Lower is better
CRITT_ACCURACY  equ 2           ; Higher is better (percentage)
CRITT_KILLS     equ 3           ; Higher is better
CRITT_DAMAGE    equ 4           ; Lower is better
CRITT_ITEMS     equ 5           ; Higher is better
CRITT_SECRETS   equ 6           ; Higher is better

; Rank values
RANK_S          equ 0
RANK_A          equ 1
RANK_B          equ 2
RANK_C          equ 3
RANK_D          equ 4
RANK_F          equ 5

;-----------------------------------------------------------
; RANK SYSTEM STRUCTURE
;
;   +0: Criteria pointer (long)
;   +4: Criteria count (word)
;   +6: Final rank (word)
;   +8: Final score (word, 0-100)
;  +10: Best rank (word)
;  +12: Flags (word)
;-----------------------------------------------------------

RANKSYS_CRIT    equ 0
RANKSYS_COUNT   equ 4
RANKSYS_RANK    equ 6
RANKSYS_SCORE   equ 8
RANKSYS_BEST    equ 10
RANKSYS_FLAGS   equ 12
RANKSYS_SIZE    equ 14

; Rank system flags
RANKF_ACTIVE    equ $0001
RANKF_CALCULATED equ $0002      ; Rank has been calculated
RANKF_NEWBEST   equ $0004       ; New best rank

;-----------------------------------------------------------
; _RankSysInit - Initialize ranking system
;
; INPUT:
;   &sys = system structure
;   &criteria = criteria array
;   &count = number of criteria
;-----------------------------------------------------------
        MACRO
&lab    _RankSysInit &sys,&criteria,&count
&lab    lda #<&criteria
        sta &sys+RANKSYS_CRIT
        lda #>&criteria
        sta &sys+RANKSYS_CRIT+2
        lda #&count
        sta &sys+RANKSYS_COUNT
        lda #RANK_F
        sta &sys+RANKSYS_RANK
        stz &sys+RANKSYS_SCORE
        sta &sys+RANKSYS_BEST   ; Best starts at F
        lda #RANKF_ACTIVE
        sta &sys+RANKSYS_FLAGS
        ; Clear criteria values
        lda #&count
        sta @rsi_cnt
        ldy #RANKCRIT_VALUE
@rsi_loop
        lda #0
        sta [&sys+RANKSYS_CRIT],y
        tya
        clc
        adc #RANKCRIT_SIZE
        tay
        dec @rsi_cnt
        bne @rsi_loop
        bra @rsi_exit
@rsi_cnt ds 2
@rsi_exit
        MEND

;-----------------------------------------------------------
; _RankSetCriteria - Configure a criterion
;
; INPUT:
;   &sys = system structure
;   A = criterion index
;   X = type
;   Y = weight (0-100)
;-----------------------------------------------------------
        MACRO
&lab    _RankSetCriteria &sys
&lab    sta @rsc_idx
        stx @rsc_type
        sty @rsc_weight
        ; Calculate offset
        lda @rsc_idx
        asl a                   ; *2
        sta @rsc_off
        asl a                   ; *4
        asl a                   ; *8
        asl a                   ; *16
        sec
        sbc @rsc_off            ; *16 - *2 = *14... no, RANKCRIT_SIZE=16
        lda @rsc_idx
        asl a
        asl a
        asl a
        asl a
        tay
        lda @rsc_type
        sta [&sys+RANKSYS_CRIT],y
        iny
        iny
        lda @rsc_weight
        sta [&sys+RANKSYS_CRIT],y
        bra @rsc_exit
@rsc_idx ds 2
@rsc_type ds 2
@rsc_weight ds 2
@rsc_off ds 2
@rsc_exit
        MEND

;-----------------------------------------------------------
; _RankSetThresholds - Set thresholds for a criterion
;
; INPUT:
;   &sys = system structure
;   A = criterion index
;   Stack: S, A, B, C, D thresholds (pushed in order)
;-----------------------------------------------------------
        MACRO
&lab    _RankSetThresholds &sys
&lab    sta @rst_idx
        ; Pop thresholds
        pla
        sta @rst_ret
        pla
        sta @rst_d
        pla
        sta @rst_c
        pla
        sta @rst_b
        pla
        sta @rst_a
        pla
        sta @rst_s
        lda @rst_ret
        pha
        ; Calculate offset
        lda @rst_idx
        asl a
        asl a
        asl a
        asl a
        clc
        adc #RANKCRIT_S
        tay
        lda @rst_s
        sta [&sys+RANKSYS_CRIT],y
        iny
        iny
        lda @rst_a
        sta [&sys+RANKSYS_CRIT],y
        iny
        iny
        lda @rst_b
        sta [&sys+RANKSYS_CRIT],y
        iny
        iny
        lda @rst_c
        sta [&sys+RANKSYS_CRIT],y
        iny
        iny
        lda @rst_d
        sta [&sys+RANKSYS_CRIT],y
        bra @rst_exit
@rst_idx ds 2
@rst_ret ds 2
@rst_s  ds 2
@rst_a  ds 2
@rst_b  ds 2
@rst_c  ds 2
@rst_d  ds 2
@rst_exit
        MEND

;-----------------------------------------------------------
; _RankSetValue - Set a criterion value
;
; INPUT:
;   &sys = system structure
;   A = criterion index
;   X = value
;-----------------------------------------------------------
        MACRO
&lab    _RankSetValue &sys
&lab    sta @rsv_idx
        stx @rsv_val
        lda @rsv_idx
        asl a
        asl a
        asl a
        asl a
        clc
        adc #RANKCRIT_VALUE
        tay
        lda @rsv_val
        sta [&sys+RANKSYS_CRIT],y
        bra @rsv_exit
@rsv_idx ds 2
@rsv_val ds 2
@rsv_exit
        MEND

;-----------------------------------------------------------
; _RankCalculate - Calculate final rank
;
; INPUT:
;   &sys = system structure
;
; OUTPUT:
;   A = rank (RANK_S to RANK_F)
;-----------------------------------------------------------
        MACRO
&lab    _RankCalculate &sys
&lab    stz @rc_total
        lda &sys+RANKSYS_COUNT
        sta @rc_cnt
        ldy #0
@rc_loop
        sty @rc_off
        ; Get type
        lda [&sys+RANKSYS_CRIT],y
        sta @rc_type
        iny
        iny
        ; Get weight
        lda [&sys+RANKSYS_CRIT],y
        sta @rc_weight
        iny
        iny
        ; Get value
        lda [&sys+RANKSYS_CRIT],y
        sta @rc_val
        iny
        iny
        ; Get thresholds
        lda [&sys+RANKSYS_CRIT],y
        sta @rc_s
        iny
        iny
        lda [&sys+RANKSYS_CRIT],y
        sta @rc_a
        iny
        iny
        lda [&sys+RANKSYS_CRIT],y
        sta @rc_b
        iny
        iny
        lda [&sys+RANKSYS_CRIT],y
        sta @rc_c
        iny
        iny
        lda [&sys+RANKSYS_CRIT],y
        sta @rc_d
        ; Determine grade for this criterion
        ; Check if lower is better (time, damage)
        lda @rc_type
        cmp #CRITT_TIME
        beq @rc_lower
        cmp #CRITT_DAMAGE
        beq @rc_lower
        ; Higher is better
        lda @rc_val
        cmp @rc_s
        bcs @rc_gs
        cmp @rc_a
        bcs @rc_ga
        cmp @rc_b
        bcs @rc_gb
        cmp @rc_c
        bcs @rc_gc
        cmp @rc_d
        bcs @rc_gd
        lda #0                  ; F = 0 points
        bra @rc_grade
@rc_lower
        ; Lower is better
        lda @rc_val
        cmp @rc_s
        bcc @rc_gs
        beq @rc_gs
        cmp @rc_a
        bcc @rc_ga
        beq @rc_ga
        cmp @rc_b
        bcc @rc_gb
        beq @rc_gb
        cmp @rc_c
        bcc @rc_gc
        beq @rc_gc
        cmp @rc_d
        bcc @rc_gd
        beq @rc_gd
        lda #0
        bra @rc_grade
@rc_gs  lda #100
        bra @rc_grade
@rc_ga  lda #80
        bra @rc_grade
@rc_gb  lda #60
        bra @rc_grade
@rc_gc  lda #40
        bra @rc_grade
@rc_gd  lda #20
@rc_grade
        ; Multiply by weight / 100
        ; Simplified: add (grade * weight) / 100
        sta @rc_grade
        ldx @rc_weight
        jsr @rc_mul
        clc
        adc @rc_total
        sta @rc_total
@rc_next
        ldy @rc_off
        tya
        clc
        adc #RANKCRIT_SIZE
        tay
        dec @rc_cnt
        bne @rc_loop
        ; Convert total to rank
        lda @rc_total
        sta &sys+RANKSYS_SCORE
        cmp #90
        bcs @rc_ranks
        cmp #75
        bcs @rc_ranka
        cmp #60
        bcs @rc_rankb
        cmp #40
        bcs @rc_rankc
        cmp #20
        bcs @rc_rankd
        lda #RANK_F
        bra @rc_store
@rc_ranks
        lda #RANK_S
        bra @rc_store
@rc_ranka
        lda #RANK_A
        bra @rc_store
@rc_rankb
        lda #RANK_B
        bra @rc_store
@rc_rankc
        lda #RANK_C
        bra @rc_store
@rc_rankd
        lda #RANK_D
@rc_store
        sta &sys+RANKSYS_RANK
        lda &sys+RANKSYS_FLAGS
        ora #RANKF_CALCULATED
        sta &sys+RANKSYS_FLAGS
        ; Check best
        lda &sys+RANKSYS_RANK
        cmp &sys+RANKSYS_BEST
        bcs @rc_nobest
        sta &sys+RANKSYS_BEST
        lda &sys+RANKSYS_FLAGS
        ora #RANKF_NEWBEST
        sta &sys+RANKSYS_FLAGS
@rc_nobest
        lda &sys+RANKSYS_RANK
        bra @rc_done
        ; Multiply @rc_grade * X / 100
@rc_mul sta @rc_m1
        stx @rc_m2
        stz @rc_prod
        ldx #8
@rc_mloop
        lsr @rc_m2
        bcc @rc_mnext
        lda @rc_prod
        clc
        adc @rc_m1
        sta @rc_prod
@rc_mnext
        asl @rc_m1
        dex
        bne @rc_mloop
        ; Divide by 100 (approximate: divide by 128)
        lda @rc_prod
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        rts
@rc_done
        bra @rc_exit
@rc_cnt ds 2
@rc_off ds 2
@rc_type ds 2
@rc_weight ds 2
@rc_val ds 2
@rc_s   ds 2
@rc_a   ds 2
@rc_b   ds 2
@rc_c   ds 2
@rc_d   ds 2
@rc_grade ds 2
@rc_total ds 2
@rc_m1  ds 2
@rc_m2  ds 2
@rc_prod ds 2
@rc_exit
        MEND

;-----------------------------------------------------------
; _RankGetRank - Get calculated rank
;
; INPUT:
;   &sys = system structure
;
; OUTPUT:
;   A = rank (RANK_S to RANK_F)
;-----------------------------------------------------------
        MACRO
&lab    _RankGetRank &sys
&lab    lda &sys+RANKSYS_RANK
        MEND

;-----------------------------------------------------------
; _RankGetScore - Get numerical score
;
; INPUT:
;   &sys = system structure
;
; OUTPUT:
;   A = score (0-100)
;-----------------------------------------------------------
        MACRO
&lab    _RankGetScore &sys
&lab    lda &sys+RANKSYS_SCORE
        MEND

;-----------------------------------------------------------
; _RankGetBest - Get best rank achieved
;
; INPUT:
;   &sys = system structure
;
; OUTPUT:
;   A = best rank
;-----------------------------------------------------------
        MACRO
&lab    _RankGetBest &sys
&lab    lda &sys+RANKSYS_BEST
        MEND

;-----------------------------------------------------------
; _RankIsNewBest - Check if this is a new best
;
; INPUT:
;   &sys = system structure
;
; OUTPUT:
;   Z = clear if new best
;-----------------------------------------------------------
        MACRO
&lab    _RankIsNewBest &sys
&lab    lda &sys+RANKSYS_FLAGS
        and #RANKF_NEWBEST
        MEND

;-----------------------------------------------------------
; _RankReset - Reset for new attempt
;
; INPUT:
;   &sys = system structure
;-----------------------------------------------------------
        MACRO
&lab    _RankReset &sys
&lab    lda #RANK_F
        sta &sys+RANKSYS_RANK
        stz &sys+RANKSYS_SCORE
        lda &sys+RANKSYS_FLAGS
        and #$FFFF-RANKF_CALCULATED-RANKF_NEWBEST
        sta &sys+RANKSYS_FLAGS
        ; Clear values
        lda &sys+RANKSYS_COUNT
        sta @rr_cnt
        ldy #RANKCRIT_VALUE
@rr_loop
        lda #0
        sta [&sys+RANKSYS_CRIT],y
        tya
        clc
        adc #RANKCRIT_SIZE
        tay
        dec @rr_cnt
        bne @rr_loop
        bra @rr_exit
@rr_cnt ds 2
@rr_exit
        MEND



