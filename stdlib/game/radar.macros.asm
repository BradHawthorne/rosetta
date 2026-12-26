;-----------------------------------------------------------
; radar.macros.asm - Radar/Proximity Detection System
; Part of the Rosetta Standard Library
;
; Provides detection and tracking:
; - Distance-based detection
; - Cone/sector vision
; - Proximity alerts
; - Target tracking
;-----------------------------------------------------------

;-----------------------------------------------------------
; RADAR TARGET STRUCTURE
;
;   +0: X position (word)
;   +2: Y position (word)
;   +4: Distance (word, cached)
;   +6: Angle (word, cached)
;   +8: Type (word)
;  +10: Flags (word)
;-----------------------------------------------------------

RTGT_X          equ 0
RTGT_Y          equ 2
RTGT_DIST       equ 4
RTGT_ANGLE      equ 6
RTGT_TYPE       equ 8
RTGT_FLAGS      equ 10
RTGT_SIZE       equ 12

; Target flags
RTGTF_ACTIVE    equ $0001
RTGTF_VISIBLE   equ $0002       ; In vision cone
RTGTF_INRANGE   equ $0004       ; Within detection range
RTGTF_LOCKED    equ $0008       ; Locked on

; Target types
RTGT_ENEMY      equ 0
RTGT_ALLY       equ 1
RTGT_ITEM       equ 2
RTGT_HAZARD     equ 3
RTGT_NEUTRAL    equ 4

;-----------------------------------------------------------
; RADAR SYSTEM STRUCTURE
;
;   +0: Center X (word)
;   +2: Center Y (word)
;   +4: Facing angle (word, 0-255)
;   +6: Vision angle (word, half-width 0-128)
;   +8: Detection range (word)
;  +10: Target array pointer (long)
;  +14: Max targets (word)
;  +16: Locked target index (word, $FFFF=none)
;  +18: Alert callback (long)
;-----------------------------------------------------------

RADAR_X         equ 0
RADAR_Y         equ 2
RADAR_FACING    equ 4
RADAR_VISANG    equ 6
RADAR_RANGE     equ 8
RADAR_TARGETS   equ 10
RADAR_MAXTGT    equ 14
RADAR_LOCKED    equ 16
RADAR_ALERTCB   equ 18
RADAR_SIZE      equ 22

;-----------------------------------------------------------
; _RadarInit - Initialize radar system
;
; INPUT:
;   &radar = radar structure
;   &targets = target array
;   &maxtgt = maximum targets to track
;   &range = detection range
;-----------------------------------------------------------
        MACRO
&lab    _RadarInit &radar,&targets,&maxtgt,&range
&lab    stz &radar+RADAR_X
        stz &radar+RADAR_Y
        stz &radar+RADAR_FACING
        lda #64                 ; 90 degree vision cone (half=45)
        sta &radar+RADAR_VISANG
        lda #&range
        sta &radar+RADAR_RANGE
        lda #<&targets
        sta &radar+RADAR_TARGETS
        lda #>&targets
        sta &radar+RADAR_TARGETS+2
        lda #&maxtgt
        sta &radar+RADAR_MAXTGT
        lda #$FFFF
        sta &radar+RADAR_LOCKED
        stz &radar+RADAR_ALERTCB
        stz &radar+RADAR_ALERTCB+2
        ; Clear targets
        lda #&maxtgt
        sta @ri_cnt
        ldy #RTGT_FLAGS
@ri_loop
        lda #0
        sta [&radar+RADAR_TARGETS],y
        tya
        clc
        adc #RTGT_SIZE
        tay
        dec @ri_cnt
        bne @ri_loop
        bra @ri_exit
@ri_cnt ds 2
@ri_exit
        MEND

;-----------------------------------------------------------
; _RadarSetPosition - Set radar center position
;
; INPUT:
;   &radar = radar structure
;   A = X position
;   X = Y position
;-----------------------------------------------------------
        MACRO
&lab    _RadarSetPosition &radar
&lab    sta &radar+RADAR_X
        stx &radar+RADAR_Y
        MEND

