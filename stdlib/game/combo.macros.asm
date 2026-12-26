;-----------------------------------------------------------
; combo.macros.asm - Combo System
; Part of the Rosetta Standard Library
;
; Provides fighting game combo mechanics:
; - Input sequence detection
; - Combo chains
; - Hit counter
; - Damage scaling
;-----------------------------------------------------------

;-----------------------------------------------------------
; COMBO INPUT STRUCTURE
;
;   +0: Input mask (word, button combination)
;   +2: Time window (word, frames to execute)
;   +4: Flags (word)
;-----------------------------------------------------------

CINPUT_MASK     equ 0
CINPUT_WINDOW   equ 2
CINPUT_FLAGS    equ 4
CINPUT_SIZE     equ 6

; Input flags
CINPUTF_HOLD    equ $0001       ; Must hold (not just press)
CINPUTF_ANY     equ $0002       ; Any of the buttons
CINPUTF_CHARGE  equ $0004       ; Charge input (hold then release)

;-----------------------------------------------------------
; COMBO DEFINITION STRUCTURE
;
;   +0: Input sequence pointer (long)
;   +2: Input count (word)
;   +4: Result action (word)
;   +6: Priority (word, higher wins ties)
;   +8: Flags (word)
;-----------------------------------------------------------

COMBO_INPUTS    equ 0
COMBO_COUNT     equ 4
COMBO_ACTION    equ 6
COMBO_PRIO      equ 8
COMBO_FLAGS     equ 10
COMBO_SIZE      equ 12

; Combo flags
COMBOF_GROUND   equ $0001       ; Ground only
COMBOF_AIR      equ $0002       ; Air only
COMBOF_CANCEL   equ $0004       ; Can cancel into

;-----------------------------------------------------------
; HIT COMBO STRUCTURE (tracking current combo)
;
;   +0: Hit count (word)
;   +2: Total damage (word)
;   +4: Timer (word, frames until combo drops)
;   +6: Best combo (word, highest this match)
;   +8: Damage scale (word, 8.8, starts 1.0)
;  +10: Flags (word)
;-----------------------------------------------------------

HITCOMBO_HITS   equ 0
HITCOMBO_DMG    equ 2
HITCOMBO_TIMER  equ 4
HITCOMBO_BEST   equ 6
HITCOMBO_SCALE  equ 8
HITCOMBO_FLAGS  equ 10
HITCOMBO_SIZE   equ 12

; Hit combo flags
HITCOMBOF_ACTIVE equ $0001
HITCOMBOF_WALL  equ $0002       ; Wall bounce used
HITCOMBOF_GROUND equ $0004      ; Ground bounce used

;-----------------------------------------------------------
; COMBO SYSTEM STRUCTURE
;
;   +0: Input history pointer (long)
;   +4: History size (word)
;   +6: History index (word)
;   +8: Combos pointer (long)
;  +12: Combo count (word)
;  +14: Current input (word)
;  +16: Previous input (word)
;  +18: Input timer (word)
;  +20: Hit combo (12 bytes)
;  +32: Flags (word)
;-----------------------------------------------------------

COMBOSYS_HIST   equ 0
COMBOSYS_HSIZE  equ 4
COMBOSYS_HIDX   equ 6
COMBOSYS_COMBOS equ 8
COMBOSYS_CCOUNT equ 12
COMBOSYS_INPUT  equ 14
COMBOSYS_PREV   equ 16
COMBOSYS_TIMER  equ 18
COMBOSYS_HIT    equ 20
COMBOSYS_FLAGS  equ 32
COMBOSYS_SIZE   equ 34

;-----------------------------------------------------------
; _ComboSysInit - Initialize combo system
;
; INPUT:
;   &sys = system structure
;   &history = input history buffer (words)
;   &hsize = history size
;   &combos = combo definition array
;   &count = number of combos
;-----------------------------------------------------------
        MACRO
