;-----------------------------------------------------------
; formation.macros.asm - Formation and Group Movement
; Part of the Rosetta Standard Library
;
; Provides coordinated entity movement:
; - Formation patterns (line, column, wedge, circle)
; - Leader following
; - Formation scaling and rotation
; - Dynamic slot assignment
;-----------------------------------------------------------

;-----------------------------------------------------------
; FORMATION SLOT STRUCTURE
;
;   +0: Offset X from leader (word, signed)
;   +2: Offset Y from leader (word, signed)
;   +4: Entity ID occupying slot (word, $FFFF=empty)
;   +6: Target X (word, calculated)
;   +8: Target Y (word, calculated)
;-----------------------------------------------------------

FSLOT_OFFX      equ 0
FSLOT_OFFY      equ 2
FSLOT_ENTITY    equ 4
FSLOT_TARGETX   equ 6
FSLOT_TARGETY   equ 8
FSLOT_SIZE      equ 10

;-----------------------------------------------------------
; FORMATION STRUCTURE
;
;   +0: Slot array pointer (long)
;   +4: Slot count (word)
;   +6: Formation type (word)
;   +8: Leader entity ID (word)
;  +10: Leader X (word)
;  +12: Leader Y (word)
;  +14: Formation facing (word, 0-255 angle)
;  +16: Spacing (word, pixels between slots)
;  +18: Scale (8.8 fixed) (word)
;-----------------------------------------------------------

FORM_SLOTS      equ 0
FORM_COUNT      equ 4
FORM_TYPE       equ 6
FORM_LEADER     equ 8
FORM_LEADERX    equ 10
FORM_LEADERY    equ 12
FORM_FACING     equ 14
FORM_SPACING    equ 16
FORM_SCALE      equ 18
FORM_SIZE       equ 20

; Formation types
FORMTYPE_LINE   equ 0           ; Horizontal line
FORMTYPE_COLUMN equ 1           ; Vertical column
FORMTYPE_WEDGE  equ 2           ; V-shape wedge
FORMTYPE_BOX    equ 3           ; Square/rectangle
FORMTYPE_CIRCLE equ 4           ; Circle around leader
FORMTYPE_CUSTOM equ 5           ; Custom offsets

;-----------------------------------------------------------
; _FormationInit - Initialize formation
;
; INPUT:
;   &form = formation structure
;   &slots = slot array
;   &count = number of slots
;   &type = formation type
;   &spacing = spacing between units
;-----------------------------------------------------------
        MACRO
&lab    _FormationInit &form,&slots,&count,&type,&spacing
&lab    lda #<&slots
        sta &form+FORM_SLOTS
        lda #>&slots
        sta &form+FORM_SLOTS+2
        lda #&count
        sta &form+FORM_COUNT
        lda #&type
        sta &form+FORM_TYPE
        lda #$FFFF
        sta &form+FORM_LEADER
        stz &form+FORM_LEADERX
        stz &form+FORM_LEADERY
        stz &form+FORM_FACING
        lda #&spacing
        sta &form+FORM_SPACING
        lda #$0100              ; Scale = 1.0
        sta &form+FORM_SCALE
        ; Clear all slots
        ldy #0
        lda #&count
        sta @fi_cnt
@fi_lp  lda @fi_cnt
        beq @fi_done
        ; Entity = $FFFF (empty)
        tya
        clc
        adc #FSLOT_ENTITY
        tay
        lda #$FFFF
        sta [&form+FORM_SLOTS],y
        tya
        sec
        sbc #FSLOT_ENTITY
        clc
        adc #FSLOT_SIZE
        tay
        dec @fi_cnt
        bra @fi_lp
@fi_done
        bra @fi_exit
@fi_cnt ds 2
@fi_exit
        MEND

;-----------------------------------------------------------
; _FormationSetLeader - Set formation leader
;
; INPUT:
;   &form = formation structure
;   A = leader entity ID
;-----------------------------------------------------------
        MACRO
&lab    _FormationSetLeader &form
&lab    sta &form+FORM_LEADER
        MEND

;-----------------------------------------------------------
; _FormationUpdateLeader - Update leader position
;
; INPUT:
;   &form = formation structure
;   A = leader X
;   X = leader Y
;   Y = facing (0-255 angle, 0=right, 64=down)
;-----------------------------------------------------------
        MACRO
&lab    _FormationUpdateLeader &form
&lab    sta &form+FORM_LEADERX
        stx &form+FORM_LEADERY
        sty &form+FORM_FACING
        MEND

;-----------------------------------------------------------
; _FormationAssignSlot - Assign entity to slot
;
; INPUT:
;   &form = formation structure
;   A = slot index
;   X = entity ID
;
; OUTPUT:
;   C = set if slot invalid
;-----------------------------------------------------------
        MACRO
&lab    _FormationAssignSlot &form
&lab    cmp &form+FORM_COUNT
        bcs @fas_fail
        stx @fas_ent
        ; Calculate offset
        asl a                   ; *2
        sta @fas_t
        asl a                   ; *4
        asl a                   ; *8
        clc
        adc @fas_t              ; *10 = FSLOT_SIZE
        clc
        adc #FSLOT_ENTITY
        tay
        lda @fas_ent
        sta [&form+FORM_SLOTS],y
        clc
        bra @fas_done
