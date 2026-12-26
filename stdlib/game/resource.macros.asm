;-----------------------------------------------------------
; resource.macros.asm - Resource Management System
; Part of the Rosetta Standard Library
;
; Provides resource pool management:
; - Multiple resource types (mana, stamina, energy)
; - Regeneration over time
; - Spend/restore mechanics
; - Temporary modifiers
;-----------------------------------------------------------

;-----------------------------------------------------------
; RESOURCE POOL STRUCTURE
;
;   +0: Current value (word)
;   +2: Maximum value (word)
;   +4: Base maximum (word, before modifiers)
;   +6: Regen rate (word, 8.8 per frame)
;   +8: Regen delay (word, frames after use before regen)
;  +10: Current delay (word, countdown)
;  +12: Regen accumulator (word, 8.8 fractional)
;  +14: Flags (word)
;-----------------------------------------------------------

RSRC_CURRENT    equ 0
RSRC_MAX        equ 2
RSRC_BASEMAX    equ 4
RSRC_REGEN      equ 6
RSRC_DELAY      equ 8
RSRC_CURDELAY   equ 10
RSRC_ACCUM      equ 12
RSRC_FLAGS      equ 14
RSRC_SIZE       equ 16

; Resource flags
RSRCF_ACTIVE    equ $0001
RSRCF_PAUSED    equ $0002       ; Regen paused
RSRCF_DEPLETED  equ $0004       ; Currently at zero
RSRCF_FULL      equ $0008       ; Currently at max
RSRCF_NOOVER    equ $0010       ; Cannot exceed max

;-----------------------------------------------------------
; RESOURCE MODIFIER STRUCTURE
;
;   +0: Target pool index (word)
;   +2: Max bonus (word, signed)
;   +4: Regen bonus (word, 8.8 signed)
;   +6: Duration (word, frames, 0=permanent)
;   +8: Flags (word)
;-----------------------------------------------------------

RSRCMOD_POOL    equ 0
RSRCMOD_MAXBON  equ 2
RSRCMOD_REGBON  equ 4
RSRCMOD_DURATION equ 6
RSRCMOD_FLAGS   equ 8
RSRCMOD_SIZE    equ 10

; Modifier flags
RSRCMODF_ACTIVE equ $0001
RSRCMODF_PERCENT equ $0002      ; Bonus is percentage

;-----------------------------------------------------------
; RESOURCE MANAGER STRUCTURE
;
;   +0: Pools pointer (long)
;   +4: Pool count (word)
;   +6: Modifiers pointer (long)
;  +10: Max modifiers (word)
;  +12: Change callback (long)
;-----------------------------------------------------------

RSRCMGR_POOLS   equ 0
RSRCMGR_PCOUNT  equ 4
RSRCMGR_MODS    equ 6
RSRCMGR_MAXMOD  equ 10
RSRCMGR_CALLBACK equ 12
RSRCMGR_SIZE    equ 16

; Pool indices (common)
RSRC_HEALTH     equ 0
RSRC_MANA       equ 1
RSRC_STAMINA    equ 2
RSRC_ENERGY     equ 3

;-----------------------------------------------------------
; _ResourceMgrInit - Initialize resource manager
;
; INPUT:
;   &mgr = manager structure
;   &pools = pool array
;   &count = number of pools
;   &mods = modifier array
;   &maxmod = max modifiers
;-----------------------------------------------------------
        MACRO
&lab    _ResourceMgrInit &mgr,&pools,&count,&mods,&maxmod
&lab    lda #<&pools
        sta &mgr+RSRCMGR_POOLS
        lda #>&pools
        sta &mgr+RSRCMGR_POOLS+2
        lda #&count
        sta &mgr+RSRCMGR_PCOUNT
        lda #<&mods
        sta &mgr+RSRCMGR_MODS
        lda #>&mods
        sta &mgr+RSRCMGR_MODS+2
        lda #&maxmod
        sta &mgr+RSRCMGR_MAXMOD
        stz &mgr+RSRCMGR_CALLBACK
        stz &mgr+RSRCMGR_CALLBACK+2
        ; Clear pools
        lda #&count
        sta @rmi_cnt
        ldy #0