&lab    _ComboSysInit &sys,&history,&hsize,&combos,&count
&lab    lda #<&history
        sta &sys+COMBOSYS_HIST
        lda #>&history
        sta &sys+COMBOSYS_HIST+2
        lda #&hsize
        sta &sys+COMBOSYS_HSIZE
        stz &sys+COMBOSYS_HIDX
        lda #<&combos
        sta &sys+COMBOSYS_COMBOS
        lda #>&combos
        sta &sys+COMBOSYS_COMBOS+2
        lda #&count
        sta &sys+COMBOSYS_CCOUNT
        stz &sys+COMBOSYS_INPUT
        stz &sys+COMBOSYS_PREV
        stz &sys+COMBOSYS_TIMER
        ; Clear hit combo
        stz &sys+COMBOSYS_HIT+HITCOMBO_HITS
        stz &sys+COMBOSYS_HIT+HITCOMBO_DMG
        stz &sys+COMBOSYS_HIT+HITCOMBO_TIMER
        stz &sys+COMBOSYS_HIT+HITCOMBO_BEST
        lda #$0100              ; 1.0 scale
        sta &sys+COMBOSYS_HIT+HITCOMBO_SCALE
        stz &sys+COMBOSYS_HIT+HITCOMBO_FLAGS
        stz &sys+COMBOSYS_FLAGS
        ; Clear history
        lda #&hsize
        sta @csi_cnt
        ldy #0
@csi_loop
        lda #0
        sta [&sys+COMBOSYS_HIST],y
        iny
        iny
        dec @csi_cnt
        bne @csi_loop
        bra @csi_exit
@csi_cnt ds 2
@csi_exit
        MEND

;-----------------------------------------------------------
; _ComboInput - Process new input
;
; INPUT:
;   &sys = system structure
;   A = current input state (button mask)
;
; OUTPUT:
;   A = detected combo action ($FFFF if none)
;-----------------------------------------------------------
        MACRO
&lab    _ComboInput &sys
&lab    sta @ci_input
        ; Store in history
        lda &sys+COMBOSYS_HIDX
        asl a
        tay
        lda @ci_input
        sta [&sys+COMBOSYS_HIST],y
        ; Update index
        lda &sys+COMBOSYS_HIDX
        inc a
        cmp &sys+COMBOSYS_HSIZE
        bcc @ci_nwrap
        lda #0
@ci_nwrap
        sta &sys+COMBOSYS_HIDX
        ; Check for new presses
        lda &sys+COMBOSYS_INPUT
        sta &sys+COMBOSYS_PREV
        lda @ci_input
        sta &sys+COMBOSYS_INPUT
        ; Reset timer on new press
        eor &sys+COMBOSYS_PREV
        and @ci_input           ; New presses
        beq @ci_check
        lda #30                 ; Input window
        sta &sys+COMBOSYS_TIMER
@ci_check
        ; Check all combos
        lda #$FFFF
        sta @ci_best
        sta @ci_bestpri
        lda &sys+COMBOSYS_CCOUNT
        sta @ci_cnt
        ldy #0
@ci_cloop
        sty @ci_coff
        ; Get combo input sequence
        lda [&sys+COMBOSYS_COMBOS],y
        sta @ci_seq
        iny
        iny
        lda [&sys+COMBOSYS_COMBOS],y
        sta @ci_seq+2
        iny
        iny
        lda [&sys+COMBOSYS_COMBOS],y    ; Input count
        sta @ci_icnt
        iny
        iny
        lda [&sys+COMBOSYS_COMBOS],y    ; Action
        sta @ci_action
        iny
        iny
        lda [&sys+COMBOSYS_COMBOS],y    ; Priority
        sta @ci_prio
        ; Check sequence against history
        jsr @ci_match
        bcc @ci_cnext
        ; Match! Check priority
        lda @ci_prio
        cmp @ci_bestpri
        bcc @ci_cnext
        sta @ci_bestpri
        lda @ci_action
        sta @ci_best
@ci_cnext
        ldy @ci_coff
        tya
        clc
        adc #COMBO_SIZE
        tay
        dec @ci_cnt
        bne @ci_cloop
        lda @ci_best
        bra @ci_done
        ; Match subroutine
@ci_match
        ; Check if sequence matches recent history
        ; Simplified: just check if all inputs present
        lda @ci_icnt
        sta @ci_mcnt
        lda &sys+COMBOSYS_HIDX
        sta @ci_hidx
        ldx #0
