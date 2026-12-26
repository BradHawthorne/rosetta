;-----------------------------------------------------------
; targeting.macros.asm - Target Selection System
; Part of the Rosetta Standard Library
;
; Provides targeting mechanics:
; - Nearest target finding
; - Target lock-on
; - Priority-based selection
; - Range checking
;-----------------------------------------------------------

;-----------------------------------------------------------
; TARGET ENTRY STRUCTURE
;
;   +0: Entity ID (word)
;   +2: X position (word)
;   +4: Y position (word)
;   +6: Priority (word, higher = more important)
;   +8: Flags (word)
;-----------------------------------------------------------

TARG_ID         equ 0
TARG_X          equ 2
TARG_Y          equ 4
TARG_PRIO       equ 6
TARG_FLAGS      equ 8
TARG_SIZE       equ 10

; Target flags
TARGF_ACTIVE    equ $0001
TARGF_HOSTILE   equ $0002       ; Enemy target
TARGF_FRIENDLY  equ $0004       ; Ally target
TARGF_NEUTRAL   equ $0008       ; Neutral target
TARGF_INRANGE   equ $0010       ; Within attack range
TARGF_VISIBLE   equ $0020       ; In line of sight
TARGF_LOCKED    equ $0040       ; Currently locked on

;-----------------------------------------------------------
; TARGETING SYSTEM STRUCTURE
;
;   +0: Targets pointer (long)
;   +4: Max targets (word)
;   +6: Active count (word)
;   +8: Current lock index (word, $FFFF=none)
;  +10: Player X (word)
;  +12: Player Y (word)
;  +14: Lock range (word)
;  +16: Attack range (word)
;  +18: Filter flags (word, target type mask)
;  +20: Lock timer (word, frames before can switch)
;-----------------------------------------------------------

TARGSYS_TARGETS equ 0
TARGSYS_MAX     equ 4
TARGSYS_COUNT   equ 6
TARGSYS_LOCK    equ 8
TARGSYS_PX      equ 10
TARGSYS_PY      equ 12
TARGSYS_LRANGE  equ 14
TARGSYS_ARANGE  equ 16
TARGSYS_FILTER  equ 18
TARGSYS_TIMER   equ 20
TARGSYS_SIZE    equ 22

;-----------------------------------------------------------
; _TargetSysInit - Initialize targeting system
;
; INPUT:
;   &sys = system structure
;   &targets = target array
;   &max = maximum targets
;   &lockrange = lock-on range
;   &atkrange = attack range
;-----------------------------------------------------------
        MACRO
&lab    _TargetSysInit &sys,&targets,&max,&lockrange,&atkrange
&lab    lda #<&targets
        sta &sys+TARGSYS_TARGETS
        lda #>&targets
        sta &sys+TARGSYS_TARGETS+2
        lda #&max
        sta &sys+TARGSYS_MAX
        stz &sys+TARGSYS_COUNT
        lda #$FFFF
        sta &sys+TARGSYS_LOCK
        stz &sys+TARGSYS_PX
        stz &sys+TARGSYS_PY
        lda #&lockrange
        sta &sys+TARGSYS_LRANGE
        lda #&atkrange
        sta &sys+TARGSYS_ARANGE
        lda #TARGF_HOSTILE      ; Default: target hostiles
        sta &sys+TARGSYS_FILTER
        stz &sys+TARGSYS_TIMER
        ; Clear targets
        lda #&max
        sta @tsi_cnt
        ldy #TARG_FLAGS
@tsi_loop
        lda #0
        sta [&sys+TARGSYS_TARGETS],y
        tya
        clc
        adc #TARG_SIZE
        tay
        dec @tsi_cnt
        bne @tsi_loop
        bra @tsi_exit
@tsi_cnt ds 2
@tsi_exit
        MEND

;-----------------------------------------------------------
; _TargetAdd - Add a target
;
; INPUT:
;   &sys = system structure
;   A = entity ID
;   X = X position
;   Y = Y position
;
; OUTPUT:
;   A = target index ($FFFF if full)
;-----------------------------------------------------------
        MACRO
&lab    _TargetAdd &sys
&lab    sta @ta_id
        stx @ta_x
        sty @ta_y
        ; Find empty slot
        lda &sys+TARGSYS_MAX
        sta @ta_cnt
        ldy #0
        ldx #0
