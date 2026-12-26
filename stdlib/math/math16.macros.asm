;-----------------------------------------------------------
; math16.macros.asm - 16-bit Math Macros
; Part of the Rosetta Standard Library
;
; These macros provide efficient 16-bit math operations
; for the 65816 processor.
;-----------------------------------------------------------

;-----------------------------------------------------------
; _Negate16 - Negate 16-bit value in A
;
; INPUT:
;   A = value to negate
;
; OUTPUT:
;   A = -value (two's complement)
;
; CLOBBERS: none
;-----------------------------------------------------------
        MACRO
&lab    _Negate16
&lab    eor #$FFFF
        inc a
        MEND

;-----------------------------------------------------------
; _Abs16 - Absolute value of 16-bit signed value in A
;
; INPUT:
;   A = signed value
;
; OUTPUT:
;   A = |value|
;
; CLOBBERS: none
;-----------------------------------------------------------
        MACRO
&lab    _Abs16
&lab    bpl @done&SESSION
        eor #$FFFF
        inc a
@done
        MEND

;-----------------------------------------------------------
; _Min16 - Minimum of two 16-bit unsigned values
;
; INPUT:
;   A = first value
;   &val = second value
;
; OUTPUT:
;   A = min(A, &val)
;
; CLOBBERS: none
;-----------------------------------------------------------
        MACRO
&lab    _Min16 &val
&lab    cmp &val
        bcc @done
        lda &val
@done
        MEND

;-----------------------------------------------------------
; _Max16 - Maximum of two 16-bit unsigned values
;
; INPUT:
;   A = first value
;   &val = second value
;
; OUTPUT:
;   A = max(A, &val)
;
; CLOBBERS: none
;-----------------------------------------------------------
        MACRO
&lab    _Max16 &val
&lab    cmp &val
        bcs @done
        lda &val
@done
        MEND

;-----------------------------------------------------------
; _SignExtend8to16 - Sign extend 8-bit value to 16-bit
;
; INPUT:
;   A = 8-bit value (in low byte, high byte ignored)
;
; OUTPUT:
;   A = 16-bit sign-extended value
;
; CLOBBERS: none
;-----------------------------------------------------------
        MACRO
&lab    _SignExtend8to16
&lab    and #$00FF
        bit #$0080
        beq @done
        ora #$FF00
@done
        MEND

;-----------------------------------------------------------
; _Mul16x8 - Multiply 16-bit by 8-bit (result in A:X)
;
; INPUT:
;   A = 16-bit multiplicand
;   &mult = 8-bit multiplier (byte)
;
; OUTPUT:
;   A = high 16 bits of 24-bit result
;   X = low 16 bits of result
;
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _Mul16x8 &mult
&lab    ldx &mult
        stx @mult+1
        sta @mcand+1
        stz @result
        stz @result+2
        ldx #8
@loop
        lsr @mult+1
        bcc @skip
        clc
        lda @result
        adc @mcand+1
        sta @result
        lda @result+2
        adc #0
        sta @result+2
@skip
        asl @mcand+1
        rol @result+2
        dex
        bne @loop
        ldx @result
        lda @result+2
        bra @exit
@mult DC.B 0
@mcand DC.W 0
@result DC.L 0
@exit
        MEND

;-----------------------------------------------------------
; _Div16 - Divide 16-bit by 16-bit
;
; INPUT:
;   A = dividend
;   &divisor = divisor
;
; OUTPUT:
;   A = quotient
;   X = remainder
;   Carry = set if division by zero
;
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _Div16 &divisor
&lab    ldx &divisor
        beq @divzero
        sta @dividend
        stx @divisor
        stz @remain
        ldx #16
@loop
        asl @dividend
        rol @remain
        sec
        lda @remain
        sbc @divisor
        bcc @skip
        sta @remain
        inc @dividend
@skip
        dex
        bne @loop
        lda @dividend
        ldx @remain
        clc
        bra @exit
@divzero
        sec
        bra @exit
@dividend DC.W 0
@divisor DC.W 0
@remain DC.W 0
@exit
        MEND

;-----------------------------------------------------------
; _Mul2 - Multiply A by 2 (fast)
;
; INPUT:
;   A = value
;
; OUTPUT:
;   A = value * 2
;   Carry = overflow
;
; CLOBBERS: none
;-----------------------------------------------------------
        MACRO
&lab    _Mul2
&lab    asl a
        MEND

;-----------------------------------------------------------
; _Mul4 - Multiply A by 4 (fast)
;
; INPUT:
;   A = value
;
; OUTPUT:
;   A = value * 4
;   Carry = overflow
;
; CLOBBERS: none
;-----------------------------------------------------------
        MACRO
&lab    _Mul4
&lab    asl a
        asl a
        MEND

;-----------------------------------------------------------
; _Mul8 - Multiply A by 8 (fast)
;
; INPUT:
;   A = value
;
; OUTPUT:
;   A = value * 8
;   Carry = overflow
;
; CLOBBERS: none
;-----------------------------------------------------------
        MACRO
&lab    _Mul8
&lab    asl a
        asl a
        asl a
        MEND

;-----------------------------------------------------------
; _Mul16 - Multiply A by 16 (fast)
;
; INPUT:
;   A = value
;
; OUTPUT:
;   A = value * 16
;   Carry = overflow
;
; CLOBBERS: none
;-----------------------------------------------------------
        MACRO
&lab    _Mul16
&lab    asl a
        asl a
        asl a
        asl a
        MEND

;-----------------------------------------------------------
; _Div2 - Divide A by 2 (fast, unsigned)
;
; INPUT:
;   A = value
;
; OUTPUT:
;   A = value / 2
;   Carry = remainder (0 or 1)
;
; CLOBBERS: none
;-----------------------------------------------------------
        MACRO
&lab    _Div2
&lab    lsr a
        MEND

;-----------------------------------------------------------
; _Div4 - Divide A by 4 (fast, unsigned)
;
; INPUT:
;   A = value
;
; OUTPUT:
;   A = value / 4
;
; CLOBBERS: none
;-----------------------------------------------------------
        MACRO
&lab    _Div4
&lab    lsr a
        lsr a
        MEND

;-----------------------------------------------------------
; _Div8 - Divide A by 8 (fast, unsigned)
;
; INPUT:
;   A = value
;
; OUTPUT:
;   A = value / 8
;
; CLOBBERS: none
;-----------------------------------------------------------
        MACRO
&lab    _Div8
&lab    lsr a
        lsr a
        lsr a
        MEND

;-----------------------------------------------------------
; _Div16 - Divide A by 16 (fast, unsigned)
;
; INPUT:
;   A = value
;
; OUTPUT:
;   A = value / 16
;
; CLOBBERS: none
;-----------------------------------------------------------
        MACRO
&lab    _Div16Fast
&lab    lsr a
        lsr a
        lsr a
        lsr a
        MEND

;-----------------------------------------------------------
; _Clamp16 - Clamp value to range
;
; INPUT:
;   A = value
;   &min = minimum value
;   &max = maximum value
;
; OUTPUT:
;   A = clamped value (min <= result <= max)
;
; CLOBBERS: none
;-----------------------------------------------------------
        MACRO
&lab    _Clamp16 &min,&max
&lab    cmp &min
        bcs @chkmax
        lda &min
        bra @done
@chkmax
        cmp &max
        bcc @done
        beq @done
        lda &max
@done
        MEND

;-----------------------------------------------------------
; _Swap16 - Swap A and X registers
;
; INPUT:
;   A = first value
;   X = second value
;
; OUTPUT:
;   A = original X
;   X = original A
;
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _Swap16
&lab    pha
        txa
        plx
        MEND

;-----------------------------------------------------------
; _Inc16 - Increment 16-bit memory location
;
; INPUT:
;   &addr = address of 16-bit value
;
; OUTPUT:
;   Memory at &addr incremented
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _Inc16 &addr
&lab    lda &addr
        inc a
        sta &addr
        MEND

;-----------------------------------------------------------
; _Dec16 - Decrement 16-bit memory location
;
; INPUT:
;   &addr = address of 16-bit value
;
; OUTPUT:
;   Memory at &addr decremented
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _Dec16 &addr
&lab    lda &addr
        dec a
        sta &addr
        MEND

;-----------------------------------------------------------
; _Add16Mem - Add 16-bit immediate to memory
;
; INPUT:
;   &addr = address of 16-bit value
;   &val = value to add
;
; OUTPUT:
;   Memory at &addr += &val
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _Add16Mem &addr,&val
&lab    clc
        lda &addr
        adc #&val
        sta &addr
        MEND

;-----------------------------------------------------------
; _Sub16Mem - Subtract 16-bit immediate from memory
;
; INPUT:
;   &addr = address of 16-bit value
;   &val = value to subtract
;
; OUTPUT:
;   Memory at &addr -= &val
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _Sub16Mem &addr,&val
&lab    sec
        lda &addr
        sbc #&val
        sta &addr
        MEND

