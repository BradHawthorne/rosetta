;-----------------------------------------------------------
; aggro.macros.asm - Threat/Aggro System
; Part of the Rosetta Standard Library
;
; Provides threat management for AI:
; - Per-enemy threat tables
; - Threat generation and decay
; - Target selection by threat
; - Taunt and threat modifiers
;-----------------------------------------------------------

;-----------------------------------------------------------
; THREAT ENTRY STRUCTURE
;
;   +0: Target ID (word)
;   +2: Threat value (word)
;   +4: Timestamp (word, frame added)
;   +6: Flags (word)
;-----------------------------------------------------------

THREAT_TARGET   equ 0
THREAT_VALUE    equ 2
THREAT_TIME     equ 4
THREAT_FLAGS    equ 6
THREAT_SIZE     equ 8

; Threat flags
THREATF_ACTIVE  equ $0001
THREATF_TAUNTED equ $0002       ; Forced to attack this
THREATF_IMMUNE  equ $0004       ; Can't be targeted
THREATF_STICKY  equ $0008       ; Harder to lose aggro

;-----------------------------------------------------------
; AGGRO TABLE STRUCTURE (per enemy)
;
;   +0: Entries pointer (long)
;   +4: Max entries (word)
;   +6: Entry count (word)
;   +8: Current target (word, target ID)
;  +10: Decay rate (word, per frame)
;  +12: Switch threshold (word, % to switch)
;  +14: Taunt timer (word, frames remaining)
;  +16: Taunter ID (word)
;  +18: Flags (word)
;-----------------------------------------------------------

AGGRO_ENTRIES   equ 0
AGGRO_MAXENT    equ 4
AGGRO_COUNT     equ 6
AGGRO_TARGET    equ 8
AGGRO_DECAY     equ 10
AGGRO_SWITCH    equ 12
AGGRO_TAUNT     equ 14
AGGRO_TAUNTER   equ 16
AGGRO_FLAGS     equ 18
AGGRO_SIZE      equ 20

; Aggro flags
AGGROF_ACTIVE   equ $0001
AGGROF_TAUNTED  equ $0002       ; Currently taunted
AGGROF_RANDOM   equ $0004       ; Random target on tie

;-----------------------------------------------------------
; _AggroInit - Initialize aggro table
;
; INPUT:
;   &tbl = aggro table structure
;   &entries = threat entry array
;   &maxent = max entries
;-----------------------------------------------------------
        MACRO
&lab    _AggroInit &tbl,&entries,&maxent
&lab    lda #<&entries
        sta &tbl+AGGRO_ENTRIES
        lda #>&entries
        sta &tbl+AGGRO_ENTRIES+2
        lda #&maxent
        sta &tbl+AGGRO_MAXENT
        stz &tbl+AGGRO_COUNT
        lda #$FFFF
        sta &tbl+AGGRO_TARGET
        lda #1                  ; Default decay 1/frame
        sta &tbl+AGGRO_DECAY
        lda #110                ; 110% to switch (10% hysteresis)
        sta &tbl+AGGRO_SWITCH
        stz &tbl+AGGRO_TAUNT
        lda #$FFFF
        sta &tbl+AGGRO_TAUNTER
        lda #AGGROF_ACTIVE
        sta &tbl+AGGRO_FLAGS
        ; Clear entries
        lda #&maxent
        sta @ai_cnt
        ldy #THREAT_FLAGS
@ai_loop
        lda #0
        sta [&tbl+AGGRO_ENTRIES],y
        tya
        clc
        adc #THREAT_SIZE
        tay
        dec @ai_cnt
        bne @ai_loop
        bra @ai_exit
@ai_cnt ds 2
@ai_exit
        MEND

;-----------------------------------------------------------
; _AggroAddThreat - Add threat to a target
;
; INPUT:
;   &tbl = aggro table structure
;   A = target ID
;   X = threat amount
;-----------------------------------------------------------
        MACRO
&lab    _AggroAddThreat &tbl
&lab    sta @aat_id
        stx @aat_amt
        ; Find existing entry
        lda &tbl+AGGRO_COUNT
        beq @aat_new
        sta @aat_cnt
        ldy #0