@ta_find
        sty @ta_off
        tya
        clc
        adc #TARG_FLAGS
        tay
        lda [&sys+TARGSYS_TARGETS],y
        and #TARGF_ACTIVE
        beq @ta_found
        ldy @ta_off
        tya
        clc
        adc #TARG_SIZE
        tay
        inx
        dec @ta_cnt
        bne @ta_find
        ; No slot
        lda #$FFFF
        bra @ta_done
@ta_found
        stx @ta_idx
        ; Store target data
        ldy @ta_off
        lda @ta_id
        sta [&sys+TARGSYS_TARGETS],y
        iny
        iny
        lda @ta_x
        sta [&sys+TARGSYS_TARGETS],y
        iny
        iny
        lda @ta_y
        sta [&sys+TARGSYS_TARGETS],y
        iny
        iny
        lda #100                ; Default priority
        sta [&sys+TARGSYS_TARGETS],y
        iny
        iny
        lda #TARGF_ACTIVE|TARGF_HOSTILE
        sta [&sys+TARGSYS_TARGETS],y
        inc &sys+TARGSYS_COUNT
        lda @ta_idx
@ta_done
        bra @ta_exit
@ta_id  ds 2
@ta_x   ds 2
@ta_y   ds 2
@ta_cnt ds 2
@ta_off ds 2
@ta_idx ds 2
@ta_exit
        MEND

;-----------------------------------------------------------
; _TargetRemove - Remove a target
;
; INPUT:
;   &sys = system structure
;   A = target index
;-----------------------------------------------------------
        MACRO
&lab    _TargetRemove &sys
&lab    sta @tr_idx
        ; Calculate offset
        asl a
        sta @tr_off
        asl a
        asl a
        clc
        adc @tr_off             ; *10 = TARG_SIZE
        adc #TARG_FLAGS
        tay
        lda [&sys+TARGSYS_TARGETS],y
        and #$FFFF-TARGF_ACTIVE
        sta [&sys+TARGSYS_TARGETS],y
        dec &sys+TARGSYS_COUNT
        ; Clear lock if this was locked target
        lda @tr_idx
        cmp &sys+TARGSYS_LOCK
        bne @tr_done
        lda #$FFFF
        sta &sys+TARGSYS_LOCK
@tr_done
        bra @tr_exit
@tr_idx ds 2
@tr_off ds 2
@tr_exit
        MEND

;-----------------------------------------------------------
; _TargetSetPlayerPos - Update player position
;
; INPUT:
;   &sys = system structure
;   A = X position
;   X = Y position
;-----------------------------------------------------------
        MACRO
&lab    _TargetSetPlayerPos &sys
&lab    sta &sys+TARGSYS_PX
        stx &sys+TARGSYS_PY
        MEND

;-----------------------------------------------------------
; _TargetUpdatePos - Update target position
;
; INPUT:
;   &sys = system structure
;   A = target index
;   X = X position
;   Y = Y position
;-----------------------------------------------------------
        MACRO
&lab    _TargetUpdatePos &sys
&lab    sta @tup_idx
        stx @tup_x
        sty @tup_y
        lda @tup_idx
        asl a
        sta @tup_off
        asl a
        asl a
        clc
        adc @tup_off
        tay
        iny
        iny                     ; Skip ID
        lda @tup_x
        sta [&sys+TARGSYS_TARGETS],y
        iny
        iny
        lda @tup_y
        sta [&sys+TARGSYS_TARGETS],y
        bra @tup_exit
@tup_idx ds 2
@tup_x  ds 2
@tup_y  ds 2
@tup_off ds 2
@tup_exit
        MEND

;-----------------------------------------------------------
; _TargetFindNearest - Find nearest valid target
;
; INPUT:
;   &sys = system structure
;
; OUTPUT:
;   A = nearest target index ($FFFF if none)
;-----------------------------------------------------------
        MACRO
&lab    _TargetFindNearest &sys
&lab    lda #$FFFF
        sta @tfn_best
        sta @tfn_dist
        lda &sys+TARGSYS_MAX
        sta @tfn_cnt
        ldy #0
        ldx #0
@tfn_loop
        sty @tfn_off
        stx @tfn_idx
        ; Check active
        tya
        clc
        adc #TARG_FLAGS
        tay
        lda [&sys+TARGSYS_TARGETS],y
        and #TARGF_ACTIVE
        beq @tfn_next
        ; Check filter
        lda [&sys+TARGSYS_TARGETS],y
        and &sys+TARGSYS_FILTER
        beq @tfn_next
        ; Calculate distance
        ldy @tfn_off
        iny
        iny
        lda [&sys+TARGSYS_TARGETS],y    ; Target X
        sec
        sbc &sys+TARGSYS_PX
        bpl @tfn_dxp
        eor #$FFFF
        inc a