@rmi_ploop
        lda #0
        sta [&mgr+RSRCMGR_POOLS],y
        iny
        iny
        dec @rmi_cnt
        bne @rmi_ploop
        ; Clear modifiers
        lda #&maxmod
        sta @rmi_cnt
        ldy #RSRCMOD_FLAGS
@rmi_mloop
        lda #0
        sta [&mgr+RSRCMGR_MODS],y
        tya
        clc
        adc #RSRCMOD_SIZE
        tay
        dec @rmi_cnt
        bne @rmi_mloop
        bra @rmi_exit
@rmi_cnt ds 2
@rmi_exit
        MEND

;-----------------------------------------------------------
; _ResourcePoolInit - Initialize a resource pool
;
; INPUT:
;   &mgr = manager structure
;   A = pool index
;   X = maximum value
;   Y = regen rate (8.8)
;-----------------------------------------------------------
        MACRO
&lab    _ResourcePoolInit &mgr
&lab    sta @rpi_idx
        stx @rpi_max
        sty @rpi_regen
        ; Calculate offset
        lda @rpi_idx
        asl a                   ; *2
        sta @rpi_off
        asl a                   ; *4
        asl a                   ; *8
        asl a                   ; *16
        sec
        sbc @rpi_off            ; *16 - *2 = *14... wait, RSRC_SIZE=16
        ; Actually *16
        lda @rpi_idx
        asl a
        asl a
        asl a
        asl a
        tay
        ; Set values
        lda @rpi_max
        sta [&mgr+RSRCMGR_POOLS],y      ; Current = max
        iny
        iny
        sta [&mgr+RSRCMGR_POOLS],y      ; Max
        iny
        iny
        sta [&mgr+RSRCMGR_POOLS],y      ; Base max
        iny
        iny
        lda @rpi_regen
        sta [&mgr+RSRCMGR_POOLS],y      ; Regen rate
        iny
        iny
        lda #30                         ; Default 0.5s delay
        sta [&mgr+RSRCMGR_POOLS],y      ; Regen delay
        iny
        iny
        lda #0
        sta [&mgr+RSRCMGR_POOLS],y      ; Current delay
        iny
        iny
        sta [&mgr+RSRCMGR_POOLS],y      ; Accumulator
        iny
        iny
        lda #RSRCF_ACTIVE|RSRCF_FULL|RSRCF_NOOVER
        sta [&mgr+RSRCMGR_POOLS],y
        bra @rpi_exit
@rpi_idx ds 2
@rpi_max ds 2
@rpi_regen ds 2
@rpi_off ds 2
@rpi_exit
        MEND

;-----------------------------------------------------------
; _ResourceSpend - Spend resource from pool
;
; INPUT:
;   &mgr = manager structure
;   A = pool index
;   X = amount to spend
;
; OUTPUT:
;   C = set if successful (had enough)
;-----------------------------------------------------------
        MACRO
&lab    _ResourceSpend &mgr
&lab    sta @rs_idx
        stx @rs_amt
        ; Get pool offset
        lda @rs_idx
        asl a
        asl a
        asl a
        asl a
        sta @rs_off
        tay
        ; Check if enough
        lda [&mgr+RSRCMGR_POOLS],y
        cmp @rs_amt
        bcc @rs_fail
        ; Subtract
        sec
        sbc @rs_amt
        sta [&mgr+RSRCMGR_POOLS],y
        sta @rs_new
        ; Update flags
        ldy @rs_off
        tya
        clc
        adc #RSRC_FLAGS
        tay
        lda [&mgr+RSRCMGR_POOLS],y
        and #$FFFF-RSRCF_FULL
        sta @rs_flags
        lda @rs_new
        bne @rs_notdep
        lda @rs_flags
        ora #RSRCF_DEPLETED
        sta @rs_flags