@aat_find
        sty @aat_off
        lda [&tbl+AGGRO_ENTRIES],y
        cmp @aat_id
        beq @aat_found
        tya
        clc
        adc #THREAT_SIZE
        tay
        dec @aat_cnt
        bne @aat_find
        ; Not found, add new
@aat_new
        lda &tbl+AGGRO_COUNT
        cmp &tbl+AGGRO_MAXENT
        bcs @aat_done           ; Table full
        ; Find empty slot
        lda &tbl+AGGRO_MAXENT
        sta @aat_cnt
        ldy #THREAT_FLAGS
@aat_slot
        sty @aat_off
        lda [&tbl+AGGRO_ENTRIES],y
        and #THREATF_ACTIVE
        beq @aat_empty
        tya
        clc
        adc #THREAT_SIZE
        tay
        dec @aat_cnt
        bne @aat_slot
        bra @aat_done           ; No slot
@aat_empty
        ; Initialize entry
        ldy @aat_off
        dey
        dey
        dey
        dey
        dey
        dey                     ; Y = start of entry
        lda @aat_id
        sta [&tbl+AGGRO_ENTRIES],y
        iny
        iny
        lda @aat_amt
        sta [&tbl+AGGRO_ENTRIES],y
        iny
        iny
        lda #0                  ; Timestamp (could use frame counter)
        sta [&tbl+AGGRO_ENTRIES],y
        iny
        iny
        lda #THREATF_ACTIVE
        sta [&tbl+AGGRO_ENTRIES],y
        inc &tbl+AGGRO_COUNT
        bra @aat_update
@aat_found
        ; Add to existing
        tya
        clc
        adc #THREAT_VALUE
        tay
        lda [&tbl+AGGRO_ENTRIES],y
        clc
        adc @aat_amt
        bcc @aat_store
        lda #$FFFE              ; Cap at near-max
@aat_store
        sta [&tbl+AGGRO_ENTRIES],y
@aat_update
        ; Check if should switch target
        jsr @aat_eval
@aat_done
        bra @aat_exit
@aat_eval
        ; Find highest threat
        lda &tbl+AGGRO_COUNT
        beq @aat_evret
        sta @aat_cnt
        ldy #0
        lda #0
        sta @aat_best
        lda #$FFFF
        sta @aat_bestid
@aat_evloop
        sty @aat_off
        ; Check active
        tya
        clc
        adc #THREAT_FLAGS
        tay
        lda [&tbl+AGGRO_ENTRIES],y
        and #THREATF_ACTIVE
        beq @aat_evnext
        ; Check immune
        lda [&tbl+AGGRO_ENTRIES],y
        and #THREATF_IMMUNE
        bne @aat_evnext
        ; Get threat value
        ldy @aat_off
        iny
        iny
        lda [&tbl+AGGRO_ENTRIES],y
        cmp @aat_best
        bcc @aat_evnext
        sta @aat_best
        dey
        dey
        lda [&tbl+AGGRO_ENTRIES],y
        sta @aat_bestid
@aat_evnext
        ldy @aat_off
        tya
        clc
        adc #THREAT_SIZE
        tay
        dec @aat_cnt
        bne @aat_evloop
        ; Check switch threshold
        lda &tbl+AGGRO_TARGET
        cmp #$FFFF
        beq @aat_settar         ; No current target
        cmp @aat_bestid
        beq @aat_evret          ; Same target
        ; Need threshold check (simplified)
        lda @aat_bestid
        sta &tbl+AGGRO_TARGET
@aat_evret
        rts
@aat_settar
        lda @aat_bestid
        sta &tbl+AGGRO_TARGET
        rts
@aat_exit
        bra @aat_end
@aat_id ds 2
@aat_amt ds 2
@aat_cnt ds 2
@aat_off ds 2
@aat_best ds 2
@aat_bestid ds 2
@aat_end
        MEND

;-----------------------------------------------------------
; _AggroUpdate - Update aggro (call per frame)
;
; INPUT:
;   &tbl = aggro table structure
;
; Decays threat and removes dead entries.
;-----------------------------------------------------------
        MACRO
