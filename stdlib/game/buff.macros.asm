;-----------------------------------------------------------
; buff.macros.asm - Buff/Modifier System
; Part of the Rosetta Standard Library
;
; Provides temporary stat modifications:
; - Timed buffs/debuffs
; - Stat multipliers
; - Stacking rules
; - Visual indicators
;-----------------------------------------------------------

;-----------------------------------------------------------
; BUFF DEFINITION STRUCTURE
;
;   +0: ID (word)
;   +2: Stat affected (word)
;   +4: Modifier type (word)
;   +6: Value (word, signed or 8.8)
;   +8: Base duration (word, frames)
;  +10: Max stacks (word)
;  +12: Flags (word)
;-----------------------------------------------------------

BUFFDEF_ID      equ 0
BUFFDEF_STAT    equ 2
BUFFDEF_MODTYPE equ 4
BUFFDEF_VALUE   equ 6
BUFFDEF_DURATION equ 8
BUFFDEF_MAXSTACK equ 10
BUFFDEF_FLAGS   equ 12
BUFFDEF_SIZE    equ 14

; Stats that can be modified
BSTAT_ATK       equ 0
BSTAT_DEF       equ 1
BSTAT_SPD       equ 2
BSTAT_CRIT      equ 3
BSTAT_HP        equ 4
BSTAT_MP        equ 5
BSTAT_HPREGEN   equ 6
BSTAT_MPREGEN   equ 7

; Modifier types
BMOD_ADD        equ 0           ; Add flat value
BMOD_PERCENT    equ 1           ; Multiply by (100+value)%
BMOD_SET        equ 2           ; Set to value

; Buff definition flags
BDEFFL_DEBUFF   equ $0001       ; Is a debuff
BDEFFL_HIDDEN   equ $0002       ; Don't show icon
BDEFFL_PERSIST  equ $0004       ; Survives death

;-----------------------------------------------------------
; ACTIVE BUFF STRUCTURE
;
;   +0: Definition index (word)
;   +2: Remaining duration (word)
;   +4: Current stacks (word)
;   +6: Source (word, who applied)
;   +8: Flags (word)
;-----------------------------------------------------------

ACTBUFF_DEF     equ 0
ACTBUFF_TIME    equ 2
ACTBUFF_STACKS  equ 4
ACTBUFF_SOURCE  equ 6
ACTBUFF_FLAGS   equ 8
ACTBUFF_SIZE    equ 10

; Active buff flags
ACTBUFFF_ACTIVE equ $0001

;-----------------------------------------------------------
; BUFF MANAGER STRUCTURE
;
;   +0: Definitions pointer (long)
;   +4: Definition count (word)
;   +6: Active buffs pointer (long)
;  +10: Max active (word)
;  +12: Stat modifiers (16 bytes, 8 stats * word)
;  +28: Apply callback (long)
;  +32: Expire callback (long)
;-----------------------------------------------------------

BUFFMGR_DEFS    equ 0
BUFFMGR_DEFCNT  equ 4
BUFFMGR_ACTIVE  equ 6
BUFFMGR_MAXACT  equ 10
BUFFMGR_STATS   equ 12
BUFFMGR_APPLYCB equ 28
BUFFMGR_EXPCB   equ 32
BUFFMGR_SIZE    equ 36

;-----------------------------------------------------------
; _BuffMgrInit - Initialize buff manager
;
; INPUT:
;   &mgr = manager structure
;   &defs = buff definitions array
;   &defcnt = number of definitions
;   &active = active buffs array
;   &maxact = max active buffs
;-----------------------------------------------------------
        MACRO
&lab    _BuffMgrInit &mgr,&defs,&defcnt,&active,&maxact
&lab    lda #<&defs
        sta &mgr+BUFFMGR_DEFS
        lda #>&defs
        sta &mgr+BUFFMGR_DEFS+2
        lda #&defcnt
        sta &mgr+BUFFMGR_DEFCNT
        lda #<&active
        sta &mgr+BUFFMGR_ACTIVE
        lda #>&active
        sta &mgr+BUFFMGR_ACTIVE+2
        lda #&maxact
        sta &mgr+BUFFMGR_MAXACT
        ; Clear stat modifiers
        ldx #0
