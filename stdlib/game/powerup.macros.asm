;-----------------------------------------------------------
; powerup.macros.asm - Power-up and Buff System
; Part of the Rosetta Standard Library
;
; Provides temporary effect management:
; - Timed buffs/debuffs
; - Stackable effects
; - Visual feedback timers
; - Effect expiration callbacks
;-----------------------------------------------------------

;-----------------------------------------------------------
; POWER-UP EFFECT STRUCTURE
;
;   +0: Effect type (word)
;   +2: Remaining duration (word, frames)
;   +4: Magnitude (word, effect strength)
;   +6: Flags (word)
;   +8: Source entity (word, who applied it)
;-----------------------------------------------------------

PWR_TYPE        equ 0
PWR_DURATION    equ 2
PWR_MAGNITUDE   equ 4
PWR_FLAGS       equ 6
PWR_SOURCE      equ 8
PWR_SIZE        equ 10

; Effect types
PWRTYPE_NONE    equ 0
PWRTYPE_SPEED   equ 1           ; Movement speed modifier
PWRTYPE_DAMAGE  equ 2           ; Damage multiplier
PWRTYPE_SHIELD  equ 3           ; Damage reduction
PWRTYPE_REGEN   equ 4           ; Health regeneration
PWRTYPE_INVULN  equ 5           ; Invulnerability
PWRTYPE_MAGNET  equ 6           ; Item attraction
PWRTYPE_DOUBLE  equ 7           ; Double score/coins
PWRTYPE_RAPID   equ 8           ; Rapid fire
PWRTYPE_MULTI   equ 9           ; Multi-shot
PWRTYPE_SLOW    equ 10          ; Slowdown (debuff)
PWRTYPE_POISON  equ 11          ; Damage over time (debuff)
PWRTYPE_FREEZE  equ 12          ; Cannot move (debuff)

; Effect flags
PWRF_ACTIVE     equ $0001
PWRF_BUFF       equ $0002       ; Positive effect
PWRF_DEBUFF     equ $0004       ; Negative effect
PWRF_STACKABLE  equ $0008       ; Can stack multiple times
PWRF_REFRESH    equ $0010       ; Reapplying refreshes duration
PWRF_BLINKING   equ $0020       ; Visual blink when expiring

; Blink threshold (frames before expiry to start blinking)
PWR_BLINK_THRESH equ 90         ; 1.5 seconds at 60fps

;-----------------------------------------------------------
; POWER-UP MANAGER STRUCTURE
;
;   +0: Effect array pointer (long)
;   +4: Max effects (word)
;   +6: Active count (word)
;   +8: Expire callback (long)
;-----------------------------------------------------------

PWRMGR_DATA     equ 0
PWRMGR_MAX      equ 4
PWRMGR_ACTIVE   equ 6
PWRMGR_EXPIRE   equ 8
PWRMGR_SIZE     equ 12

;-----------------------------------------------------------
; _PowerUpMgrInit - Initialize power-up manager
;
; INPUT:
;   &mgr = manager structure
;   &data = effect array
;   &max = maximum concurrent effects
;-----------------------------------------------------------
        MACRO
&lab    _PowerUpMgrInit &mgr,&data,&max
&lab    lda #<&data
        sta &mgr+PWRMGR_DATA
        lda #>&data
        sta &mgr+PWRMGR_DATA+2
        lda #&max
        sta &mgr+PWRMGR_MAX
        stz &mgr+PWRMGR_ACTIVE
        stz &mgr+PWRMGR_EXPIRE
        stz &mgr+PWRMGR_EXPIRE+2
        ; Clear all slots
        ldy #0
        lda #&max
        sta @pmi_cnt
@pmi_lp lda @pmi_cnt
        beq @pmi_done
        lda #PWRTYPE_NONE
        sta [&mgr+PWRMGR_DATA],y
        tya
        clc
        adc #PWR_SIZE
        tay
        dec @pmi_cnt
        bra @pmi_lp
@pmi_done
        bra @pmi_exit
@pmi_cnt ds 2
@pmi_exit
        MEND

;-----------------------------------------------------------
; _PowerUpSetExpireCallback - Set expiration callback
;
; INPUT:
;   &mgr = manager structure
;   &callback = callback address (A=effect type)
;-----------------------------------------------------------
        MACRO
&lab    _PowerUpSetExpireCallback &mgr,&callback
&lab    lda #<&callback
        sta &mgr+PWRMGR_EXPIRE
        lda #>&callback
        sta &mgr+PWRMGR_EXPIRE+2
        MEND

;-----------------------------------------------------------
; _PowerUpApply - Apply a power-up effect
;
; INPUT:
;   &mgr = manager structure
;   A = effect type
;   X = duration (frames)
;   Y = magnitude
;
; OUTPUT:
;   C = set if no slot available
;-----------------------------------------------------------
        MACRO
&lab    _PowerUpApply &mgr
&lab    sta @pua_type
        stx @pua_dur
        sty @pua_mag
        ; Check if effect exists and can refresh
        stz @pua_idx
        stz @pua_off
