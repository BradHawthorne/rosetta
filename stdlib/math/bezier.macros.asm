;-----------------------------------------------------------
; bezier.macros.asm - Bezier Curve Math
; Part of the Rosetta Standard Library
;
; Provides smooth curve calculations:
; - Quadratic bezier (3 control points)
; - Cubic bezier (4 control points)
; - Path following
; - Speed-parameterized curves
;-----------------------------------------------------------

;-----------------------------------------------------------
; BEZIER CURVE STRUCTURE (Quadratic)
;
;   +0: P0 X (start) (word)
;   +2: P0 Y (word)
;   +4: P1 X (control) (word)
;   +6: P1 Y (word)
;   +8: P2 X (end) (word)
;  +10: P2 Y (word)
;-----------------------------------------------------------

BEZ2_P0X        equ 0
BEZ2_P0Y        equ 2
BEZ2_P1X        equ 4
BEZ2_P1Y        equ 6
BEZ2_P2X        equ 8
BEZ2_P2Y        equ 10
BEZ2_SIZE       equ 12

;-----------------------------------------------------------
; BEZIER CURVE STRUCTURE (Cubic)
;
;   +0: P0 X (start) (word)
;   +2: P0 Y (word)
;   +4: P1 X (control 1) (word)
;   +6: P1 Y (word)
;   +8: P2 X (control 2) (word)
;  +10: P2 Y (word)
;  +12: P3 X (end) (word)
;  +14: P3 Y (word)
;-----------------------------------------------------------

BEZ3_P0X        equ 0
BEZ3_P0Y        equ 2
BEZ3_P1X        equ 4
BEZ3_P1Y        equ 6
BEZ3_P2X        equ 8
BEZ3_P2Y        equ 10
BEZ3_P3X        equ 12
BEZ3_P3Y        equ 14
BEZ3_SIZE       equ 16

;-----------------------------------------------------------
; BEZIER PATH FOLLOWER STRUCTURE
;
;   +0: Curve pointer (long)
;   +4: Current T (0.8 fixed, 0-255) (word)
;   +6: Speed (T increment per frame) (word)
;   +8: Loop flag (word)
;  +10: Finished flag (word)
;-----------------------------------------------------------

BZPATH_CURVE    equ 0
BZPATH_T        equ 4
BZPATH_SPEED    equ 6
BZPATH_LOOP     equ 8
BZPATH_DONE     equ 10
BZPATH_SIZE     equ 12

;-----------------------------------------------------------
; _Bezier2Init - Initialize quadratic bezier
;
; INPUT:
;   &bez = bezier structure
;   &p0x, &p0y = start point
;   &p1x, &p1y = control point
;   &p2x, &p2y = end point
;-----------------------------------------------------------
        MACRO
&lab    _Bezier2Init &bez,&p0x,&p0y,&p1x,&p1y,&p2x,&p2y
&lab    lda #&p0x
        sta &bez+BEZ2_P0X
        lda #&p0y
        sta &bez+BEZ2_P0Y
        lda #&p1x
        sta &bez+BEZ2_P1X
        lda #&p1y
        sta &bez+BEZ2_P1Y
        lda #&p2x
        sta &bez+BEZ2_P2X
        lda #&p2y
        sta &bez+BEZ2_P2Y
        MEND

;-----------------------------------------------------------
; _Bezier2Eval - Evaluate quadratic bezier at T
;
; INPUT:
;   &bez = bezier structure
;   A = T value (0-255, 0.8 fixed point)
;
; OUTPUT:
;   A = X position
;   X = Y position
;
; Formula: B(t) = (1-t)²P0 + 2(1-t)tP1 + t²P2
;-----------------------------------------------------------
        MACRO