@bmi_stat
        stz &mgr+BUFFMGR_STATS,x
        inx
        inx
        cpx #16
        bcc @bmi_stat
        stz &mgr+BUFFMGR_APPLYCB
        stz &mgr+BUFFMGR_APPLYCB+2
        stz &mgr+BUFFMGR_EXPCB
        stz &mgr+BUFFMGR_EXPCB+2
        ; Clear active buffs
        lda #&maxact
        sta @bmi_cnt
        ldy #ACTBUFF_FLAGS
@bmi_loop
        lda #0
        sta [&mgr+BUFFMGR_ACTIVE],y
        tya
        clc
        adc #ACTBUFF_SIZE
        tay
        dec @bmi_cnt
        bne @bmi_loop
        bra @bmi_exit
@bmi_cnt ds 2
@bmi_exit
        MEND

;-----------------------------------------------------------
; _BuffApply - Apply a buff
;
; INPUT:
;   &mgr = manager structure
;   A = buff definition ID
;   X = source entity (0 if none)
;
; OUTPUT:
;   C = set if applied
;-----------------------------------------------------------
        MACRO
&lab    _BuffApply &mgr
&lab    sta @ba_id
        stx @ba_src
        ; Find definition
        lda &mgr+BUFFMGR_DEFCNT
        sta @ba_cnt
        ldy #0
@ba_find
        sty @ba_doff
        lda [&mgr+BUFFMGR_DEFS],y
        cmp @ba_id
        beq @ba_found
        tya
        clc
        adc #BUFFDEF_SIZE
        tay
        dec @ba_cnt
        bne @ba_find
        ; Not found
        clc
        bra @ba_done
@ba_found
        ; Check if already active
        lda &mgr+BUFFMGR_MAXACT
        sta @ba_cnt
        ldy #0
@ba_active
        sty @ba_aoff
        ; Check active
        tya
        clc
        adc #ACTBUFF_FLAGS
        tay
        lda [&mgr+BUFFMGR_ACTIVE],y
        and #ACTBUFFF_ACTIVE
        beq @ba_anext
        ; Check if same buff
        ldy @ba_aoff
        lda [&mgr+BUFFMGR_ACTIVE],y
        cmp @ba_doff
        beq @ba_stack
@ba_anext
        ldy @ba_aoff
        tya
        clc
        adc #ACTBUFF_SIZE
        tay
        dec @ba_cnt
        bne @ba_active
        ; Not active - find empty slot
        lda &mgr+BUFFMGR_MAXACT
        sta @ba_cnt
        ldy #0
@ba_empty
        sty @ba_aoff
        tya
        clc
        adc #ACTBUFF_FLAGS
        tay
        lda [&mgr+BUFFMGR_ACTIVE],y
        and #ACTBUFFF_ACTIVE
        beq @ba_add
        ldy @ba_aoff
        tya
        clc
        adc #ACTBUFF_SIZE
        tay
        dec @ba_cnt
        bne @ba_empty
        ; No slot
        clc
        bra @ba_done
@ba_stack
        ; Stack existing buff
        ldy @ba_aoff
        tya
        clc
        adc #ACTBUFF_STACKS
        tay
        lda [&mgr+BUFFMGR_ACTIVE],y
        sta @ba_stacks
        ; Check max stacks
        ldy @ba_doff
        tya
        clc
        adc #BUFFDEF_MAXSTACK
        tay
        lda [&mgr+BUFFMGR_DEFS],y
        cmp @ba_stacks
        beq @ba_refresh         ; At max, just refresh
        bcc @ba_refresh
        ; Add stack
        ldy @ba_aoff
        tya
        clc
        adc #ACTBUFF_STACKS
        tay
        lda @ba_stacks
        inc a
        sta [&mgr+BUFFMGR_ACTIVE],y