&lab    _AggroUpdate &tbl
&lab    ; Update taunt timer
        lda &tbl+AGGRO_TAUNT
        beq @au_decay
        dec a
        sta &tbl+AGGRO_TAUNT
        bne @au_done
        ; Taunt expired
        lda &tbl+AGGRO_FLAGS
        and #$FFFF-AGGROF_TAUNTED
        sta &tbl+AGGRO_FLAGS
        lda #$FFFF
        sta &tbl+AGGRO_TAUNTER
@au_decay
        ; Decay all entries
        lda &tbl+AGGRO_MAXENT
        sta @au_cnt
        ldy #0
@au_loop
        sty @au_off
        ; Check active
        tya
        clc
        adc #THREAT_FLAGS
        tay
        lda [&tbl+AGGRO_ENTRIES],y
        and #THREATF_ACTIVE
        beq @au_next
        ; Decay threat
        ldy @au_off
        iny
        iny
        lda [&tbl+AGGRO_ENTRIES],y
        sec
        sbc &tbl+AGGRO_DECAY
        bcs @au_store
        ; Remove entry
        lda #0
@au_store
        sta [&tbl+AGGRO_ENTRIES],y
        bne @au_next
        ; Threat reached 0, deactivate
        ldy @au_off
        tya
        clc
        adc #THREAT_FLAGS
        tay
        lda #0
        sta [&tbl+AGGRO_ENTRIES],y
        dec &tbl+AGGRO_COUNT
@au_next
        ldy @au_off
        tya
        clc
        adc #THREAT_SIZE
        tay
        dec @au_cnt
        bne @au_loop
        ; Re-evaluate target
        lda &tbl+AGGRO_TARGET
        cmp #$FFFF
        beq @au_done
        ; Check if current target still valid
        ; (simplified - just keep it)
@au_done
        bra @au_exit
@au_cnt ds 2
@au_off ds 2
@au_exit
        MEND

;-----------------------------------------------------------
; _AggroTaunt - Force target for duration
;
; INPUT:
;   &tbl = aggro table structure
;   A = taunter ID
;   X = duration (frames)
;-----------------------------------------------------------
        MACRO
&lab    _AggroTaunt &tbl
&lab    sta &tbl+AGGRO_TAUNTER
        sta &tbl+AGGRO_TARGET
        stx &tbl+AGGRO_TAUNT
        lda &tbl+AGGRO_FLAGS
        ora #AGGROF_TAUNTED
        sta &tbl+AGGRO_FLAGS
        MEND

;-----------------------------------------------------------
; _AggroGetTarget - Get current target
;
; INPUT:
;   &tbl = aggro table structure
;
; OUTPUT:
;   A = target ID ($FFFF if none)
;-----------------------------------------------------------
        MACRO
&lab    _AggroGetTarget &tbl
&lab    ; Check taunt first
        lda &tbl+AGGRO_FLAGS
        and #AGGROF_TAUNTED
        beq @agt_normal
        lda &tbl+AGGRO_TAUNTER
        bra @agt_done
@agt_normal
        lda &tbl+AGGRO_TARGET
@agt_done
        MEND

;-----------------------------------------------------------
; _AggroClear - Clear all threat
;
; INPUT:
;   &tbl = aggro table structure
;-----------------------------------------------------------
        MACRO
&lab    _AggroClear &tbl
&lab    lda &tbl+AGGRO_MAXENT
        sta @ac_cnt
        ldy #THREAT_FLAGS
@ac_loop
        lda #0
        sta [&tbl+AGGRO_ENTRIES],y
        tya
        clc
        adc #THREAT_SIZE
        tay
        dec @ac_cnt
        bne @ac_loop
        stz &tbl+AGGRO_COUNT
        lda #$FFFF
        sta &tbl+AGGRO_TARGET
        stz &tbl+AGGRO_TAUNT
        lda #$FFFF
        sta &tbl+AGGRO_TAUNTER
        lda &tbl+AGGRO_FLAGS
        and #$FFFF-AGGROF_TAUNTED
        sta &tbl+AGGRO_FLAGS
        bra @ac_exit