@tfn_dxp
        sta @tfn_dx
        iny
        iny
        lda [&sys+TARGSYS_TARGETS],y    ; Target Y
        sec
        sbc &sys+TARGSYS_PY
        bpl @tfn_dyp
        eor #$FFFF
        inc a
@tfn_dyp
        clc
        adc @tfn_dx             ; Manhattan distance
        sta @tfn_d
        ; Check if within lock range
        cmp &sys+TARGSYS_LRANGE
        bcs @tfn_next
        ; Check if better than current
        cmp @tfn_dist
        bcs @tfn_next
        sta @tfn_dist
        lda @tfn_idx
        sta @tfn_best
@tfn_next
        ldy @tfn_off
        tya
        clc
        adc #TARG_SIZE
        tay
        ldx @tfn_idx
        inx
        dec @tfn_cnt
        bne @tfn_loop
        lda @tfn_best
        bra @tfn_exit
@tfn_cnt ds 2
@tfn_off ds 2
@tfn_idx ds 2
@tfn_dx ds 2
@tfn_d  ds 2
@tfn_best ds 2
@tfn_dist ds 2
@tfn_exit
        MEND

;-----------------------------------------------------------
; _TargetLock - Lock onto a target
;
; INPUT:
;   &sys = system structure
;   A = target index ($FFFF to unlock)
;-----------------------------------------------------------
        MACRO
&lab    _TargetLock &sys
&lab    sta @tl_idx
        ; Clear old lock
        lda &sys+TARGSYS_LOCK
        cmp #$FFFF
        beq @tl_set
        ; Clear flag on old target
        asl a
        sta @tl_off
        asl a
        asl a
        clc
        adc @tl_off
        adc #TARG_FLAGS
        tay
        lda [&sys+TARGSYS_TARGETS],y
        and #$FFFF-TARGF_LOCKED
        sta [&sys+TARGSYS_TARGETS],y
@tl_set
        ; Set new lock
        lda @tl_idx
        sta &sys+TARGSYS_LOCK
        cmp #$FFFF
        beq @tl_done
        ; Set flag on new target
        asl a
        sta @tl_off
        asl a
        asl a
        clc
        adc @tl_off
        adc #TARG_FLAGS
        tay
        lda [&sys+TARGSYS_TARGETS],y
        ora #TARGF_LOCKED
        sta [&sys+TARGSYS_TARGETS],y
        ; Set lock timer
        lda #30                 ; 0.5 second
        sta &sys+TARGSYS_TIMER
@tl_done
        bra @tl_exit
@tl_idx ds 2
@tl_off ds 2
@tl_exit
        MEND

;-----------------------------------------------------------
; _TargetAutoLock - Auto-lock nearest target
;
; INPUT:
;   &sys = system structure
;
; OUTPUT:
;   A = locked target index ($FFFF if none)
;-----------------------------------------------------------
        MACRO
&lab    _TargetAutoLock &sys
&lab    _TargetFindNearest &sys
        cmp #$FFFF
        beq @tal_done
        _TargetLock &sys
@tal_done
        MEND

;-----------------------------------------------------------
; _TargetCycleLock - Cycle to next valid target
;
; INPUT:
;   &sys = system structure
;   A = direction (0=next, 1=prev)
;
; OUTPUT:
;   A = new locked target index
;-----------------------------------------------------------
        MACRO
&lab    _TargetCycleLock &sys
&lab    sta @tcl_dir
        ; Check timer
        lda &sys+TARGSYS_TIMER
        bne @tcl_ret
        ; Start from current lock
        lda &sys+TARGSYS_LOCK
        cmp #$FFFF
        bne @tcl_start
        lda #0
        bra @tcl_search
@tcl_start
        sta @tcl_idx
        lda &sys+TARGSYS_MAX
        sta @tcl_cnt
@tcl_search
        ; Move to next/prev
        lda @tcl_dir
        bne @tcl_prev
        ; Next
        inc @tcl_idx
        lda @tcl_idx
        cmp &sys+TARGSYS_MAX
        bcc @tcl_check
        stz @tcl_idx
        bra @tcl_check
@tcl_prev
        lda @tcl_idx
        beq @tcl_wrap
        dec a
        sta @tcl_idx
        bra @tcl_check