@ba_refresh
        ; Refresh duration
        ldy @ba_doff
        tya
        clc
        adc #BUFFDEF_DURATION
        tay
        lda [&mgr+BUFFMGR_DEFS],y
        sta @ba_dur
        ldy @ba_aoff
        tya
        clc
        adc #ACTBUFF_TIME
        tay
        lda @ba_dur
        sta [&mgr+BUFFMGR_ACTIVE],y
        ; Recalculate
        jsr @ba_recalc
        sec
        bra @ba_done
@ba_add
        ; Add new buff
        ldy @ba_aoff
        lda @ba_doff
        sta [&mgr+BUFFMGR_ACTIVE],y
        iny
        iny
        ; Duration
        ldy @ba_doff
        tya
        clc
        adc #BUFFDEF_DURATION
        tay
        lda [&mgr+BUFFMGR_DEFS],y
        sta @ba_dur
        ldy @ba_aoff
        iny
        iny
        lda @ba_dur
        sta [&mgr+BUFFMGR_ACTIVE],y
        iny
        iny
        lda #1                  ; 1 stack
        sta [&mgr+BUFFMGR_ACTIVE],y
        iny
        iny
        lda @ba_src
        sta [&mgr+BUFFMGR_ACTIVE],y
        iny
        iny
        lda #ACTBUFFF_ACTIVE
        sta [&mgr+BUFFMGR_ACTIVE],y
        ; Recalculate
        jsr @ba_recalc
        sec
        bra @ba_done
        ; Recalculate stat modifiers
@ba_recalc
        ; Clear
        ldx #0
@ba_clr stz &mgr+BUFFMGR_STATS,x
        inx
        inx
        cpx #16
        bcc @ba_clr
        ; Sum all active
        lda &mgr+BUFFMGR_MAXACT
        sta @ba_rcnt
        ldy #0
@ba_rloop
        sty @ba_roff
        tya
        clc
        adc #ACTBUFF_FLAGS
        tay
        lda [&mgr+BUFFMGR_ACTIVE],y
        and #ACTBUFFF_ACTIVE
        beq @ba_rnext
        ; Get definition
        ldy @ba_roff
        lda [&mgr+BUFFMGR_ACTIVE],y     ; Def offset
        sta @ba_rdoff
        tya
        clc
        adc #ACTBUFF_STACKS
        tay
        lda [&mgr+BUFFMGR_ACTIVE],y
        sta @ba_rstacks
        ; Get stat and value
        ldy @ba_rdoff
        iny
        iny
        lda [&mgr+BUFFMGR_DEFS],y       ; Stat
        asl a
        sta @ba_rstat
        iny
        iny
        iny
        iny                             ; Skip mod type
        lda [&mgr+BUFFMGR_DEFS],y       ; Value
        ; Multiply by stacks
        ldx @ba_rstacks
@ba_rmul
        cpx #1
        beq @ba_radd
        clc
        adc @ba_rdoff                   ; Simplified: add value per stack
        dex
        bra @ba_rmul
@ba_radd
        ldx @ba_rstat
        clc
        adc &mgr+BUFFMGR_STATS,x
        sta &mgr+BUFFMGR_STATS,x
@ba_rnext
        ldy @ba_roff
        tya
        clc
        adc #ACTBUFF_SIZE
        tay
        dec @ba_rcnt
        bne @ba_rloop
        rts
@ba_done
        bra @ba_exit
@ba_id  ds 2
@ba_src ds 2
@ba_cnt ds 2
@ba_doff ds 2
@ba_aoff ds 2
@ba_stacks ds 2
@ba_dur ds 2
@ba_rcnt ds 2
@ba_roff ds 2
@ba_rdoff ds 2
@ba_rstacks ds 2
@ba_rstat ds 2
@ba_exit
        MEND

;-----------------------------------------------------------
; _BuffRemove - Remove a buff
;
; INPUT:
;   &mgr = manager structure
;   A = buff definition ID
;-----------------------------------------------------------
        MACRO
&lab    _BuffRemove &mgr
&lab    sta @br_id
        ; Find definition offset
        lda &mgr+BUFFMGR_DEFCNT
        sta @br_cnt
        ldy #0