@ci_mloop
        ; Get required input
        txa
        asl a
        tay
        lda [@ci_seq],y
        sta @ci_req
        ; Search backwards in history
        lda #8                  ; Look back 8 frames
        sta @ci_look
@ci_search
        lda @ci_hidx
        beq @ci_swrap
        dec a
        bra @ci_sget
@ci_swrap
        lda &sys+COMBOSYS_HSIZE
        dec a
@ci_sget
        sta @ci_hidx
        asl a
        tay
        lda [&sys+COMBOSYS_HIST],y
        and @ci_req
        cmp @ci_req
        beq @ci_mfound
        dec @ci_look
        bne @ci_search
        clc                     ; Not found
        rts
@ci_mfound
        inx
        dec @ci_mcnt
        bne @ci_mloop
        sec                     ; All found
        rts
@ci_done
        bra @ci_exit
@ci_input ds 2
@ci_cnt ds 2
@ci_coff ds 2
@ci_seq ds 4
@ci_icnt ds 2
@ci_action ds 2
@ci_prio ds 2
@ci_best ds 2
@ci_bestpri ds 2
@ci_mcnt ds 2
@ci_hidx ds 2
@ci_req ds 2
@ci_look ds 2
@ci_exit
        MEND

;-----------------------------------------------------------
; _ComboAddHit - Add a hit to current combo
;
; INPUT:
;   &sys = system structure
;   A = base damage
;
; OUTPUT:
;   A = scaled damage
;-----------------------------------------------------------
        MACRO
&lab    _ComboAddHit &sys
&lab    sta @cah_dmg
        ; Apply scaling
        ; scaled = base * scale / 256
        lda @cah_dmg
        ldx &sys+COMBOSYS_HIT+HITCOMBO_SCALE
        jsr @cah_mul
        sta @cah_scaled
        ; Minimum 1 damage
        cmp #0
        bne @cah_add
        lda #1
        sta @cah_scaled
@cah_add
        ; Add to combo
        lda &sys+COMBOSYS_HIT+HITCOMBO_HITS
        inc a
        sta &sys+COMBOSYS_HIT+HITCOMBO_HITS
        lda &sys+COMBOSYS_HIT+HITCOMBO_DMG
        clc
        adc @cah_scaled
        sta &sys+COMBOSYS_HIT+HITCOMBO_DMG
        ; Reset timer
        lda #60                 ; 1 second
        sta &sys+COMBOSYS_HIT+HITCOMBO_TIMER
        ; Set active
        lda &sys+COMBOSYS_HIT+HITCOMBO_FLAGS
        ora #HITCOMBOF_ACTIVE
        sta &sys+COMBOSYS_HIT+HITCOMBO_FLAGS
        ; Reduce scale (minimum 0.2)
        lda &sys+COMBOSYS_HIT+HITCOMBO_SCALE
        sec
        sbc #$0010              ; -0.0625 per hit
        cmp #$0033              ; ~0.2
        bcs @cah_store
        lda #$0033
@cah_store
        sta &sys+COMBOSYS_HIT+HITCOMBO_SCALE
        ; Check best
        lda &sys+COMBOSYS_HIT+HITCOMBO_HITS
        cmp &sys+COMBOSYS_HIT+HITCOMBO_BEST
        bcc @cah_ret
        sta &sys+COMBOSYS_HIT+HITCOMBO_BEST
@cah_ret
        lda @cah_scaled
        bra @cah_done
        ; Multiply subroutine (A * X >> 8)
@cah_mul
        stx @cah_mult
        sta @cah_base
        ; Simple multiply
        lda #0
        sta @cah_prod
        sta @cah_prod+2
        ldx #8
@cah_mloop
        lsr @cah_mult
        bcc @cah_mnext
        clc
        lda @cah_prod
        adc @cah_base
        sta @cah_prod
        lda @cah_prod+2
        adc #0
        sta @cah_prod+2
@cah_mnext
        asl @cah_base
        dex
        bne @cah_mloop
        lda @cah_prod+2         ; Get high byte
        rts
@cah_done
        bra @cah_exit
@cah_dmg ds 2
@cah_scaled ds 2
@cah_mult ds 2
@cah_base ds 2
@cah_prod ds 4
@cah_exit
        MEND