&lab    _Bezier2Eval &bez
&lab    sta @b2e_t
        ; Calculate (1-t) = 256-t
        lda #256
        sec
        sbc @b2e_t
        sta @b2e_omt            ; (1-t) in 0.8 fixed
        ; Calculate (1-t)² / 256
        lda @b2e_omt
        sta @b2e_a
        lda @b2e_omt
        ; Multiply (simplified 8-bit multiply)
        ldx @b2e_a
        stx @b2e_b
        jsr @b2e_mul
        sta @b2e_omt2           ; (1-t)²
        ; Calculate t²
        lda @b2e_t
        sta @b2e_a
        sta @b2e_b
        jsr @b2e_mul
        sta @b2e_t2             ; t²
        ; Calculate 2*(1-t)*t
        lda @b2e_omt
        sta @b2e_a
        lda @b2e_t
        sta @b2e_b
        jsr @b2e_mul
        asl a                   ; *2
        sta @b2e_omtt
        ; Calculate X = (1-t)²*P0x + 2*(1-t)*t*P1x + t²*P2x
        ; Term 1: (1-t)² * P0x
        lda @b2e_omt2
        sta @b2e_a
        lda &bez+BEZ2_P0X
        sta @b2e_b
        jsr @b2e_mul
        sta @b2e_x
        ; Term 2: 2*(1-t)*t * P1x
        lda @b2e_omtt
        sta @b2e_a
        lda &bez+BEZ2_P1X
        sta @b2e_b
        jsr @b2e_mul
        clc
        adc @b2e_x
        sta @b2e_x
        ; Term 3: t² * P2x
        lda @b2e_t2
        sta @b2e_a
        lda &bez+BEZ2_P2X
        sta @b2e_b
        jsr @b2e_mul
        clc
        adc @b2e_x
        sta @b2e_x
        ; Calculate Y similarly
        lda @b2e_omt2
        sta @b2e_a
        lda &bez+BEZ2_P0Y
        sta @b2e_b
        jsr @b2e_mul
        sta @b2e_y
        lda @b2e_omtt
        sta @b2e_a
        lda &bez+BEZ2_P1Y
        sta @b2e_b
        jsr @b2e_mul
        clc
        adc @b2e_y
        sta @b2e_y
        lda @b2e_t2
        sta @b2e_a
        lda &bez+BEZ2_P2Y
        sta @b2e_b
        jsr @b2e_mul
        clc
        adc @b2e_y
        tax                     ; Y in X
        lda @b2e_x              ; X in A
        bra @b2e_done
        ; 8.8 * 16 -> 16 multiply (simplified)
@b2e_mul
        ; A = @b2e_a (0.8 fixed coeff)
        ; Result = coeff * coord / 256
        lda @b2e_b              ; Coordinate
        sta @b2e_r
        lda @b2e_a              ; Coefficient
        sta @b2e_c
        lda #0
        sta @b2e_rh
        ldx #8
@b2e_mlp
        lsr @b2e_c
        bcc @b2e_mnoadd
        lda @b2e_rh
        clc
        adc @b2e_r
        sta @b2e_rh
@b2e_mnoadd
        asl @b2e_r
        rol @b2e_rh
        dex
        bne @b2e_mlp
        lda @b2e_rh             ; Result / 256
        rts
@b2e_done
        bra @b2e_exit
@b2e_t  ds 2
@b2e_omt ds 2
@b2e_omt2 ds 2
@b2e_t2 ds 2
@b2e_omtt ds 2
@b2e_x  ds 2
@b2e_y  ds 2
@b2e_a  ds 2
@b2e_b  ds 2
@b2e_c  ds 2
@b2e_r  ds 2
@b2e_rh ds 2
@b2e_exit
        MEND

;-----------------------------------------------------------
; _Bezier3Init - Initialize cubic bezier
;
; INPUT:
;   &bez = bezier structure
;   (8 coordinate parameters)
;-----------------------------------------------------------
        MACRO
&lab    _Bezier3Init &bez,&p0x,&p0y,&p1x,&p1y,&p2x,&p2y,&p3x,&p3y
&lab    lda #&p0x
        sta &bez+BEZ3_P0X
        lda #&p0y
        sta &bez+BEZ3_P0Y
        lda #&p1x
        sta &bez+BEZ3_P1X
        lda #&p1y
        sta &bez+BEZ3_P1Y
        lda #&p2x
        sta &bez+BEZ3_P2X
        lda #&p2y
        sta &bez+BEZ3_P2Y
        lda #&p3x
        sta &bez+BEZ3_P3X
        lda #&p3y
        sta &bez+BEZ3_P3Y
        MEND