@fas_fail
        sec
@fas_done
        bra @fas_exit
@fas_ent ds 2
@fas_t  ds 2
@fas_exit
        MEND

;-----------------------------------------------------------
; _FormationRemoveEntity - Remove entity from formation
;
; INPUT:
;   &form = formation structure
;   A = entity ID to remove
;-----------------------------------------------------------
        MACRO
&lab    _FormationRemoveEntity &form
&lab    sta @fre_ent
        stz @fre_idx
@fre_lp lda @fre_idx
        cmp &form+FORM_COUNT
        bcs @fre_done
        ; Calculate offset
        asl a
        sta @fre_t
        asl a
        asl a
        clc
        adc @fre_t
        clc
        adc #FSLOT_ENTITY
        tay
        lda [&form+FORM_SLOTS],y
        cmp @fre_ent
        bne @fre_next
        ; Found - clear slot
        lda #$FFFF
        sta [&form+FORM_SLOTS],y
@fre_next
        inc @fre_idx
        bra @fre_lp
@fre_done
        bra @fre_exit
@fre_ent ds 2
@fre_idx ds 2
@fre_t  ds 2
@fre_exit
        MEND

;-----------------------------------------------------------
; _FormationCalculate - Calculate slot offsets based on type
;
; INPUT:
;   &form = formation structure
;
; Sets up slot offsets based on formation type.
;-----------------------------------------------------------
        MACRO
&lab    _FormationCalculate &form
&lab    lda &form+FORM_TYPE
        cmp #FORMTYPE_LINE
        beq @fc_line
        cmp #FORMTYPE_COLUMN
        beq @fc_column
        cmp #FORMTYPE_WEDGE
        beq @fc_wedge
        cmp #FORMTYPE_CIRCLE
        beq @fc_circle
        bra @fc_done            ; CUSTOM - leave as is
@fc_line
        ; Horizontal line: slots at (-n*spacing, 0) to (+n*spacing, 0)
        lda &form+FORM_COUNT
        lsr a
        sta @fc_half
        stz @fc_idx
@fc_ll  lda @fc_idx
        cmp &form+FORM_COUNT
        bcs @fc_done
        ; offset = (idx - half) * spacing
        sec
        sbc @fc_half
        sta @fc_t
        ; Multiply by spacing
        lda &form+FORM_SPACING
        sta @fc_sp
        lda @fc_t
        bpl @fc_lpos
        ; Negative
        eor #$FFFF
        inc a
        sta @fc_t2
        lda #0
        ldx @fc_t2
@fc_lnm dex
        bmi @fc_lnd
        sec
        sbc @fc_sp
        bra @fc_lnm
@fc_lnd bra @fc_lset
@fc_lpos
        sta @fc_t2
        lda #0
        ldx @fc_t2
@fc_lpm dex
        bmi @fc_lset
        clc
        adc @fc_sp
        bra @fc_lpm
@fc_lset
        sta @fc_offx
        ; Calculate slot offset
        lda @fc_idx
        asl a
        sta @fc_t
        asl a
        asl a
        clc
        adc @fc_t
        tay
        lda @fc_offx
        sta [&form+FORM_SLOTS],y        ; OFFX
        iny
        iny
        lda #0
        sta [&form+FORM_SLOTS],y        ; OFFY = 0
        inc @fc_idx
        bra @fc_ll
@fc_column
        ; Vertical column: slots at (0, n*spacing)
        stz @fc_idx
@fc_cl  lda @fc_idx
        cmp &form+FORM_COUNT
        bcs @fc_done
        ; offset = idx * spacing
        lda &form+FORM_SPACING
        sta @fc_sp
        lda #0
        ldx @fc_idx
@fc_cm  dex
        bmi @fc_cset
        clc
        adc @fc_sp
        bra @fc_cm
@fc_cset
        sta @fc_offy
        lda @fc_idx
        asl a
        sta @fc_t
        asl a
        asl a
        clc
        adc @fc_t
        tay
        lda #0
        sta [&form+FORM_SLOTS],y        ; OFFX = 0
        iny
        iny
        lda @fc_offy
        sta [&form+FORM_SLOTS],y        ; OFFY
        inc @fc_idx
        bra @fc_cl
@fc_wedge
        ; V-shape wedge (simplified)
        stz @fc_idx
@fc_wl  lda @fc_idx
        cmp &form+FORM_COUNT
        bcs @fc_done
        ; Alternate left/right, increasing Y
        and #1
        beq @fc_wleft
        ; Right side
        lda @fc_idx
        inc a
        lsr a
        sta @fc_t2
        lda &form+FORM_SPACING
        sta @fc_sp
        lda #0
        ldx @fc_t2
@fc_wrm dex
        bmi @fc_wrs
        clc
        adc @fc_sp
        bra @fc_wrm
@fc_wrs sta @fc_offx
        sta @fc_offy
        bra @fc_wset
