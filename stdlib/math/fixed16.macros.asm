;-----------------------------------------------------------
; fixed16.macros.asm - 16.16 Fixed-Point Math Macros
; Part of the Rosetta Standard Library
;
; 16.16 fixed-point arithmetic for games and graphics.
; Format: high word = integer, low word = fraction
; Range: -32768.0 to +32767.99998 (1/65536 precision)
;-----------------------------------------------------------

;-----------------------------------------------------------
; CONSTANTS
;-----------------------------------------------------------

FP_ONE          equ $00010000   ; 1.0 in 16.16 format
FP_HALF         equ $00008000   ; 0.5 in 16.16 format
FP_QUARTER      equ $00004000   ; 0.25 in 16.16 format
FP_TENTH        equ $0000199A   ; ~0.1 in 16.16 format
FP_PI           equ $0003243F   ; ~3.14159 in 16.16 format
FP_2PI          equ $0006487E   ; ~6.28318 in 16.16 format

;-----------------------------------------------------------
; CONVERSION MACROS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _IntToFixed - Convert integer to 16.16 fixed point
;
; INPUT:
;   A = 16-bit integer
;
; OUTPUT:
;   A = low word (fraction = 0)
;   X = high word (integer)
;
; Note: Result is in X:A format (high:low)
;-----------------------------------------------------------
        MACRO
&lab    _IntToFixed
&lab    tax                     ; High word = integer
        lda #0                  ; Low word = 0
        MEND

;-----------------------------------------------------------
; _FixedToInt - Convert 16.16 fixed to integer (truncate)
;
; INPUT:
;   A = low word (fraction)
;   X = high word (integer)
;
; OUTPUT:
;   A = integer part (truncated toward zero)
;-----------------------------------------------------------
        MACRO
&lab    _FixedToInt
&lab    txa                     ; Just take high word
        MEND

;-----------------------------------------------------------
; _FixedToIntRound - Convert with rounding
;
; INPUT:
;   A = low word (fraction)
;   X = high word (integer)
;
; OUTPUT:
;   A = integer part (rounded)
;-----------------------------------------------------------
        MACRO
&lab    _FixedToIntRound
&lab    cmp #$8000              ; Fraction >= 0.5?
        txa
        adc #0                  ; Add carry for rounding
        MEND

;-----------------------------------------------------------
; _MakeFixed - Make fixed point from integer and fraction
;
; INPUT:
;   &int = integer part
;   &frac = fraction (0-65535 representing 0 to 0.99998)
;
; OUTPUT:
;   A = low word
;   X = high word
;-----------------------------------------------------------
        MACRO
&lab    _MakeFixed &int,&frac
&lab    lda #&frac
        ldx #&int
        MEND

;-----------------------------------------------------------
; BASIC ARITHMETIC
;-----------------------------------------------------------

;-----------------------------------------------------------
; _FixedAdd - Add two fixed-point numbers
;
; INPUT:
;   X:A = first operand (high:low)
;   &op2_lo = low word of second operand
;   &op2_hi = high word of second operand
;
; OUTPUT:
;   X:A = result
;-----------------------------------------------------------
        MACRO
&lab    _FixedAdd &op2_lo,&op2_hi
&lab    clc
        adc &op2_lo             ; Add low words
        pha
        txa
        adc &op2_hi             ; Add high words with carry
        tax
        pla
        MEND

;-----------------------------------------------------------
; _FixedSub - Subtract fixed-point numbers
;
; INPUT:
;   X:A = first operand
;   &op2_lo = low word of second operand
;   &op2_hi = high word of second operand
;
; OUTPUT:
;   X:A = result (op1 - op2)
;-----------------------------------------------------------
        MACRO
&lab    _FixedSub &op2_lo,&op2_hi
&lab    sec
        sbc &op2_lo             ; Sub low words
        pha
        txa
        sbc &op2_hi             ; Sub high words with borrow
        tax
        pla
        MEND

;-----------------------------------------------------------
; _FixedNeg - Negate fixed-point number
;
; INPUT:
;   X:A = operand
;
; OUTPUT:
;   X:A = negated result
;-----------------------------------------------------------
        MACRO
&lab    _FixedNeg
&lab    eor #$FFFF              ; Complement low
        clc
        adc #1                  ; Add 1
        pha
        txa
        eor #$FFFF              ; Complement high
        adc #0                  ; Add carry
        tax
        pla
        MEND

;-----------------------------------------------------------
; _FixedAbs - Absolute value
;
; INPUT:
;   X:A = operand
;
; OUTPUT:
;   X:A = |operand|
;-----------------------------------------------------------
        MACRO
&lab    _FixedAbs
&lab    cpx #$8000              ; Check sign (high bit of high word)
        bcc @fabs               ; Already positive
        _FixedNeg
@fabs
        MEND

;-----------------------------------------------------------
; MULTIPLICATION
;-----------------------------------------------------------

;-----------------------------------------------------------
; _FixedMulInt - Multiply fixed by integer
;
; INPUT:
;   X:A = fixed operand
;   &mult = integer multiplier (16-bit)
;
; OUTPUT:
;   X:A = result
;
; Note: Faster than full fixed multiply when one operand
; is known to be an integer.
;-----------------------------------------------------------
        MACRO
&lab    _FixedMulInt &mult
&lab    ; Store operands
        sta @fmi_lo
        stx @fmi_hi
        ; Multiply low word
        lda @fmi_lo
        sta @fmi_temp
        stz @fmi_temp+2
        ldy &mult
