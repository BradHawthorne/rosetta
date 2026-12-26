;-----------------------------------------------------------
; statusfx.macros.asm - Status Effect System
; Part of the Rosetta Standard Library
;
; Provides status effects:
; - Damage over time (poison, burn)
; - Crowd control (stun, freeze, slow)
; - Stacking effects
; - Immunity system
;-----------------------------------------------------------

;-----------------------------------------------------------
; STATUS EFFECT STRUCTURE
;
;   +0: Type (word)
;   +2: Duration (word, frames remaining)
;   +4: Intensity (word, effect strength)
;   +6: Source (word, entity that applied)
;   +8: Flags (word)
;-----------------------------------------------------------

STATFX_TYPE     equ 0
STATFX_DURATION equ 2
STATFX_INTENSITY equ 4
STATFX_SOURCE   equ 6
STATFX_FLAGS    equ 8
STATFX_SIZE     equ 10

; Status effect types
STATFXT_POISON  equ 0           ; Damage over time
STATFXT_BURN    equ 1           ; Fire damage over time
STATFXT_BLEED   equ 2           ; Bleed damage
STATFXT_REGEN   equ 3           ; Heal over time
STATFXT_STUN    equ 4           ; Cannot act
STATFXT_FREEZE  equ 5           ; Cannot move
STATFXT_SLOW    equ 6           ; Reduced speed
STATFXT_HASTE   equ 7           ; Increased speed
STATFXT_WEAK    equ 8           ; Reduced damage
STATFXT_STRONG  equ 9           ; Increased damage
STATFXT_ARMOR   equ 10          ; Damage reduction
STATFXT_VULN    equ 11          ; Increased damage taken
STATFXT_INVIS   equ 12          ; Invisible
STATFXT_SILENCE equ 13          ; Cannot use skills

; Status flags
STATFXF_ACTIVE  equ $0001
STATFXF_STACK   equ $0002       ; Can stack multiple
STATFXF_REFRESH equ $0004       ; New application refreshes
STATFXF_PERM    equ $0008       ; Permanent (no duration)

;-----------------------------------------------------------
; STATUS CONTAINER STRUCTURE (per entity)
;
;   +0: Effects pointer (long)
;   +4: Max effects (word)
;   +6: Immunities (word, bitmask)
;   +8: Tick callback (long)
;-----------------------------------------------------------

STATCON_EFFECTS equ 0
STATCON_MAX     equ 4
STATCON_IMMUNE  equ 6
STATCON_TICKCB  equ 8
STATCON_SIZE    equ 12

;-----------------------------------------------------------
; _StatusContainerInit - Initialize status container
;
; INPUT:
;   &cont = container structure
;   &effects = effect array
;   &max = maximum effects
;-----------------------------------------------------------
        MACRO
&lab    _StatusContainerInit &cont,&effects,&max
&lab    lda #<&effects
        sta &cont+STATCON_EFFECTS
        lda #>&effects
        sta &cont+STATCON_EFFECTS+2
        lda #&max
        sta &cont+STATCON_MAX
        stz &cont+STATCON_IMMUNE
        stz &cont+STATCON_TICKCB
        stz &cont+STATCON_TICKCB+2
        ; Clear effects
        lda #&max
        sta @sci_cnt
        ldy #STATFX_FLAGS
@sci_loop
        lda #0
        sta [&cont+STATCON_EFFECTS],y
        tya
        clc
        adc #STATFX_SIZE
        tay
        dec @sci_cnt
        bne @sci_loop
        bra @sci_exit
@sci_cnt ds 2
@sci_exit
        MEND

;-----------------------------------------------------------
; _StatusApply - Apply a status effect
;
; INPUT:
;   &cont = container structure
;   A = effect type
;   X = duration (frames)
;   Y = intensity
;
; OUTPUT:
;   C = set if applied (not immune)
;-----------------------------------------------------------
        MACRO
&lab    _StatusApply &cont
&lab    sta @sa_type
        stx @sa_dur
        sty @sa_int
        ; Check immunity
        lda @sa_type
        cmp #16
        bcs @sa_find            ; Type >= 16, no immunity bit
        tax
        lda #1