@rs_notdep
        lda @rs_flags
        sta [&mgr+RSRCMGR_POOLS],y
        ; Set regen delay
        ldy @rs_off
        tya
        clc
        adc #RSRC_DELAY
        tay
        lda [&mgr+RSRCMGR_POOLS],y
        iny
        iny
        sta [&mgr+RSRCMGR_POOLS],y      ; Current delay = delay
        sec
        bra @rs_done
@rs_fail
        clc
@rs_done
        bra @rs_exit
@rs_idx ds 2
@rs_amt ds 2
@rs_off ds 2
@rs_new ds 2
@rs_flags ds 2
@rs_exit
        MEND

;-----------------------------------------------------------
; _ResourceRestore - Restore resource to pool
;
; INPUT:
;   &mgr = manager structure
;   A = pool index
;   X = amount to restore
;-----------------------------------------------------------
        MACRO
&lab    _ResourceRestore &mgr
&lab    sta @rr_idx
        stx @rr_amt
        ; Get pool offset
        lda @rr_idx
        asl a
        asl a
        asl a
        asl a
        sta @rr_off
        tay
        ; Get current and max
        lda [&mgr+RSRCMGR_POOLS],y
        clc
        adc @rr_amt
        sta @rr_new
        iny
        iny
        lda [&mgr+RSRCMGR_POOLS],y      ; Max
        sta @rr_max
        ; Check NOOVER flag
        ldy @rr_off
        tya
        clc
        adc #RSRC_FLAGS
        tay
        lda [&mgr+RSRCMGR_POOLS],y
        and #RSRCF_NOOVER
        beq @rr_store
        ; Cap at max
        lda @rr_new
        cmp @rr_max
        bcc @rr_store
        lda @rr_max
        sta @rr_new
@rr_store
        ldy @rr_off
        lda @rr_new
        sta [&mgr+RSRCMGR_POOLS],y
        ; Update flags
        tya
        clc
        adc #RSRC_FLAGS
        tay
        lda [&mgr+RSRCMGR_POOLS],y
        and #$FFFF-RSRCF_DEPLETED
        sta @rr_flags
        lda @rr_new
        cmp @rr_max
        bcc @rr_notfull
        lda @rr_flags
        ora #RSRCF_FULL
        sta @rr_flags
@rr_notfull
        lda @rr_flags
        sta [&mgr+RSRCMGR_POOLS],y
        bra @rr_exit
@rr_idx ds 2
@rr_amt ds 2
@rr_off ds 2
@rr_new ds 2
@rr_max ds 2
@rr_flags ds 2
@rr_exit
        MEND

;-----------------------------------------------------------
; _ResourceGet - Get current resource value
;
; INPUT:
;   &mgr = manager structure
;   A = pool index
;
; OUTPUT:
;   A = current value
;   X = maximum value
;-----------------------------------------------------------
        MACRO
&lab    _ResourceGet &mgr
&lab    asl a
        asl a
        asl a
        asl a
        tay
        lda [&mgr+RSRCMGR_POOLS],y
        sta @rg_cur
        iny
        iny
        lda [&mgr+RSRCMGR_POOLS],y
        tax
        lda @rg_cur
        bra @rg_exit
@rg_cur ds 2
@rg_exit
        MEND

;-----------------------------------------------------------
; _ResourceSetMax - Set maximum value
;
; INPUT:
;   &mgr = manager structure
;   A = pool index
;   X = new maximum
;-----------------------------------------------------------
        MACRO
&lab    _ResourceSetMax &mgr
&lab    sta @rsm_idx
        stx @rsm_max
        lda @rsm_idx
        asl a
        asl a
        asl a
        asl a
        tay
        iny
        iny
        lda @rsm_max
        sta [&mgr+RSRCMGR_POOLS],y      ; Max
        iny
        iny
        sta [&mgr+RSRCMGR_POOLS],y      ; Base max
        ; Cap current if needed
        ldy @rsm_idx
        tya
        asl a
        asl a
        asl a
        asl a
        tay
        lda [&mgr+RSRCMGR_POOLS],y
        cmp @rsm_max
        bcc @rsm_done
        lda @rsm_max
        sta [&mgr+RSRCMGR_POOLS],y
@rsm_done
        bra @rsm_exit