@tcl_wrap
        lda &sys+TARGSYS_MAX
        dec a
        sta @tcl_idx
@tcl_check
        ; Check if valid
        lda @tcl_idx
        asl a
        sta @tcl_off
        asl a
        asl a
        clc
        adc @tcl_off
        adc #TARG_FLAGS
        tay
        lda [&sys+TARGSYS_TARGETS],y
        and #TARGF_ACTIVE
        beq @tcl_next
        ; Check filter
        lda [&sys+TARGSYS_TARGETS],y
        and &sys+TARGSYS_FILTER
        beq @tcl_next
        ; Found valid target
        lda @tcl_idx
        _TargetLock &sys
        bra @tcl_ret
@tcl_next
        dec @tcl_cnt
        bne @tcl_search
        ; No valid target found
        lda #$FFFF
@tcl_ret
        bra @tcl_exit
@tcl_dir ds 2
@tcl_idx ds 2
@tcl_cnt ds 2
@tcl_off ds 2
@tcl_exit
        MEND

;-----------------------------------------------------------
; _TargetGetLocked - Get locked target info
;
; INPUT:
;   &sys = system structure
;
; OUTPUT:
;   A = entity ID ($FFFF if no lock)
;   X = X position
;   Y = Y position
;-----------------------------------------------------------
        MACRO
&lab    _TargetGetLocked &sys
&lab    lda &sys+TARGSYS_LOCK
        cmp #$FFFF
        beq @tgl_none
        asl a
        sta @tgl_off
        asl a
        asl a
        clc
        adc @tgl_off
        tay
        lda [&sys+TARGSYS_TARGETS],y
        sta @tgl_id
        iny
        iny
        lda [&sys+TARGSYS_TARGETS],y
        sta @tgl_x
        iny
        iny
        lda [&sys+TARGSYS_TARGETS],y
        tax
        ldy @tgl_x
        lda @tgl_id
        bra @tgl_done
@tgl_none
        ldx #0
        ldy #0
@tgl_done
        bra @tgl_exit
@tgl_off ds 2
@tgl_id ds 2
@tgl_x  ds 2
@tgl_exit
        MEND

;-----------------------------------------------------------
; _TargetIsInRange - Check if locked target in attack range
;
; INPUT:
;   &sys = system structure
;
; OUTPUT:
;   C = set if in range
;-----------------------------------------------------------
        MACRO
&lab    _TargetIsInRange &sys
&lab    lda &sys+TARGSYS_LOCK
        cmp #$FFFF
        beq @tir_no
        ; Get target position
        asl a
        sta @tir_off
        asl a
        asl a
        clc
        adc @tir_off
        tay
        iny
        iny
        lda [&sys+TARGSYS_TARGETS],y
        sec
        sbc &sys+TARGSYS_PX
        bpl @tir_dxp
        eor #$FFFF
        inc a
@tir_dxp
        sta @tir_dx
        iny
        iny
        lda [&sys+TARGSYS_TARGETS],y
        sec
        sbc &sys+TARGSYS_PY
        bpl @tir_dyp
        eor #$FFFF
        inc a
@tir_dyp
        clc
        adc @tir_dx
        cmp &sys+TARGSYS_ARANGE
        bcs @tir_no
        sec
        bra @tir_done
@tir_no clc
@tir_done
        bra @tir_exit
@tir_off ds 2
@tir_dx ds 2
@tir_exit
        MEND

;-----------------------------------------------------------
; _TargetUpdate - Update targeting system
;
; INPUT:
;   &sys = system structure
;
; Call once per frame.
;-----------------------------------------------------------
        MACRO
&lab    _TargetUpdate &sys
&lab    ; Decrement lock timer
        lda &sys+TARGSYS_TIMER
        beq @tu_check
        dec a
        sta &sys+TARGSYS_TIMER
@tu_check
        ; Check if locked target still valid
        lda &sys+TARGSYS_LOCK
        cmp #$FFFF
        beq @tu_done
        asl a
        sta @tu_off
        asl a
        asl a
        clc
        adc @tu_off
        adc #TARG_FLAGS
        tay
        lda [&sys+TARGSYS_TARGETS],y
        and #TARGF_ACTIVE
        bne @tu_done
        ; Target no longer active, clear lock
        lda #$FFFF
        sta &sys+TARGSYS_LOCK
@tu_done
        bra @tu_exit
@tu_off ds 2
@tu_exit
        MEND