@ac_cnt ds 2
@ac_exit
        MEND

;-----------------------------------------------------------
; _AggroGetThreat - Get threat for target
;
; INPUT:
;   &tbl = aggro table structure
;   A = target ID
;
; OUTPUT:
;   A = threat value (0 if not found)
;-----------------------------------------------------------
        MACRO
&lab    _AggroGetThreat &tbl
&lab    sta @agt2_id
        lda &tbl+AGGRO_COUNT
        beq @agt2_zero
        sta @agt2_cnt
        ldy #0
@agt2_loop
        sty @agt2_off
        lda [&tbl+AGGRO_ENTRIES],y
        cmp @agt2_id
        bne @agt2_next
        ; Check active
        tya
        clc
        adc #THREAT_FLAGS
        tay
        lda [&tbl+AGGRO_ENTRIES],y
        and #THREATF_ACTIVE
        beq @agt2_next
        ; Found it
        ldy @agt2_off
        iny
        iny
        lda [&tbl+AGGRO_ENTRIES],y
        bra @agt2_done
@agt2_next
        ldy @agt2_off
        tya
        clc
        adc #THREAT_SIZE
        tay
        dec @agt2_cnt
        bne @agt2_loop
@agt2_zero
        lda #0
@agt2_done
        bra @agt2_exit
@agt2_id ds 2
@agt2_cnt ds 2
@agt2_off ds 2
@agt2_exit
        MEND

;-----------------------------------------------------------
; _AggroSetImmune - Set target immune flag
;
; INPUT:
;   &tbl = aggro table structure
;   A = target ID
;   X = 1=immune, 0=not
;-----------------------------------------------------------
        MACRO
&lab    _AggroSetImmune &tbl
&lab    sta @asi_id
        stx @asi_immune
        lda &tbl+AGGRO_COUNT
        beq @asi_done
        sta @asi_cnt
        ldy #0
@asi_loop
        sty @asi_off
        lda [&tbl+AGGRO_ENTRIES],y
        cmp @asi_id
        bne @asi_next
        ; Found, set flag
        tya
        clc
        adc #THREAT_FLAGS
        tay
        lda @asi_immune
        beq @asi_clear
        lda [&tbl+AGGRO_ENTRIES],y
        ora #THREATF_IMMUNE
        bra @asi_store
@asi_clear
        lda [&tbl+AGGRO_ENTRIES],y
        and #$FFFF-THREATF_IMMUNE
@asi_store
        sta [&tbl+AGGRO_ENTRIES],y
        bra @asi_done
@asi_next
        ldy @asi_off
        tya
        clc
        adc #THREAT_SIZE
        tay
        dec @asi_cnt
        bne @asi_loop
@asi_done
        bra @asi_exit
@asi_id ds 2
@asi_immune ds 2
@asi_cnt ds 2
@asi_off ds 2
@asi_exit
        MEND

;-----------------------------------------------------------
; _AggroRemoveTarget - Remove a target from table
;
; INPUT:
;   &tbl = aggro table structure
;   A = target ID to remove
;-----------------------------------------------------------
        MACRO
&lab    _AggroRemoveTarget &tbl
&lab    sta @art_id
        lda &tbl+AGGRO_COUNT
        beq @art_done
        sta @art_cnt
        ldy #0
@art_loop
        sty @art_off
        lda [&tbl+AGGRO_ENTRIES],y
        cmp @art_id
        bne @art_next
        ; Found, deactivate
        tya
        clc
        adc #THREAT_FLAGS
        tay
        lda #0
        sta [&tbl+AGGRO_ENTRIES],y
        dec &tbl+AGGRO_COUNT
        ; Check if was current target
        lda @art_id
        cmp &tbl+AGGRO_TARGET
        bne @art_done
        lda #$FFFF
        sta &tbl+AGGRO_TARGET
        bra @art_done
@art_next
        ldy @art_off
        tya
        clc
        adc #THREAT_SIZE
        tay
        dec @art_cnt
        bne @art_loop
@art_done
        bra @art_exit
@art_id ds 2
@art_cnt ds 2
@art_off ds 2
@art_exit
        MEND




