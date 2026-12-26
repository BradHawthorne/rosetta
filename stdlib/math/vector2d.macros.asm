;-----------------------------------------------------------
; vector2d.macros.asm - 2D Vector Math Macros
; Part of the Rosetta Standard Library
;
; Provides 2D vector operations useful for games:
; - Addition, subtraction, scaling
; - Dot product, length, normalization
; - Rotation, reflection
;
; Uses 16.16 fixed-point format for precision.
;-----------------------------------------------------------

;-----------------------------------------------------------
; VECTOR STRUCTURE
;
;   +0: X component (32-bit fixed 16.16)
;   +4: Y component (32-bit fixed 16.16)
;-----------------------------------------------------------

VEC_X           equ 0
VEC_Y           equ 4
VEC_SIZE        equ 8

;-----------------------------------------------------------
; _Vec2Init - Initialize vector to zero
;
; INPUT:
;   &vec = vector structure
;-----------------------------------------------------------
        MACRO
&lab    _Vec2Init &vec
&lab    stz &vec+VEC_X
        stz &vec+VEC_X+2
        stz &vec+VEC_Y
        stz &vec+VEC_Y+2
        MEND

;-----------------------------------------------------------
; _Vec2Set - Set vector components
;
; INPUT:
;   &vec = vector structure
;   &x = X component (integer)
;   &y = Y component (integer)
;-----------------------------------------------------------
        MACRO
&lab    _Vec2Set &vec,&x,&y
&lab    stz &vec+VEC_X          ; Fractional = 0
        lda #&x
        sta &vec+VEC_X+2        ; Integer part
        stz &vec+VEC_Y
        lda #&y
        sta &vec+VEC_Y+2
        MEND

;-----------------------------------------------------------
; _Vec2SetFixed - Set vector from fixed-point values
;
; INPUT:
;   &vec = vector structure
;   &x = X (32-bit fixed 16.16)
;   &y = Y (32-bit fixed 16.16)
;-----------------------------------------------------------
        MACRO
&lab    _Vec2SetFixed &vec,&x,&y
&lab    lda &x
        sta &vec+VEC_X
        lda &x+2
        sta &vec+VEC_X+2
        lda &y
        sta &vec+VEC_Y
        lda &y+2
        sta &vec+VEC_Y+2
        MEND

;-----------------------------------------------------------
; _Vec2Copy - Copy vector
;
; INPUT:
;   &src = source vector
;   &dst = destination vector
;-----------------------------------------------------------
        MACRO
&lab    _Vec2Copy &src,&dst
&lab    lda &src+VEC_X
        sta &dst+VEC_X
        lda &src+VEC_X+2
        sta &dst+VEC_X+2
        lda &src+VEC_Y
        sta &dst+VEC_Y
        lda &src+VEC_Y+2
        sta &dst+VEC_Y+2
        MEND

;-----------------------------------------------------------
; _Vec2Add - Add two vectors
;
; INPUT:
;   &a = first vector
;   &b = second vector
;   &result = result vector (can be same as a or b)
;-----------------------------------------------------------
        MACRO
&lab    _Vec2Add &a,&b,&result
&lab    ; X = a.x + b.x
        clc
        lda &a+VEC_X
        adc &b+VEC_X
        sta &result+VEC_X
        lda &a+VEC_X+2
        adc &b+VEC_X+2
        sta &result+VEC_X+2
        ; Y = a.y + b.y
        clc
        lda &a+VEC_Y
        adc &b+VEC_Y
        sta &result+VEC_Y
        lda &a+VEC_Y+2
        adc &b+VEC_Y+2
        sta &result+VEC_Y+2
        MEND

;-----------------------------------------------------------
; _Vec2Sub - Subtract vectors (a - b)
;
; INPUT:
;   &a = first vector
;   &b = second vector
;   &result = result vector
;-----------------------------------------------------------
        MACRO