@br_find
        sty @br_doff
        lda [&mgr+BUFFMGR_DEFS],y
        cmp @br_id
        beq @br_found
        tya
        clc
        adc #BUFFDEF_SIZE
        tay
        dec @br_cnt
        bne @br_find
        bra @br_done
@br_found
        ; Find active instance
        lda &mgr+BUFFMGR_MAXACT
        sta @br_cnt
        ldy #0
@br_active
        sty @br_aoff
        tya
        clc
        adc #ACTBUFF_FLAGS
        tay
        lda [&mgr+BUFFMGR_ACTIVE],y
        and #ACTBUFFF_ACTIVE
        beq @br_anext
        ldy @br_aoff
        lda [&mgr+BUFFMGR_ACTIVE],y
        cmp @br_doff
        bne @br_anext
        ; Found - remove
        tya
        clc
        adc #ACTBUFF_FLAGS
        tay
        lda #0
        sta [&mgr+BUFFMGR_ACTIVE],y
        bra @br_done
@br_anext
        ldy @br_aoff
        tya
        clc
        adc #ACTBUFF_SIZE
        tay
        dec @br_cnt
        bne @br_active
@br_done
        bra @br_exit
@br_id  ds 2
@br_cnt ds 2
@br_doff ds 2
@br_aoff ds 2
@br_exit
        MEND

;-----------------------------------------------------------
; _BuffUpdate - Update all buffs
;
; INPUT:
;   &mgr = manager structure
;
; Call once per frame.
;-----------------------------------------------------------
        MACRO
&lab    _BuffUpdate &mgr
&lab    lda #0
        sta @bu_changed
        lda &mgr+BUFFMGR_MAXACT
        sta @bu_cnt
        ldy #0