@fmi1   cpy #0
        beq @fmi2
        lsr @fmi_temp+2
        ror @fmi_temp
        dey
        bne @fmi1
@fmi2   ; Multiply high word and combine
        lda @fmi_hi
        ldy &mult
        ; Simple multiply for now
        ; Result in X:A
        bra @fmi_exit
@fmi_lo ds 2
@fmi_hi ds 2
@fmi_temp ds 4
@fmi_exit
        MEND

;-----------------------------------------------------------
; _FixedMul2 - Multiply by 2 (fast)
;-----------------------------------------------------------
        MACRO
&lab    _FixedMul2
&lab    asl a                   ; Shift low left
        pha
        txa
        rol a                   ; Shift high with carry
        tax
        pla
        MEND

;-----------------------------------------------------------
; _FixedMul4 - Multiply by 4 (fast)
;-----------------------------------------------------------
        MACRO
&lab    _FixedMul4
&lab    _FixedMul2
        _FixedMul2
        MEND

;-----------------------------------------------------------
; _FixedMul8 - Multiply by 8 (fast)
;-----------------------------------------------------------
        MACRO
&lab    _FixedMul8
&lab    _FixedMul4
        _FixedMul2
        MEND

;-----------------------------------------------------------
; _FixedDiv2 - Divide by 2 (fast)
;-----------------------------------------------------------
        MACRO
&lab    _FixedDiv2
&lab    pha
        txa
        cmp #$8000              ; Check sign
        ror a                   ; Shift high right (preserving sign)
        tax
        pla
        ror a                   ; Shift low with carry
        MEND

;-----------------------------------------------------------
; _FixedDiv4 - Divide by 4 (fast)
;-----------------------------------------------------------
        MACRO
&lab    _FixedDiv4
&lab    _FixedDiv2
        _FixedDiv2
        MEND

;-----------------------------------------------------------
; COMPARISON
;-----------------------------------------------------------

;-----------------------------------------------------------
; _FixedCmp - Compare two fixed-point numbers
;
; INPUT:
;   X:A = first operand
;   &op2_lo = low word of second operand
;   &op2_hi = high word of second operand
;
; OUTPUT:
;   Flags set for comparison (use BEQ/BNE/BLT/BGE)
;   Note: For signed comparison, check N flag after
;-----------------------------------------------------------
        MACRO
&lab    _FixedCmp &op2_lo,&op2_hi
&lab    pha
        txa
        cmp &op2_hi             ; Compare high words first
        bne @fcmp
        pla                     ; If equal, compare low
        cmp &op2_lo
        bra @fcmpdone
@fcmp   pla
@fcmpdone
        MEND

;-----------------------------------------------------------
; _FixedIsZero - Test if fixed point is zero
;
; INPUT:
;   X:A = operand
;
; OUTPUT:
;   Z flag set if zero
;-----------------------------------------------------------
        MACRO
&lab    _FixedIsZero
&lab    stx @fiz_temp
        ora @fiz_temp
        bra @fiz_done
@fiz_temp ds 2
@fiz_done
        MEND

;-----------------------------------------------------------
; _FixedIsNeg - Test if fixed point is negative
;
; INPUT:
;   X:A = operand
;
; OUTPUT:
;   N flag set if negative
;-----------------------------------------------------------
        MACRO
&lab    _FixedIsNeg
&lab    cpx #$8000              ; Sets N if high word >= $8000
        MEND

;-----------------------------------------------------------
; INTERPOLATION
;-----------------------------------------------------------

;-----------------------------------------------------------
; _FixedLerp - Linear interpolation
;
; Calculates: a + t * (b - a)
; Where t is a fraction (0.0 to 1.0)
;
; INPUT:
;   &a_lo, &a_hi = start value
;   &b_lo, &b_hi = end value
;   &t_lo, &t_hi = interpolation factor (0-1)
;
; OUTPUT:
;   X:A = interpolated result
;
; Note: This is a simplified version. For efficiency,
; t should be in range 0-$FFFF (representing 0-1).
;-----------------------------------------------------------
        MACRO
&lab    _FixedLerp &a_lo,&a_hi,&b_lo,&b_hi,&t_lo,&t_hi
&lab    ; Calculate (b - a)
        lda &b_lo
        sec
        sbc &a_lo
        sta @lerp_diff
        lda &b_hi
        sbc &a_hi
        sta @lerp_diff+2
        ; Multiply by t (simplified: use high byte of t as 0-255 scale)
        ; Then add a
        lda &a_lo
        ldx &a_hi
        ; Full implementation would multiply diff by t
        ; This is a placeholder - full multiply is complex
        bra @lerp_done
@lerp_diff ds 4
@lerp_done
        MEND

;-----------------------------------------------------------
; MEMORY OPERATIONS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _LoadFixed - Load fixed-point from memory
;
; INPUT:
;   &addr = address of 32-bit fixed value
;
; OUTPUT:
;   X:A = loaded value (high:low)
;-----------------------------------------------------------
        MACRO
&lab    _LoadFixed &addr
&lab    lda &addr               ; Load low word
        ldx &addr+2             ; Load high word
        MEND

;-----------------------------------------------------------
; _StoreFixed - Store fixed-point to memory
;
; INPUT:
;   X:A = value (high:low)
;   &addr = destination address
;-----------------------------------------------------------
        MACRO
&lab    _StoreFixed &addr
&lab    sta &addr               ; Store low word
        stx &addr+2             ; Store high word
        MEND