;-----------------------------------------------------------
; _BezierPathInit - Initialize path follower
;
; INPUT:
;   &path = path follower structure
;   &curve = bezier curve pointer
;   &speed = T increment per frame (1-255)
;   &loop = 1 to loop, 0 for one-shot
;-----------------------------------------------------------
        MACRO
&lab    _BezierPathInit &path,&curve,&speed,&loop
&lab    lda #<&curve
        sta &path+BZPATH_CURVE
        lda #>&curve
        sta &path+BZPATH_CURVE+2
        stz &path+BZPATH_T
        lda #&speed
        sta &path+BZPATH_SPEED
        lda #&loop
        sta &path+BZPATH_LOOP
        stz &path+BZPATH_DONE
        MEND

;-----------------------------------------------------------
; _BezierPathUpdate - Update path follower
;
; INPUT:
;   &path = path follower structure
;
; OUTPUT:
;   A = 1 if finished (non-looping), 0 otherwise
;-----------------------------------------------------------
        MACRO
&lab    _BezierPathUpdate &path
&lab    lda &path+BZPATH_DONE
        bne @bpu_already
        ; Add speed to T
        lda &path+BZPATH_T
        clc
        adc &path+BZPATH_SPEED
        cmp #256
        bcc @bpu_ok
        ; Reached end
        lda &path+BZPATH_LOOP
        beq @bpu_finish
        ; Loop - wrap around
        lda &path+BZPATH_T
        clc
        adc &path+BZPATH_SPEED
        sec
        sbc #256
        sta &path+BZPATH_T
        lda #0
        bra @bpu_done
@bpu_finish
        lda #255
        sta &path+BZPATH_T
        lda #1
        sta &path+BZPATH_DONE
        bra @bpu_done
@bpu_ok sta &path+BZPATH_T
        lda #0
        bra @bpu_done
@bpu_already
        lda #1
@bpu_done
        MEND

;-----------------------------------------------------------
; _BezierPathGetT - Get current T value
;
; INPUT:
;   &path = path follower structure
;
; OUTPUT:
;   A = current T (0-255)
;-----------------------------------------------------------
        MACRO
&lab    _BezierPathGetT &path
&lab    lda &path+BZPATH_T
        MEND

;-----------------------------------------------------------
; _BezierPathReset - Reset path to beginning
;
; INPUT:
;   &path = path follower structure
;-----------------------------------------------------------
        MACRO
&lab    _BezierPathReset &path
&lab    stz &path+BZPATH_T
        stz &path+BZPATH_DONE
        MEND

;-----------------------------------------------------------
; _BezierLerp - Linear interpolation helper
;
; INPUT:
;   A = T value (0-255)
;   X = value A
;   Y = value B
;
; OUTPUT:
;   A = A + (B-A)*T/256
;-----------------------------------------------------------
        MACRO
&lab    _BezierLerp
&lab    sta @bl_t
        stx @bl_a
        sty @bl_b
        ; diff = B - A
        tya
        sec
        sbc @bl_a
        sta @bl_diff
        ; result = A + diff * T / 256
        ; Multiply diff * T
        lda @bl_diff
        sta @bl_m1
        lda @bl_t
        sta @bl_m2
        ; Signed multiply (simplified)
        lda @bl_m1
        bpl @bl_pos
        ; Negative diff
        eor #$FFFF
        inc a
        sta @bl_m1
        lda @bl_m2
        eor #$FFFF
        inc a
        sta @bl_m2
@bl_pos
        ; 8x8 multiply
        lda #0
        ldx #8
@bl_mlp lsr @bl_m2
        bcc @bl_noadd
        clc
        adc @bl_m1
@bl_noadd
        asl @bl_m1
        dex
        bne @bl_mlp
        ; Divide by 256 (shift right 8)
        xba
        and #$00FF
        clc
        adc @bl_a
        bra @bl_exit
@bl_t   ds 2
@bl_a   ds 2
@bl_b   ds 2
@bl_diff ds 2
@bl_m1  ds 2
@bl_m2  ds 2
@bl_exit
        MEND