@pua_find
        lda @pua_idx
        cmp &mgr+PWRMGR_MAX
        bcs @pua_new
        ; Check this slot
        ldy @pua_off
        lda [&mgr+PWRMGR_DATA],y
        cmp @pua_type
        bne @pua_next
        ; Found same type - check refresh flag
        tya
        clc
        adc #PWR_FLAGS
        tay
        lda [&mgr+PWRMGR_DATA],y
        and #PWRF_REFRESH
        beq @pua_checkstack
        ; Refresh duration
        ldy @pua_off
        tya
        clc
        adc #PWR_DURATION
        tay
        lda @pua_dur
        sta [&mgr+PWRMGR_DATA],y
        clc
        bra @pua_done
@pua_checkstack
        ; Check if stackable
        ldy @pua_off
        tya
        clc
        adc #PWR_FLAGS
        tay
        lda [&mgr+PWRMGR_DATA],y
        and #PWRF_STACKABLE
        bne @pua_new            ; Allow stacking
        ; Not stackable, not refreshable - ignore
        clc
        bra @pua_done
@pua_next
        inc @pua_idx
        lda @pua_off
        clc
        adc #PWR_SIZE
        sta @pua_off
        bra @pua_find
@pua_new
        ; Find empty slot
        stz @pua_idx
        stz @pua_off
@pua_slot
        lda @pua_idx
        cmp &mgr+PWRMGR_MAX
        bcs @pua_full
        ldy @pua_off
        lda [&mgr+PWRMGR_DATA],y
        cmp #PWRTYPE_NONE
        beq @pua_gotslot
        inc @pua_idx
        lda @pua_off
        clc
        adc #PWR_SIZE
        sta @pua_off
        bra @pua_slot
@pua_gotslot
        ; Fill slot
        ldy @pua_off
        lda @pua_type
        sta [&mgr+PWRMGR_DATA],y
        tya
        clc
        adc #PWR_DURATION
        tay
        lda @pua_dur
        sta [&mgr+PWRMGR_DATA],y
        tya
        clc
        adc #PWR_MAGNITUDE-PWR_DURATION
        tay
        lda @pua_mag
        sta [&mgr+PWRMGR_DATA],y
        tya
        clc
        adc #PWR_FLAGS-PWR_MAGNITUDE
        tay
        lda #PWRF_ACTIVE+PWRF_BUFF+PWRF_REFRESH
        sta [&mgr+PWRMGR_DATA],y
        inc &mgr+PWRMGR_ACTIVE
        clc
        bra @pua_done
@pua_full
        sec
@pua_done
        bra @pua_exit
@pua_type ds 2
@pua_dur ds 2
@pua_mag ds 2
@pua_idx ds 2
@pua_off ds 2
@pua_exit
        MEND

;-----------------------------------------------------------
; _PowerUpMgrUpdate - Update all active effects
;
; INPUT:
;   &mgr = manager structure
;
; Decrements durations, removes expired effects.
;-----------------------------------------------------------
        MACRO
&lab    _PowerUpMgrUpdate &mgr
&lab    stz @pmu_idx
        stz @pmu_off
@pmu_lp lda @pmu_idx
        cmp &mgr+PWRMGR_MAX
        bcs @pmu_done
        ; Check if slot active
        ldy @pmu_off
        lda [&mgr+PWRMGR_DATA],y
        cmp #PWRTYPE_NONE
        beq @pmu_next
        sta @pmu_type
        ; Decrement duration
        tya
        clc
        adc #PWR_DURATION
        tay
        lda [&mgr+PWRMGR_DATA],y
        beq @pmu_expire
        dec a
        sta [&mgr+PWRMGR_DATA],y
        ; Check blink threshold
        cmp #PWR_BLINK_THRESH
        bcs @pmu_next
        ; Set blinking flag
        ldy @pmu_off
        tya
        clc
        adc #PWR_FLAGS
        tay
        lda [&mgr+PWRMGR_DATA],y
        ora #PWRF_BLINKING
        sta [&mgr+PWRMGR_DATA],y
        bra @pmu_next
@pmu_expire
        ; Effect expired - clear slot
        ldy @pmu_off
        lda #PWRTYPE_NONE
        sta [&mgr+PWRMGR_DATA],y
        dec &mgr+PWRMGR_ACTIVE
        ; Call expire callback
        lda &mgr+PWRMGR_EXPIRE+2
        ora &mgr+PWRMGR_EXPIRE
        beq @pmu_next
        lda @pmu_type
        jsr @pmu_call
        bra @pmu_next
@pmu_call
        jml [&mgr+PWRMGR_EXPIRE]
@pmu_next
        inc @pmu_idx
        lda @pmu_off
        clc
        adc #PWR_SIZE
        sta @pmu_off
        bra @pmu_lp
@pmu_done
        bra @pmu_exit
@pmu_idx ds 2
@pmu_off ds 2
@pmu_type ds 2
@pmu_exit
        MEND

;-----------------------------------------------------------
; _PowerUpHasEffect - Check if effect is active
;
; INPUT:
;   &mgr = manager structure
;   A = effect type
;
; OUTPUT:
;   A = magnitude if active, 0 if not
;-----------------------------------------------------------
        MACRO