;-----------------------------------------------------------
; _RadarSetFacing - Set facing direction
;
; INPUT:
;   &radar = radar structure
;   A = facing angle (0-255)
;-----------------------------------------------------------
        MACRO
&lab    _RadarSetFacing &radar
&lab    sta &radar+RADAR_FACING
        MEND

;-----------------------------------------------------------
; _RadarAddTarget - Add or update a target
;
; INPUT:
;   &radar = radar structure
;   A = target index
;   X = X position
;   Y = Y position
;-----------------------------------------------------------
        MACRO
&lab    _RadarAddTarget &radar
&lab    sta @rat_idx
        stx @rat_x
        sty @rat_y
        ; Calculate offset
        lda @rat_idx
        asl a                   ; *2
        sta @rat_off
        asl a                   ; *4
        asl a                   ; *8
        clc
        adc @rat_off            ; *10
        adc @rat_off            ; *12 = RTGT_SIZE
        tay
        ; Store position
        lda @rat_x
        sta [&radar+RADAR_TARGETS],y
        iny
        iny
        lda @rat_y
        sta [&radar+RADAR_TARGETS],y
        iny
        iny
        ; Calculate distance
        lda @rat_x
        sec
        sbc &radar+RADAR_X
        bpl @rat_xpos
        eor #$FFFF
        inc a
@rat_xpos
        sta @rat_dx
        lda @rat_y
        sec
        sbc &radar+RADAR_Y
        bpl @rat_ypos
        eor #$FFFF
        inc a
@rat_ypos
        sta @rat_dy
        ; Approximate distance
        lda @rat_dx
        cmp @rat_dy
        bcs @rat_xmax
        lda @rat_dy
        sta @rat_max
        lda @rat_dx
        bra @rat_calcd
@rat_xmax
        sta @rat_max
        lda @rat_dy
@rat_calcd
        lsr a
        clc
        adc @rat_max
        sta [&radar+RADAR_TARGETS],y
        sta @rat_dist
        iny
        iny
        ; Skip angle for now
        iny
        iny
        ; Skip type
        iny
        iny
        ; Set flags
        lda #RTGTF_ACTIVE
        ; Check range
        lda @rat_dist
        cmp &radar+RADAR_RANGE
        bcs @rat_outrange
        ora #RTGTF_INRANGE
@rat_outrange
        sta [&radar+RADAR_TARGETS],y
        bra @rat_exit
@rat_idx ds 2
@rat_x  ds 2
@rat_y  ds 2
@rat_off ds 2
@rat_dx ds 2
@rat_dy ds 2
@rat_max ds 2
@rat_dist ds 2
@rat_exit
        MEND

;-----------------------------------------------------------
; _RadarRemoveTarget - Remove a target
;
; INPUT:
;   &radar = radar structure
;   A = target index
;-----------------------------------------------------------
        MACRO
&lab    _RadarRemoveTarget &radar
&lab    ; Calculate offset to flags
        asl a
        sta @rrt_off
        asl a
        asl a
        clc
        adc @rrt_off
        adc @rrt_off
        adc #RTGT_FLAGS
        tay
        lda #0
        sta [&radar+RADAR_TARGETS],y
        bra @rrt_exit
@rrt_off ds 2
@rrt_exit
        MEND

;-----------------------------------------------------------
; _RadarUpdate - Update all target states
;
; INPUT:
;   &radar = radar structure
;
; Updates distance and visibility for all active targets.
;-----------------------------------------------------------
        MACRO
&lab    _RadarUpdate &radar
&lab    lda &radar+RADAR_MAXTGT
        sta @ru_cnt
        ldy #0
@ru_loop
        sty @ru_off
        ; Check if active
        tya
        clc
        adc #RTGT_FLAGS
        tay
        lda [&radar+RADAR_TARGETS],y
        and #RTGTF_ACTIVE
        beq @ru_next
        ; Get position
        ldy @ru_off
        lda [&radar+RADAR_TARGETS],y
        sta @ru_tx
        iny
        iny
        lda [&radar+RADAR_TARGETS],y
        sta @ru_ty
        iny
        iny
        ; Calculate distance
        lda @ru_tx
        sec
        sbc &radar+RADAR_X
        bpl @ru_xpos
        eor #$FFFF
        inc a