&lab    _Vec2Sub &a,&b,&result
&lab    ; X = a.x - b.x
        sec
        lda &a+VEC_X
        sbc &b+VEC_X
        sta &result+VEC_X
        lda &a+VEC_X+2
        sbc &b+VEC_X+2
        sta &result+VEC_X+2
        ; Y = a.y - b.y
        sec
        lda &a+VEC_Y
        sbc &b+VEC_Y
        sta &result+VEC_Y
        lda &a+VEC_Y+2
        sbc &b+VEC_Y+2
        sta &result+VEC_Y+2
        MEND

;-----------------------------------------------------------
; _Vec2Neg - Negate vector
;
; INPUT:
;   &vec = vector (modified in place)
;-----------------------------------------------------------
        MACRO
&lab    _Vec2Neg &vec
&lab    ; X = -X
        sec
        lda #0
        sbc &vec+VEC_X
        sta &vec+VEC_X
        lda #0
        sbc &vec+VEC_X+2
        sta &vec+VEC_X+2
        ; Y = -Y
        sec
        lda #0
        sbc &vec+VEC_Y
        sta &vec+VEC_Y
        lda #0
        sbc &vec+VEC_Y+2
        sta &vec+VEC_Y+2
        MEND

;-----------------------------------------------------------
; _Vec2Scale - Scale vector by integer
;
; INPUT:
;   &vec = vector (modified in place)
;   A = scale factor (signed integer)
;-----------------------------------------------------------
        MACRO
&lab    _Vec2Scale &vec
&lab    sta @vs_scale
        bmi @vs_neg
        ; Positive scale
        ldx @vs_scale
        beq @vs_zero
        dex
        beq @vs_done            ; Scale = 1, no change
        ; Multiply X
        lda &vec+VEC_X
        sta @vs_xlo
        lda &vec+VEC_X+2
        sta @vs_xhi
        stz @vs_acclo
        stz @vs_acchi
@vs_xmul
        lda @vs_acclo
        clc
        adc @vs_xlo
        sta @vs_acclo
        lda @vs_acchi
        adc @vs_xhi
        sta @vs_acchi
        dex
        bne @vs_xmul
        lda @vs_acclo
        sta &vec+VEC_X
        lda @vs_acchi
        sta &vec+VEC_X+2
        ; Multiply Y
        ldx @vs_scale
        dex
        lda &vec+VEC_Y
        sta @vs_ylo
        lda &vec+VEC_Y+2
        sta @vs_yhi
        stz @vs_acclo
        stz @vs_acchi
@vs_ymul
        lda @vs_acclo
        clc
        adc @vs_ylo
        sta @vs_acclo
        lda @vs_acchi
        adc @vs_yhi
        sta @vs_acchi
        dex
        bne @vs_ymul
        lda @vs_acclo
        sta &vec+VEC_Y
        lda @vs_acchi
        sta &vec+VEC_Y+2
        bra @vs_done
@vs_neg ; Negative scale: negate then scale by abs
        eor #$FFFF
        inc a
        sta @vs_scale
        _Vec2Neg &vec
        lda @vs_scale
        bra @vs_xmul-2          ; Jump to positive multiply
@vs_zero
        _Vec2Init &vec
@vs_done
        bra @vs_exit
@vs_scale ds 2
@vs_xlo ds 2
@vs_xhi ds 2
@vs_ylo ds 2
@vs_yhi ds 2
@vs_acclo ds 2
@vs_acchi ds 2
@vs_exit
        MEND

;-----------------------------------------------------------
; _Vec2Dot - Calculate dot product
;
; INPUT:
;   &a = first vector
;   &b = second vector
;
; OUTPUT:
;   X:A = dot product (32-bit fixed)
;
; Formula: a.x * b.x + a.y * b.y
;-----------------------------------------------------------
        MACRO