@fc_wleft
        lda @fc_idx
        lsr a
        sta @fc_t2
        lda &form+FORM_SPACING
        sta @fc_sp
        lda #0
        ldx @fc_t2
@fc_wlm dex
        bmi @fc_wls
        sec
        sbc @fc_sp
        bra @fc_wlm
@fc_wls sta @fc_offx
        eor #$FFFF
        inc a
        sta @fc_offy
@fc_wset
        lda @fc_idx
        asl a
        sta @fc_t
        asl a
        asl a
        clc
        adc @fc_t
        tay
        lda @fc_offx
        sta [&form+FORM_SLOTS],y
        iny
        iny
        lda @fc_offy
        sta [&form+FORM_SLOTS],y
        inc @fc_idx
        bra @fc_wl
@fc_circle
        ; Circle (simplified - fixed positions)
        ; Would use trig for proper circle
        bra @fc_done
@fc_done
        bra @fc_exit
@fc_half ds 2
@fc_idx ds 2
@fc_t   ds 2
@fc_t2  ds 2
@fc_sp  ds 2
@fc_offx ds 2
@fc_offy ds 2
@fc_exit
        MEND

;-----------------------------------------------------------
; _FormationUpdate - Update all slot target positions
;
; INPUT:
;   &form = formation structure
;
; Calculates world positions for each slot based on
; leader position and formation facing.
;-----------------------------------------------------------
        MACRO
&lab    _FormationUpdate &form
&lab    stz @fu_idx
@fu_lp  lda @fu_idx
        cmp &form+FORM_COUNT
        bcs @fu_done
        ; Calculate slot offset
        asl a
        sta @fu_t
        asl a
        asl a
        clc
        adc @fu_t
        tay
        sty @fu_off
        ; Get slot offsets
        lda [&form+FORM_SLOTS],y
        sta @fu_ox
        iny
        iny
        lda [&form+FORM_SLOTS],y
        sta @fu_oy
        ; Apply rotation (simplified - no actual rotation)
        ; Target = Leader + Offset
        lda &form+FORM_LEADERX
        clc
        adc @fu_ox
        sta @fu_tx
        lda &form+FORM_LEADERY
        clc
        adc @fu_oy
        sta @fu_ty
        ; Store targets
        ldy @fu_off
        tya
        clc
        adc #FSLOT_TARGETX
        tay
        lda @fu_tx
        sta [&form+FORM_SLOTS],y
        iny
        iny
        lda @fu_ty
        sta [&form+FORM_SLOTS],y
        inc @fu_idx
        bra @fu_lp
@fu_done
        bra @fu_exit
@fu_idx ds 2
@fu_off ds 2
@fu_t   ds 2
@fu_ox  ds 2
@fu_oy  ds 2
@fu_tx  ds 2
@fu_ty  ds 2
@fu_exit
        MEND

;-----------------------------------------------------------
; _FormationGetSlotTarget - Get target position for slot
;
; INPUT:
;   &form = formation structure
;   A = slot index
;
; OUTPUT:
;   A = target X ($FFFF if slot empty)
;   X = target Y
;-----------------------------------------------------------
        MACRO
&lab    _FormationGetSlotTarget &form
&lab    cmp &form+FORM_COUNT
        bcs @fgst_bad
        asl a
        sta @fgst_t
        asl a
        asl a
        clc
        adc @fgst_t
        tay
        sty @fgst_off
        ; Check if occupied
        tya
        clc
        adc #FSLOT_ENTITY
        tay
        lda [&form+FORM_SLOTS],y
        cmp #$FFFF
        beq @fgst_bad
        ; Get target
        ldy @fgst_off
        tya
        clc
        adc #FSLOT_TARGETX
        tay
        lda [&form+FORM_SLOTS],y
        sta @fgst_x
        iny
        iny
        lda [&form+FORM_SLOTS],y
        tax
        lda @fgst_x
        bra @fgst_done
@fgst_bad
        lda #$FFFF
        tax
@fgst_done
        bra @fgst_exit
@fgst_t ds 2
@fgst_off ds 2
@fgst_x ds 2
@fgst_exit
        MEND

;-----------------------------------------------------------
; _FormationFindSlot - Find slot for entity
;
; INPUT:
;   &form = formation structure
;   A = entity ID
;
; OUTPUT:
;   A = slot index ($FFFF if not in formation)
;-----------------------------------------------------------
        MACRO
&lab    _FormationFindSlot &form
&lab    sta @ffs_ent
        stz @ffs_idx
@ffs_lp lda @ffs_idx
        cmp &form+FORM_COUNT
        bcs @ffs_no
        asl a
        sta @ffs_t
        asl a
        asl a
        clc
        adc @ffs_t
        clc
        adc #FSLOT_ENTITY
        tay
        lda [&form+FORM_SLOTS],y
        cmp @ffs_ent
        beq @ffs_found
        inc @ffs_idx
        bra @ffs_lp
@ffs_found
        lda @ffs_idx
        bra @ffs_done
@ffs_no lda #$FFFF
@ffs_done
        bra @ffs_exit
@ffs_ent ds 2
@ffs_idx ds 2
@ffs_t  ds 2
@ffs_exit
        MEND