@ru_xpos
        sta @ru_dx
        lda @ru_ty
        sec
        sbc &radar+RADAR_Y
        bpl @ru_ypos
        eor #$FFFF
        inc a
@ru_ypos
        sta @ru_dy
        ; Approximate distance
        lda @ru_dx
        cmp @ru_dy
        bcs @ru_xmax
        lda @ru_dy
        sta @ru_max
        lda @ru_dx
        bra @ru_calcd
@ru_xmax
        sta @ru_max
        lda @ru_dy
@ru_calcd
        lsr a
        clc
        adc @ru_max
        sta @ru_dist
        ; Store distance
        sta [&radar+RADAR_TARGETS],y
        ; Update flags
        ldy @ru_off
        tya
        clc
        adc #RTGT_FLAGS
        tay
        lda [&radar+RADAR_TARGETS],y
        and #RTGTF_ACTIVE+RTGTF_LOCKED  ; Keep active and locked
        ; Check range
        lda @ru_dist
        cmp &radar+RADAR_RANGE
        bcs @ru_out
        lda [&radar+RADAR_TARGETS],y
        ora #RTGTF_INRANGE
        sta [&radar+RADAR_TARGETS],y
        bra @ru_next
@ru_out
        ; Out of range
        lda [&radar+RADAR_TARGETS],y
        and #$FFFF-RTGTF_INRANGE-RTGTF_VISIBLE
        sta [&radar+RADAR_TARGETS],y
@ru_next
        ldy @ru_off
        tya
        clc
        adc #RTGT_SIZE
        tay
        dec @ru_cnt
        beq @ru_done
        jmp @ru_loop
@ru_done
        bra @ru_exit
@ru_cnt ds 2
@ru_off ds 2
@ru_tx  ds 2
@ru_ty  ds 2
@ru_dx  ds 2
@ru_dy  ds 2
@ru_max ds 2
@ru_dist ds 2
@ru_exit
        MEND

;-----------------------------------------------------------
; _RadarGetNearest - Find nearest target in range
;
; INPUT:
;   &radar = radar structure
;   A = type filter ($FFFF = any)
;
; OUTPUT:
;   A = nearest index ($FFFF if none)
;   X = distance
;-----------------------------------------------------------
        MACRO
&lab    _RadarGetNearest &radar
&lab    sta @rgn_type
        lda #$FFFF
        sta @rgn_best
        sta @rgn_bdist
        lda &radar+RADAR_MAXTGT
        sta @rgn_cnt
        stz @rgn_idx
        ldy #0
@rgn_loop
        sty @rgn_off
        ; Check flags
        tya
        clc
        adc #RTGT_FLAGS
        tay
        lda [&radar+RADAR_TARGETS],y
        and #RTGTF_ACTIVE+RTGTF_INRANGE
        cmp #RTGTF_ACTIVE+RTGTF_INRANGE
        bne @rgn_next
        ; Check type
        lda @rgn_type
        cmp #$FFFF
        beq @rgn_checkd         ; Any type
        ldy @rgn_off
        tya
        clc
        adc #RTGT_TYPE
        tay
        lda [&radar+RADAR_TARGETS],y
        cmp @rgn_type
        bne @rgn_next
@rgn_checkd
        ; Check distance
        ldy @rgn_off
        tya
        clc
        adc #RTGT_DIST
        tay
        lda [&radar+RADAR_TARGETS],y
        cmp @rgn_bdist
        bcs @rgn_next
        ; New best
        sta @rgn_bdist
        lda @rgn_idx
        sta @rgn_best
@rgn_next
        inc @rgn_idx
        ldy @rgn_off
        tya
        clc
        adc #RTGT_SIZE
        tay
        dec @rgn_cnt
        bne @rgn_loop
        ; Return result
        ldx @rgn_bdist
        lda @rgn_best
        bra @rgn_exit