&lab    _Vec2Dot &a,&b
&lab    ; Simplified: use integer parts only
        ; x1 * x2
        lda &a+VEC_X+2
        ldx &b+VEC_X+2
        jsr @vd_mul
        sta @vd_acc
        stx @vd_acc+2
        ; y1 * y2
        lda &a+VEC_Y+2
        ldx &b+VEC_Y+2
        jsr @vd_mul
        ; Add
        clc
        adc @vd_acc
        pha
        txa
        adc @vd_acc+2
        tax
        pla
        bra @vd_done
@vd_mul ; Multiply A * X (signed)
        ; Simple multiply
        sta @vd_m1
        stx @vd_m2
        lda #0
        sta @vd_mlo
        sta @vd_mhi
        ldx @vd_m2
        beq @vd_mdn
        bpl @vd_mpos
        ; Negate m2
        txa
        eor #$FFFF
        inc a
        tax
        lda @vd_m1
        eor #$FFFF
        inc a
        sta @vd_m1
@vd_mpos
@vd_mlp clc
        lda @vd_mlo
        adc @vd_m1
        sta @vd_mlo
        lda @vd_mhi
        adc #0
        bpl @vd_msext
        ; Sign extend if m1 was negative
        lda @vd_m1
        bpl @vd_msext
        dec @vd_mhi
        inc @vd_mhi
@vd_msext
        sta @vd_mhi
        dex
        bne @vd_mlp
@vd_mdn lda @vd_mlo
        ldx @vd_mhi
        rts
@vd_acc ds 4
@vd_m1  ds 2
@vd_m2  ds 2
@vd_mlo ds 2
@vd_mhi ds 2
@vd_done
        MEND

;-----------------------------------------------------------
; _Vec2LengthSq - Calculate squared length
;
; INPUT:
;   &vec = vector
;
; OUTPUT:
;   X:A = length squared (32-bit)
;
; Note: Use this for comparisons to avoid square root.
;-----------------------------------------------------------
        MACRO
&lab    _Vec2LengthSq &vec
&lab    _Vec2Dot &vec,&vec
        MEND

;-----------------------------------------------------------
; _Vec2Distance - Calculate distance between points
;
; INPUT:
;   &a = first point/vector
;   &b = second point/vector
;   &temp = temporary vector (8 bytes)
;
; OUTPUT:
;   A = approximate distance (integer)
;
; Uses alpha-beta approximation: max(a,b) + 3/8*min(a,b)
;-----------------------------------------------------------
        MACRO
&lab    _Vec2Distance &a,&b,&temp
&lab    ; Calculate delta
        _Vec2Sub &a,&b,&temp
        ; Get absolute values
        lda &temp+VEC_X+2
        bpl @vdst_xpos
        eor #$FFFF
        inc a
@vdst_xpos
        sta @vdst_dx
        lda &temp+VEC_Y+2
        bpl @vdst_ypos
        eor #$FFFF
        inc a
@vdst_ypos
        sta @vdst_dy
        ; Alpha-beta: max + 3/8*min
        lda @vdst_dx
        cmp @vdst_dy
        bcs @vdst_xmax
        ; Y is max
        lda @vdst_dx
        lsr a
        lsr a                   ; /4
        sta @vdst_t
        lsr a                   ; /8
        clc
        adc @vdst_t             ; 3/8
        clc
        adc @vdst_dy
        bra @vdst_done
@vdst_xmax
        ; X is max
        lda @vdst_dy
        lsr a
        lsr a
        sta @vdst_t
        lsr a
        clc
        adc @vdst_t
        clc
        adc @vdst_dx
@vdst_done
        bra @vdst_exit
@vdst_dx ds 2
@vdst_dy ds 2
@vdst_t ds 2
@vdst_exit
        MEND

;-----------------------------------------------------------
; _Vec2Normalize - Normalize vector to unit length
;
; INPUT:
;   &vec = vector (modified in place)
;
; Uses approximation for speed.
;-----------------------------------------------------------
        MACRO