&lab    _PowerUpHasEffect &mgr
&lab    sta @phe_type
        stz @phe_idx
        stz @phe_off
@phe_lp lda @phe_idx
        cmp &mgr+PWRMGR_MAX
        bcs @phe_no
        ldy @phe_off
        lda [&mgr+PWRMGR_DATA],y
        cmp @phe_type
        beq @phe_found
        inc @phe_idx
        lda @phe_off
        clc
        adc #PWR_SIZE
        sta @phe_off
        bra @phe_lp
@phe_found
        ; Return magnitude
        ldy @phe_off
        tya
        clc
        adc #PWR_MAGNITUDE
        tay
        lda [&mgr+PWRMGR_DATA],y
        bra @phe_done
@phe_no lda #0
@phe_done
        bra @phe_exit
@phe_type ds 2
@phe_idx ds 2
@phe_off ds 2
@phe_exit
        MEND

;-----------------------------------------------------------
; _PowerUpGetDuration - Get remaining duration of effect
;
; INPUT:
;   &mgr = manager structure
;   A = effect type
;
; OUTPUT:
;   A = frames remaining, 0 if not active
;-----------------------------------------------------------
        MACRO
&lab    _PowerUpGetDuration &mgr
&lab    sta @pgd_type
        stz @pgd_idx
        stz @pgd_off
@pgd_lp lda @pgd_idx
        cmp &mgr+PWRMGR_MAX
        bcs @pgd_no
        ldy @pgd_off
        lda [&mgr+PWRMGR_DATA],y
        cmp @pgd_type
        beq @pgd_found
        inc @pgd_idx
        lda @pgd_off
        clc
        adc #PWR_SIZE
        sta @pgd_off
        bra @pgd_lp
@pgd_found
        ; Return duration
        ldy @pgd_off
        tya
        clc
        adc #PWR_DURATION
        tay
        lda [&mgr+PWRMGR_DATA],y
        bra @pgd_done
@pgd_no lda #0
@pgd_done
        bra @pgd_exit
@pgd_type ds 2
@pgd_idx ds 2
@pgd_off ds 2
@pgd_exit
        MEND

;-----------------------------------------------------------
; _PowerUpRemove - Remove specific effect
;
; INPUT:
;   &mgr = manager structure
;   A = effect type to remove
;-----------------------------------------------------------
        MACRO
&lab    _PowerUpRemove &mgr
&lab    sta @pr_type
        stz @pr_idx
        stz @pr_off
@pr_lp  lda @pr_idx
        cmp &mgr+PWRMGR_MAX
        bcs @pr_done
        ldy @pr_off
        lda [&mgr+PWRMGR_DATA],y
        cmp @pr_type
        bne @pr_next
        ; Found - clear it
        lda #PWRTYPE_NONE
        sta [&mgr+PWRMGR_DATA],y
        dec &mgr+PWRMGR_ACTIVE
@pr_next
        inc @pr_idx
        lda @pr_off
        clc
        adc #PWR_SIZE
        sta @pr_off
        bra @pr_lp
@pr_done
        bra @pr_exit
@pr_type ds 2
@pr_idx ds 2
@pr_off ds 2
@pr_exit
        MEND

;-----------------------------------------------------------
; _PowerUpClearAll - Remove all effects
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _PowerUpClearAll &mgr
&lab    stz @pca_idx
        stz @pca_off
@pca_lp lda @pca_idx
        cmp &mgr+PWRMGR_MAX
        bcs @pca_done
        ldy @pca_off
        lda #PWRTYPE_NONE
        sta [&mgr+PWRMGR_DATA],y
        inc @pca_idx
        lda @pca_off
        clc
        adc #PWR_SIZE
        sta @pca_off
        bra @pca_lp
@pca_done
        stz &mgr+PWRMGR_ACTIVE
        bra @pca_exit
@pca_idx ds 2
@pca_off ds 2
@pca_exit
        MEND

;-----------------------------------------------------------
; _PowerUpIsBlinking - Check if effect should blink
;
; INPUT:
;   &mgr = manager structure
;   A = effect type
;
; OUTPUT:
;   A = 1 if blinking, 0 otherwise
;-----------------------------------------------------------
        MACRO
&lab    _PowerUpIsBlinking &mgr
&lab    sta @pib_type
        stz @pib_idx
        stz @pib_off
@pib_lp lda @pib_idx
        cmp &mgr+PWRMGR_MAX
        bcs @pib_no
        ldy @pib_off
        lda [&mgr+PWRMGR_DATA],y
        cmp @pib_type
        beq @pib_found
        inc @pib_idx
        lda @pib_off
        clc
        adc #PWR_SIZE
        sta @pib_off
        bra @pib_lp
@pib_found
        ; Check blinking flag
        ldy @pib_off
        tya
        clc
        adc #PWR_FLAGS
        tay
        lda [&mgr+PWRMGR_DATA],y
        and #PWRF_BLINKING
        beq @pib_no
        lda #1
        bra @pib_done
@pib_no lda #0
@pib_done
        bra @pib_exit
@pib_type ds 2
@pib_idx ds 2
@pib_off ds 2
@pib_exit
        MEND