@sa_ishift
        cpx #0
        beq @sa_ichk
        asl a
        dex
        bra @sa_ishift
@sa_ichk
        and &cont+STATCON_IMMUNE
        bne @sa_fail
@sa_find
        ; Check for existing same type
        lda &cont+STATCON_MAX
        sta @sa_cnt
        ldy #0
        ldx #0
@sa_floop
        sty @sa_off
        stx @sa_idx
        ; Check active
        tya
        clc
        adc #STATFX_FLAGS
        tay
        lda [&cont+STATCON_EFFECTS],y
        and #STATFXF_ACTIVE
        beq @sa_fnext
        ; Check type
        ldy @sa_off
        lda [&cont+STATCON_EFFECTS],y
        cmp @sa_type
        beq @sa_found
@sa_fnext
        ldy @sa_off
        tya
        clc
        adc #STATFX_SIZE
        tay
        ldx @sa_idx
        inx
        dec @sa_cnt
        bne @sa_floop
        ; Not found, find empty slot
        lda &cont+STATCON_MAX
        sta @sa_cnt
        ldy #0
        ldx #0
@sa_empty
        sty @sa_off
        stx @sa_idx
        tya
        clc
        adc #STATFX_FLAGS
        tay
        lda [&cont+STATCON_EFFECTS],y
        and #STATFXF_ACTIVE
        beq @sa_add
        ldy @sa_off
        tya
        clc
        adc #STATFX_SIZE
        tay
        ldx @sa_idx
        inx
        dec @sa_cnt
        bne @sa_empty
        ; No slot available
        bra @sa_fail
@sa_found
        ; Check if can refresh or stack
        ldy @sa_off
        tya
        clc
        adc #STATFX_FLAGS
        tay
        lda [&cont+STATCON_EFFECTS],y
        and #STATFXF_REFRESH
        beq @sa_chkstack
        ; Refresh duration
        ldy @sa_off
        tya
        clc
        adc #STATFX_DURATION
        tay
        lda @sa_dur
        sta [&cont+STATCON_EFFECTS],y
        sec
        bra @sa_done
@sa_chkstack
        ldy @sa_off
        tya
        clc
        adc #STATFX_FLAGS
        tay
        lda [&cont+STATCON_EFFECTS],y
        and #STATFXF_STACK
        beq @sa_fail            ; Can't stack, can't refresh
        ; Add to intensity
        ldy @sa_off
        tya
        clc
        adc #STATFX_INTENSITY
        tay
        lda [&cont+STATCON_EFFECTS],y
        clc
        adc @sa_int
        sta [&cont+STATCON_EFFECTS],y
        sec
        bra @sa_done
@sa_add
        ; Add new effect
        ldy @sa_off
        lda @sa_type
        sta [&cont+STATCON_EFFECTS],y
        iny
        iny
        lda @sa_dur
        sta [&cont+STATCON_EFFECTS],y
        iny
        iny
        lda @sa_int
        sta [&cont+STATCON_EFFECTS],y
        iny
        iny
        lda #0                          ; Source = 0
        sta [&cont+STATCON_EFFECTS],y
        iny
        iny
        lda #STATFXF_ACTIVE|STATFXF_REFRESH
        sta [&cont+STATCON_EFFECTS],y
        sec
        bra @sa_done
@sa_fail
        clc
@sa_done
        bra @sa_exit
@sa_type ds 2
@sa_dur ds 2
@sa_int ds 2
@sa_cnt ds 2
@sa_off ds 2
@sa_idx ds 2
@sa_exit
        MEND

;-----------------------------------------------------------
; _StatusRemove - Remove a status effect
;
; INPUT:
;   &cont = container structure
;   A = effect type to remove
;-----------------------------------------------------------
        MACRO
&lab    _StatusRemove &cont
&lab    sta @sr_type
        lda &cont+STATCON_MAX
        sta @sr_cnt
        ldy #0