&lab    _Vec2Normalize &vec
&lab    ; Get absolute values
        lda &vec+VEC_X+2
        bpl @vn_xpos
        eor #$FFFF
        inc a
@vn_xpos
        sta @vn_ax
        lda &vec+VEC_Y+2
        bpl @vn_ypos
        eor #$FFFF
        inc a
@vn_ypos
        sta @vn_ay
        ; Find max for scaling
        lda @vn_ax
        cmp @vn_ay
        bcs @vn_xmax
        lda @vn_ay
@vn_xmax
        sta @vn_max
        beq @vn_done            ; Zero vector
        ; Divide each component by max (approximate normalize)
        ; X = X * 256 / max
        lda &vec+VEC_X+2
        xba                     ; *256
        sta @vn_t
        ; Divide
        ldx #0
@vn_xdiv
        lda @vn_t
        bmi @vn_xneg
        cmp @vn_max
        bcc @vn_xdn
        sec
        sbc @vn_max
        sta @vn_t
        inx
        bra @vn_xdiv
@vn_xneg
        ; Negative
        clc
        adc @vn_max
        sta @vn_t
        dex
        bra @vn_xdiv
@vn_xdn stx &vec+VEC_X+2
        stz &vec+VEC_X
        ; Y = Y * 256 / max
        lda &vec+VEC_Y+2
        xba
        sta @vn_t
        ldx #0
@vn_ydiv
        lda @vn_t
        bmi @vn_yneg
        cmp @vn_max
        bcc @vn_ydn
        sec
        sbc @vn_max
        sta @vn_t
        inx
        bra @vn_ydiv
@vn_yneg
        clc
        adc @vn_max
        sta @vn_t
        dex
        bra @vn_ydiv
@vn_ydn stx &vec+VEC_Y+2
        stz &vec+VEC_Y
@vn_done
        bra @vn_exit
@vn_ax  ds 2
@vn_ay  ds 2
@vn_max ds 2
@vn_t   ds 2
@vn_exit
        MEND

;-----------------------------------------------------------
; _Vec2Reflect - Reflect vector off surface
;
; INPUT:
;   &vec = incoming vector (modified in place)
;   &normal = surface normal (unit vector)
;
; Formula: v - 2*(v.n)*n
;-----------------------------------------------------------
        MACRO
&lab    _Vec2Reflect &vec,&normal
&lab    ; Calculate dot product v.n
        _Vec2Dot &vec,&normal
        ; Scale by 2
        asl a
        sta @vr_dot
        txa
        rol a
        sta @vr_dot+2
        ; Multiply normal by 2*dot
        lda @vr_dot+2           ; Use integer part
        sta @vr_scale
        _Vec2Copy &normal,@vr_temp
        lda @vr_scale
        _Vec2Scale @vr_temp
        ; Subtract from vec
        _Vec2Sub &vec,@vr_temp,&vec
        bra @vr_done
@vr_dot ds 4
@vr_scale ds 2
@vr_temp ds VEC_SIZE
@vr_done
        MEND

;-----------------------------------------------------------
; _Vec2Perp - Get perpendicular vector
;
; INPUT:
;   &vec = vector (modified in place)
;
; Returns 90-degree counterclockwise rotation: (-y, x)
;-----------------------------------------------------------
        MACRO
&lab    _Vec2Perp &vec
&lab    ; temp = x
        lda &vec+VEC_X
        sta @vp_tx
        lda &vec+VEC_X+2
        sta @vp_tx+2
        ; x = -y
        sec
        lda #0
        sbc &vec+VEC_Y
        sta &vec+VEC_X
        lda #0
        sbc &vec+VEC_Y+2
        sta &vec+VEC_X+2
        ; y = temp (old x)
        lda @vp_tx
        sta &vec+VEC_Y
        lda @vp_tx+2
        sta &vec+VEC_Y+2
        bra @vp_done
@vp_tx  ds 4
@vp_done
        MEND