@rgn_type ds 2
@rgn_best ds 2
@rgn_bdist ds 2
@rgn_cnt ds 2
@rgn_idx ds 2
@rgn_off ds 2
@rgn_exit
        MEND

;-----------------------------------------------------------
; _RadarLockTarget - Lock onto a target
;
; INPUT:
;   &radar = radar structure
;   A = target index
;-----------------------------------------------------------
        MACRO
&lab    _RadarLockTarget &radar
&lab    sta @rlt_idx
        ; Clear previous lock
        lda &radar+RADAR_LOCKED
        cmp #$FFFF
        beq @rlt_newlock
        ; Clear old lock flag
        asl a
        sta @rlt_off
        asl a
        asl a
        clc
        adc @rlt_off
        adc @rlt_off
        adc #RTGT_FLAGS
        tay
        lda [&radar+RADAR_TARGETS],y
        and #$FFFF-RTGTF_LOCKED
        sta [&radar+RADAR_TARGETS],y
@rlt_newlock
        lda @rlt_idx
        sta &radar+RADAR_LOCKED
        cmp #$FFFF
        beq @rlt_done
        ; Set lock flag
        asl a
        sta @rlt_off
        asl a
        asl a
        clc
        adc @rlt_off
        adc @rlt_off
        adc #RTGT_FLAGS
        tay
        lda [&radar+RADAR_TARGETS],y
        ora #RTGTF_LOCKED
        sta [&radar+RADAR_TARGETS],y
@rlt_done
        bra @rlt_exit
@rlt_idx ds 2
@rlt_off ds 2
@rlt_exit
        MEND

;-----------------------------------------------------------
; _RadarUnlock - Release target lock
;
; INPUT:
;   &radar = radar structure
;-----------------------------------------------------------
        MACRO
&lab    _RadarUnlock &radar
&lab    lda #$FFFF
        _RadarLockTarget &radar
        MEND

;-----------------------------------------------------------
; _RadarGetLocked - Get locked target info
;
; INPUT:
;   &radar = radar structure
;
; OUTPUT:
;   A = X position ($FFFF if no lock)
;   X = Y position
;   Y = distance
;-----------------------------------------------------------
        MACRO
&lab    _RadarGetLocked &radar
&lab    lda &radar+RADAR_LOCKED
        cmp #$FFFF
        beq @rgl_none
        ; Calculate offset
        asl a
        sta @rgl_off
        asl a
        asl a
        clc
        adc @rgl_off
        adc @rgl_off
        tay
        ; Get position
        lda [&radar+RADAR_TARGETS],y
        sta @rgl_x
        iny
        iny
        lda [&radar+RADAR_TARGETS],y
        sta @rgl_y
        iny
        iny
        lda [&radar+RADAR_TARGETS],y
        tay                     ; Distance in Y
        ldx @rgl_y
        lda @rgl_x
        bra @rgl_done
@rgl_none
        lda #$FFFF
        ldx #$FFFF
        ldy #$FFFF
@rgl_done
        bra @rgl_exit
@rgl_off ds 2
@rgl_x  ds 2
@rgl_y  ds 2
@rgl_exit
        MEND

;-----------------------------------------------------------
; _RadarCountInRange - Count targets in range
;
; INPUT:
;   &radar = radar structure
;
; OUTPUT:
;   A = count
;-----------------------------------------------------------
        MACRO
&lab    _RadarCountInRange &radar
&lab    stz @rcir_cnt
        lda &radar+RADAR_MAXTGT
        sta @rcir_max
        ldy #RTGT_FLAGS
@rcir_loop
        lda [&radar+RADAR_TARGETS],y
        and #RTGTF_ACTIVE+RTGTF_INRANGE
        cmp #RTGTF_ACTIVE+RTGTF_INRANGE
        bne @rcir_next
        inc @rcir_cnt
@rcir_next
        tya
        clc
        adc #RTGT_SIZE
        tay
        dec @rcir_max
        bne @rcir_loop
        lda @rcir_cnt
        bra @rcir_exit
@rcir_cnt ds 2
@rcir_max ds 2
@rcir_exit
        MEND