@sr_loop
        sty @sr_off
        ; Check active and type
        tya
        clc
        adc #STATFX_FLAGS
        tay
        lda [&cont+STATCON_EFFECTS],y
        and #STATFXF_ACTIVE
        beq @sr_next
        ldy @sr_off
        lda [&cont+STATCON_EFFECTS],y
        cmp @sr_type
        bne @sr_next
        ; Remove it
        tya
        clc
        adc #STATFX_FLAGS
        tay
        lda #0
        sta [&cont+STATCON_EFFECTS],y
@sr_next
        ldy @sr_off
        tya
        clc
        adc #STATFX_SIZE
        tay
        dec @sr_cnt
        bne @sr_loop
        bra @sr_exit
@sr_type ds 2
@sr_cnt ds 2
@sr_off ds 2
@sr_exit
        MEND

;-----------------------------------------------------------
; _StatusHas - Check if has status effect
;
; INPUT:
;   &cont = container structure
;   A = effect type
;
; OUTPUT:
;   Z = clear if has effect
;   A = intensity if found, 0 if not
;-----------------------------------------------------------
        MACRO
&lab    _StatusHas &cont
&lab    sta @sh_type
        lda &cont+STATCON_MAX
        sta @sh_cnt
        ldy #0
@sh_loop
        sty @sh_off
        ; Check active
        tya
        clc
        adc #STATFX_FLAGS
        tay
        lda [&cont+STATCON_EFFECTS],y
        and #STATFXF_ACTIVE
        beq @sh_next
        ; Check type
        ldy @sh_off
        lda [&cont+STATCON_EFFECTS],y
        cmp @sh_type
        bne @sh_next
        ; Found - return intensity
        tya
        clc
        adc #STATFX_INTENSITY
        tay
        lda [&cont+STATCON_EFFECTS],y
        bra @sh_done
@sh_next
        ldy @sh_off
        tya
        clc
        adc #STATFX_SIZE
        tay
        dec @sh_cnt
        bne @sh_loop
        lda #0
@sh_done
        bra @sh_exit
@sh_type ds 2
@sh_cnt ds 2
@sh_off ds 2
@sh_exit
        MEND

;-----------------------------------------------------------
; _StatusSetImmunity - Set immunity to effect type
;
; INPUT:
;   &cont = container structure
;   A = effect type (0-15)
;   X = 1=immune, 0=not immune
;-----------------------------------------------------------
        MACRO
&lab    _StatusSetImmunity &cont
&lab    sta @ssi_type
        stx @ssi_set
        ; Create bitmask
        lda #1
        ldx @ssi_type
@ssi_shift
        cpx #0
        beq @ssi_apply
        asl a
        dex
        bra @ssi_shift
@ssi_apply
        sta @ssi_mask
        lda @ssi_set
        beq @ssi_clear
        lda &cont+STATCON_IMMUNE
        ora @ssi_mask
        bra @ssi_store
@ssi_clear
        lda @ssi_mask
        eor #$FFFF
        and &cont+STATCON_IMMUNE
@ssi_store
        sta &cont+STATCON_IMMUNE
        bra @ssi_exit
@ssi_type ds 2
@ssi_set ds 2
@ssi_mask ds 2
@ssi_exit
        MEND

;-----------------------------------------------------------
; _StatusClear - Clear all status effects
;
; INPUT:
;   &cont = container structure
;-----------------------------------------------------------
        MACRO
&lab    _StatusClear &cont
&lab    lda &cont+STATCON_MAX
        sta @sc_cnt
        ldy #STATFX_FLAGS
@sc_loop
        lda #0
        sta [&cont+STATCON_EFFECTS],y
        tya
        clc
        adc #STATFX_SIZE
        tay
        dec @sc_cnt
        bne @sc_loop
        bra @sc_exit
@sc_cnt ds 2
@sc_exit
        MEND

;-----------------------------------------------------------
; _StatusUpdate - Update all status effects
;
; INPUT:
;   &cont = container structure
;
; Call once per frame. Returns damage/heal amount if any.
;
; OUTPUT:
;   A = damage dealt (positive) or healed (negative)
;-----------------------------------------------------------
        MACRO
&lab    _StatusUpdate &cont
&lab    stz @su_dmg
        lda &cont+STATCON_MAX
        sta @su_cnt
        ldy #0