@bu_loop
        sty @bu_off
        ; Check active
        tya
        clc
        adc #ACTBUFF_FLAGS
        tay
        lda [&mgr+BUFFMGR_ACTIVE],y
        and #ACTBUFFF_ACTIVE
        beq @bu_next
        ; Decrement duration
        ldy @bu_off
        tya
        clc
        adc #ACTBUFF_TIME
        tay
        lda [&mgr+BUFFMGR_ACTIVE],y
        beq @bu_next            ; Already expired (shouldn't happen)
        dec a
        sta [&mgr+BUFFMGR_ACTIVE],y
        bne @bu_next
        ; Expired
        ldy @bu_off
        tya
        clc
        adc #ACTBUFF_FLAGS
        tay
        lda #0
        sta [&mgr+BUFFMGR_ACTIVE],y
        lda #1
        sta @bu_changed
@bu_next
        ldy @bu_off
        tya
        clc
        adc #ACTBUFF_SIZE
        tay
        dec @bu_cnt
        bne @bu_loop
        ; Recalculate if changed
        lda @bu_changed
        beq @bu_done
        jsr @bu_recalc
@bu_done
        bra @bu_exit
        ; Recalculate stat modifiers
@bu_recalc
        ; Clear
        ldx #0
@bu_clr stz &mgr+BUFFMGR_STATS,x
        inx
        inx
        cpx #16
        bcc @bu_clr
        ; Sum all active
        lda &mgr+BUFFMGR_MAXACT
        sta @bu_rcnt
        ldy #0
@bu_rloop
        sty @bu_roff
        tya
        clc
        adc #ACTBUFF_FLAGS
        tay
        lda [&mgr+BUFFMGR_ACTIVE],y
        and #ACTBUFFF_ACTIVE
        beq @bu_rnext
        ; Get definition
        ldy @bu_roff
        lda [&mgr+BUFFMGR_ACTIVE],y     ; Def offset
        sta @bu_rdoff
        tya
        clc
        adc #ACTBUFF_STACKS
        tay
        lda [&mgr+BUFFMGR_ACTIVE],y
        sta @bu_rstacks
        ; Get stat and value
        ldy @bu_rdoff
        iny
        iny
        lda [&mgr+BUFFMGR_DEFS],y       ; Stat
        asl a
        sta @bu_rstat
        iny
        iny
        iny
        iny                             ; Skip mod type
        lda [&mgr+BUFFMGR_DEFS],y       ; Value
        ; Multiply by stacks
        ldx @bu_rstacks
@bu_rmul
        cpx #1
        beq @bu_radd
        clc
        adc @bu_rdoff                   ; Simplified: add value per stack
        dex
        bra @bu_rmul
@bu_radd
        ldx @bu_rstat
        clc
        adc &mgr+BUFFMGR_STATS,x
        sta &mgr+BUFFMGR_STATS,x
@bu_rnext
        ldy @bu_roff
        tya
        clc
        adc #ACTBUFF_SIZE
        tay
        dec @bu_rcnt
        bne @bu_rloop
        rts
@bu_cnt ds 2
@bu_off ds 2
@bu_changed ds 2
@bu_rcnt ds 2
@bu_roff ds 2
@bu_rdoff ds 2
@bu_rstacks ds 2
@bu_rstat ds 2
@bu_exit
        MEND

;-----------------------------------------------------------
; _BuffGetStatMod - Get stat modifier
;
; INPUT:
;   &mgr = manager structure
;   A = stat index (BSTAT_xxx)
;
; OUTPUT:
;   A = modifier value
;-----------------------------------------------------------
        MACRO
&lab    _BuffGetStatMod &mgr
&lab    asl a
        tax
        lda &mgr+BUFFMGR_STATS,x
        MEND

;-----------------------------------------------------------
; _BuffHas - Check if buff is active
;
; INPUT:
;   &mgr = manager structure
;   A = buff ID
;
; OUTPUT:
;   Z = clear if active
;   A = stacks if active, 0 if not
;-----------------------------------------------------------
        MACRO
&lab    _BuffHas &mgr
&lab    sta @bh_id
        ; Find definition offset
        lda &mgr+BUFFMGR_DEFCNT
        sta @bh_cnt
        ldy #0
@bh_find
        sty @bh_doff
        lda [&mgr+BUFFMGR_DEFS],y
        cmp @bh_id
        beq @bh_found
        tya
        clc
        adc #BUFFDEF_SIZE
        tay
        dec @bh_cnt
        bne @bh_find
        lda #0
        bra @bh_done
@bh_found
        ; Find active
        lda &mgr+BUFFMGR_MAXACT
        sta @bh_cnt
        ldy #0
@bh_active
        sty @bh_aoff
        tya
        clc
        adc #ACTBUFF_FLAGS
        tay
        lda [&mgr+BUFFMGR_ACTIVE],y
        and #ACTBUFFF_ACTIVE
        beq @bh_anext
        ldy @bh_aoff
        lda [&mgr+BUFFMGR_ACTIVE],y
        cmp @bh_doff
        bne @bh_anext
        ; Found - return stacks
        tya
        clc
        adc #ACTBUFF_STACKS
        tay
        lda [&mgr+BUFFMGR_ACTIVE],y
        bra @bh_done
@bh_anext
        ldy @bh_aoff
        tya
        clc
        adc #ACTBUFF_SIZE
        tay
        dec @bh_cnt
        bne @bh_active
        lda #0
@bh_done
        bra @bh_exit
@bh_id  ds 2
@bh_cnt ds 2
@bh_doff ds 2
@bh_aoff ds 2
@bh_exit
        MEND

;-----------------------------------------------------------
; _BuffClearAll - Remove all buffs
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _BuffClearAll &mgr
&lab    lda &mgr+BUFFMGR_MAXACT
        sta @bca_cnt
        ldy #ACTBUFF_FLAGS
@bca_loop
        lda #0
        sta [&mgr+BUFFMGR_ACTIVE],y
        tya
        clc
        adc #ACTBUFF_SIZE
        tay
        dec @bca_cnt
        bne @bca_loop
        ; Clear stats
        ldx #0
@bca_stat
        stz &mgr+BUFFMGR_STATS,x
        inx
        inx
        cpx #16
        bcc @bca_stat
        bra @bca_exit
@bca_cnt ds 2
@bca_exit
        MEND