@rsm_idx ds 2
@rsm_max ds 2
@rsm_exit
        MEND

;-----------------------------------------------------------
; _ResourceIsDepleted - Check if pool is empty
;
; INPUT:
;   &mgr = manager structure
;   A = pool index
;
; OUTPUT:
;   Z = clear if depleted
;-----------------------------------------------------------
        MACRO
&lab    _ResourceIsDepleted &mgr
&lab    asl a
        asl a
        asl a
        asl a
        clc
        adc #RSRC_FLAGS
        tay
        lda [&mgr+RSRCMGR_POOLS],y
        and #RSRCF_DEPLETED
        MEND

;-----------------------------------------------------------
; _ResourceIsFull - Check if pool is full
;
; INPUT:
;   &mgr = manager structure
;   A = pool index
;
; OUTPUT:
;   Z = clear if full
;-----------------------------------------------------------
        MACRO
&lab    _ResourceIsFull &mgr
&lab    asl a
        asl a
        asl a
        asl a
        clc
        adc #RSRC_FLAGS
        tay
        lda [&mgr+RSRCMGR_POOLS],y
        and #RSRCF_FULL
        MEND

;-----------------------------------------------------------
; _ResourceAddMod - Add a modifier
;
; INPUT:
;   &mgr = manager structure
;   A = pool index
;   X = max bonus (signed)
;   Y = duration (0=permanent)
;
; OUTPUT:
;   A = modifier index ($FFFF if full)
;-----------------------------------------------------------
        MACRO
&lab    _ResourceAddMod &mgr
&lab    sta @ram_pool
        stx @ram_maxbon
        sty @ram_dur
        ; Find empty slot
        lda &mgr+RSRCMGR_MAXMOD
        sta @ram_cnt
        ldy #0
        ldx #0
@ram_find
        sty @ram_off
        tya
        clc
        adc #RSRCMOD_FLAGS
        tay
        lda [&mgr+RSRCMGR_MODS],y
        and #RSRCMODF_ACTIVE
        beq @ram_found
        ldy @ram_off
        tya
        clc
        adc #RSRCMOD_SIZE
        tay
        inx
        dec @ram_cnt
        bne @ram_find
        lda #$FFFF
        bra @ram_done
@ram_found
        stx @ram_idx
        ldy @ram_off
        lda @ram_pool
        sta [&mgr+RSRCMGR_MODS],y
        iny
        iny
        lda @ram_maxbon
        sta [&mgr+RSRCMGR_MODS],y
        iny
        iny
        lda #0                          ; No regen bonus
        sta [&mgr+RSRCMGR_MODS],y
        iny
        iny
        lda @ram_dur
        sta [&mgr+RSRCMGR_MODS],y
        iny
        iny
        lda #RSRCMODF_ACTIVE
        sta [&mgr+RSRCMGR_MODS],y
        ; Apply modifier to pool
        lda @ram_pool
        asl a
        asl a
        asl a
        asl a
        tay
        iny
        iny                             ; Max
        lda [&mgr+RSRCMGR_POOLS],y
        clc
        adc @ram_maxbon
        sta [&mgr+RSRCMGR_POOLS],y
        lda @ram_idx
@ram_done
        bra @ram_exit
@ram_pool ds 2
@ram_maxbon ds 2
@ram_dur ds 2
@ram_cnt ds 2
@ram_off ds 2
@ram_idx ds 2
@ram_exit
        MEND

;-----------------------------------------------------------
; _ResourceUpdate - Update all resources
;
; INPUT:
;   &mgr = manager structure
;
; Call once per frame.
;-----------------------------------------------------------
        MACRO
&lab    _ResourceUpdate &mgr
&lab    ; Update modifiers
        lda &mgr+RSRCMGR_MAXMOD
        sta @ru_mcnt
        ldy #0