@su_loop
        sty @su_off
        ; Check active
        tya
        clc
        adc #STATFX_FLAGS
        tay
        lda [&cont+STATCON_EFFECTS],y
        and #STATFXF_ACTIVE
        beq @su_next
        ; Check permanent
        lda [&cont+STATCON_EFFECTS],y
        and #STATFXF_PERM
        bne @su_tick
        ; Decrement duration
        ldy @su_off
        tya
        clc
        adc #STATFX_DURATION
        tay
        lda [&cont+STATCON_EFFECTS],y
        beq @su_expire
        dec a
        sta [&cont+STATCON_EFFECTS],y
        beq @su_expire
@su_tick
        ; Process effect
        ldy @su_off
        lda [&cont+STATCON_EFFECTS],y   ; Type
        sta @su_type
        tya
        clc
        adc #STATFX_INTENSITY
        tay
        lda [&cont+STATCON_EFFECTS],y   ; Intensity
        sta @su_int
        ; Apply based on type
        lda @su_type
        cmp #STATFXT_POISON
        beq @su_dot
        cmp #STATFXT_BURN
        beq @su_dot
        cmp #STATFXT_BLEED
        beq @su_dot
        cmp #STATFXT_REGEN
        beq @su_hot
        bra @su_next
@su_dot
        ; Damage over time (every 30 frames)
        ; Simplified: always tick damage/4
        lda @su_int
        lsr a
        lsr a
        bne @su_adddmg
        lda #1
@su_adddmg
        clc
        adc @su_dmg
        sta @su_dmg
        bra @su_next
@su_hot
        ; Heal over time
        lda @su_int
        lsr a
        lsr a
        bne @su_addheal
        lda #1
@su_addheal
        eor #$FFFF
        inc a
        clc
        adc @su_dmg
        sta @su_dmg
        bra @su_next
@su_expire
        ; Remove effect
        ldy @su_off
        tya
        clc
        adc #STATFX_FLAGS
        tay
        lda #0
        sta [&cont+STATCON_EFFECTS],y
@su_next
        ldy @su_off
        tya
        clc
        adc #STATFX_SIZE
        tay
        dec @su_cnt
        bne @su_loop
        lda @su_dmg
        bra @su_exit
@su_cnt ds 2
@su_off ds 2
@su_type ds 2
@su_int ds 2
@su_dmg ds 2
@su_exit
        MEND

;-----------------------------------------------------------
; _StatusGetSpeedMod - Get speed modifier from effects
;
; INPUT:
;   &cont = container structure
;
; OUTPUT:
;   A = speed modifier (8.8, 1.0 = $0100 normal)
;-----------------------------------------------------------
        MACRO
&lab    _StatusGetSpeedMod &cont
&lab    lda #$0100              ; Start at 1.0
        sta @sgsm_mod
        ; Check for slow
        lda #STATFXT_SLOW
        _StatusHas &cont
        beq @sgsm_haste
        ; Reduce by intensity%
        sta @sgsm_int
        lda @sgsm_mod
        sec
        sbc @sgsm_int
        sta @sgsm_mod
@sgsm_haste
        ; Check for haste
        lda #STATFXT_HASTE
        _StatusHas &cont
        beq @sgsm_done
        ; Increase by intensity%
        clc
        adc @sgsm_mod
        sta @sgsm_mod
@sgsm_done
        lda @sgsm_mod
        bra @sgsm_exit
@sgsm_int ds 2
@sgsm_mod ds 2
@sgsm_exit
        MEND

;-----------------------------------------------------------
; _StatusIsStunned - Check if entity is stunned
;
; INPUT:
;   &cont = container structure
;
; OUTPUT:
;   Z = clear if stunned
;-----------------------------------------------------------
        MACRO
&lab    _StatusIsStunned &cont
&lab    lda #STATFXT_STUN
        _StatusHas &cont
        MEND

;-----------------------------------------------------------
; _StatusIsFrozen - Check if entity is frozen
;
; INPUT:
;   &cont = container structure
;
; OUTPUT:
;   Z = clear if frozen
;-----------------------------------------------------------
        MACRO
&lab    _StatusIsFrozen &cont
&lab    lda #STATFXT_FREEZE
        _StatusHas &cont
        MEND