;-----------------------------------------------------------
; _ComboGetHits - Get current hit count
;
; INPUT:
;   &sys = system structure
;
; OUTPUT:
;   A = hit count
;-----------------------------------------------------------
        MACRO
&lab    _ComboGetHits &sys
&lab    lda &sys+COMBOSYS_HIT+HITCOMBO_HITS
        MEND

;-----------------------------------------------------------
; _ComboGetDamage - Get total combo damage
;
; INPUT:
;   &sys = system structure
;
; OUTPUT:
;   A = total damage
;-----------------------------------------------------------
        MACRO
&lab    _ComboGetDamage &sys
&lab    lda &sys+COMBOSYS_HIT+HITCOMBO_DMG
        MEND

;-----------------------------------------------------------
; _ComboGetBest - Get best combo this match
;
; INPUT:
;   &sys = system structure
;
; OUTPUT:
;   A = best hit count
;-----------------------------------------------------------
        MACRO
&lab    _ComboGetBest &sys
&lab    lda &sys+COMBOSYS_HIT+HITCOMBO_BEST
        MEND

;-----------------------------------------------------------
; _ComboDrop - Drop current combo (enemy escaped)
;
; INPUT:
;   &sys = system structure
;-----------------------------------------------------------
        MACRO
&lab    _ComboDrop &sys
&lab    stz &sys+COMBOSYS_HIT+HITCOMBO_HITS
        stz &sys+COMBOSYS_HIT+HITCOMBO_DMG
        stz &sys+COMBOSYS_HIT+HITCOMBO_TIMER
        lda #$0100              ; Reset scale to 1.0
        sta &sys+COMBOSYS_HIT+HITCOMBO_SCALE
        lda &sys+COMBOSYS_HIT+HITCOMBO_FLAGS
        and #$FFFF-HITCOMBOF_ACTIVE-HITCOMBOF_WALL-HITCOMBOF_GROUND
        sta &sys+COMBOSYS_HIT+HITCOMBO_FLAGS
        MEND

;-----------------------------------------------------------
; _ComboUpdate - Update combo system
;
; INPUT:
;   &sys = system structure
;
; Call once per frame.
;-----------------------------------------------------------
        MACRO
&lab    _ComboUpdate &sys
&lab    ; Decrement input timer
        lda &sys+COMBOSYS_TIMER
        beq @cu_hit
        dec a
        sta &sys+COMBOSYS_TIMER
@cu_hit
        ; Decrement hit combo timer
        lda &sys+COMBOSYS_HIT+HITCOMBO_TIMER
        beq @cu_done
        dec a
        sta &sys+COMBOSYS_HIT+HITCOMBO_TIMER
        bne @cu_done
        ; Timer expired, drop combo
        _ComboDrop &sys
@cu_done
        MEND

;-----------------------------------------------------------
; _ComboIsActive - Check if combo is active
;
; INPUT:
;   &sys = system structure
;
; OUTPUT:
;   Z = clear if active
;-----------------------------------------------------------
        MACRO
&lab    _ComboIsActive &sys
&lab    lda &sys+COMBOSYS_HIT+HITCOMBO_FLAGS
        and #HITCOMBOF_ACTIVE
        MEND

;-----------------------------------------------------------
; _ComboSetWallBounce - Mark wall bounce used
;
; INPUT:
;   &sys = system structure
;-----------------------------------------------------------
        MACRO
&lab    _ComboSetWallBounce &sys
&lab    lda &sys+COMBOSYS_HIT+HITCOMBO_FLAGS
        ora #HITCOMBOF_WALL
        sta &sys+COMBOSYS_HIT+HITCOMBO_FLAGS
        MEND

;-----------------------------------------------------------
; _ComboCanWallBounce - Check if wall bounce available
;
; INPUT:
;   &sys = system structure
;
; OUTPUT:
;   Z = set if can bounce
;-----------------------------------------------------------
        MACRO
&lab    _ComboCanWallBounce &sys
&lab    lda &sys+COMBOSYS_HIT+HITCOMBO_FLAGS
        and #HITCOMBOF_WALL
        MEND