@ru_mloop
        sty @ru_moff
        ; Check active
        tya
        clc
        adc #RSRCMOD_FLAGS
        tay
        lda [&mgr+RSRCMGR_MODS],y
        and #RSRCMODF_ACTIVE
        beq @ru_mnext
        ; Check duration
        ldy @ru_moff
        tya
        clc
        adc #RSRCMOD_DURATION
        tay
        lda [&mgr+RSRCMGR_MODS],y
        beq @ru_mnext            ; Permanent
        dec a
        sta [&mgr+RSRCMGR_MODS],y
        bne @ru_mnext
        ; Expired - remove
        ldy @ru_moff
        lda [&mgr+RSRCMGR_MODS],y       ; Pool index
        sta @ru_pool
        iny
        iny
        lda [&mgr+RSRCMGR_MODS],y       ; Max bonus
        sta @ru_bonus
        ; Remove from pool
        lda @ru_pool
        asl a
        asl a
        asl a
        asl a
        tay
        iny
        iny
        lda [&mgr+RSRCMGR_POOLS],y
        sec
        sbc @ru_bonus
        sta [&mgr+RSRCMGR_POOLS],y
        ; Clear modifier
        ldy @ru_moff
        tya
        clc
        adc #RSRCMOD_FLAGS
        tay
        lda #0
        sta [&mgr+RSRCMGR_MODS],y
@ru_mnext
        ldy @ru_moff
        tya
        clc
        adc #RSRCMOD_SIZE
        tay
        dec @ru_mcnt
        bne @ru_mloop
        ; Update pools (regeneration)
        lda &mgr+RSRCMGR_PCOUNT
        sta @ru_pcnt
        ldy #0
@ru_ploop
        sty @ru_poff
        ; Check active
        tya
        clc
        adc #RSRC_FLAGS
        tay
        lda [&mgr+RSRCMGR_POOLS],y
        and #RSRCF_ACTIVE
        beq @ru_pnext
        lda [&mgr+RSRCMGR_POOLS],y
        and #RSRCF_PAUSED|RSRCF_FULL
        bne @ru_pnext
        ; Check delay
        ldy @ru_poff
        tya
        clc
        adc #RSRC_CURDELAY
        tay
        lda [&mgr+RSRCMGR_POOLS],y
        beq @ru_regen
        dec a
        sta [&mgr+RSRCMGR_POOLS],y
        bra @ru_pnext
@ru_regen
        ; Apply regen
        ldy @ru_poff
        tya
        clc
        adc #RSRC_REGEN
        tay
        lda [&mgr+RSRCMGR_POOLS],y      ; Regen rate
        sta @ru_rate
        iny
        iny
        iny
        iny                             ; Skip delay, curdelay
        lda [&mgr+RSRCMGR_POOLS],y      ; Accumulator
        clc
        adc @ru_rate
        sta @ru_accum
        xba
        and #$00FF                      ; Whole part
        sta @ru_whole
        lda @ru_accum
        and #$00FF                      ; Fraction
        xba
        sta [&mgr+RSRCMGR_POOLS],y
        ; Add whole to current
        lda @ru_whole
        beq @ru_pnext
        ldy @ru_poff
        lda [&mgr+RSRCMGR_POOLS],y      ; Current
        clc
        adc @ru_whole
        sta @ru_new
        iny
        iny
        lda [&mgr+RSRCMGR_POOLS],y      ; Max
        cmp @ru_new
        bcs @ru_store
        sta @ru_new
        ; Set full flag
        ldy @ru_poff
        tya
        clc
        adc #RSRC_FLAGS
        tay
        lda [&mgr+RSRCMGR_POOLS],y
        ora #RSRCF_FULL
        sta [&mgr+RSRCMGR_POOLS],y
@ru_store
        ldy @ru_poff
        lda @ru_new
        sta [&mgr+RSRCMGR_POOLS],y
@ru_pnext
        ldy @ru_poff
        tya
        clc
        adc #RSRC_SIZE
        tay
        dec @ru_pcnt
        bne @ru_ploop
        bra @ru_exit
@ru_mcnt ds 2
@ru_moff ds 2
@ru_pool ds 2
@ru_bonus ds 2
@ru_pcnt ds 2
@ru_poff ds 2
@ru_rate ds 2
@ru_accum ds 2
@ru_whole ds 2
@ru_new ds 2
@ru_exit
        MEND



