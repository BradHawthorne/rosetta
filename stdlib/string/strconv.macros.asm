;-----------------------------------------------------------
; strconv.macros.asm - String/Number Conversion
; Part of the Rosetta Standard Library
;
; Provides number-to-string and string-to-number conversion:
; - Decimal conversion (signed/unsigned)
; - Hexadecimal conversion
; - Binary conversion
; - Formatted output
;-----------------------------------------------------------

;-----------------------------------------------------------
; _Dec16ToStr - Convert 16-bit unsigned to decimal string
;
; INPUT:
;   A = 16-bit unsigned value
;   &dst = destination buffer (6 bytes min)
;
; OUTPUT:
;   Y = string length
;
; Converts value to null-terminated decimal string.
;-----------------------------------------------------------
        MACRO
&lab    _Dec16ToStr &dst
&lab    sta @d2s_val
        stz @d2s_len
        ; Handle zero case
        cmp #0
        bne @d2s_start
        lda #'0'
        sta &dst
        stz &dst+1
        ldy #1
        bra @d2s_done
@d2s_start
        ; Extract digits (reverse order)
        ldy #0
@d2s_loop
        lda @d2s_val
        beq @d2s_reverse
        ; Divide by 10
        stz @d2s_quot
        ldx #16
@d2s_div
        asl @d2s_val
        rol @d2s_quot
        lda @d2s_quot
        sec
        sbc #10
        bcc @d2s_dnext
        sta @d2s_quot
        inc @d2s_val
@d2s_dnext
        dex
        bne @d2s_div
        ; Remainder in @d2s_quot, quotient in @d2s_val
        lda @d2s_quot
        clc
        adc #'0'
        sta @d2s_buf,y
        iny
        lda @d2s_val
        sta @d2s_val
        bra @d2s_loop
@d2s_reverse
        ; Reverse digits into destination
        sty @d2s_len
        ldx #0
@d2s_rev
        dey
        bmi @d2s_term
        lda @d2s_buf,y
        sta &dst,x
        inx
        bra @d2s_rev
@d2s_term
        lda #0
        sta &dst,x
        ldy @d2s_len
@d2s_done
        bra @d2s_exit
@d2s_val ds 2
@d2s_quot ds 2
@d2s_len ds 2
@d2s_buf ds 6
@d2s_exit
        MEND

;-----------------------------------------------------------
; _Dec16SToStr - Convert 16-bit signed to decimal string
;
; INPUT:
;   A = 16-bit signed value
;   &dst = destination buffer (7 bytes min)
;
; OUTPUT:
;   Y = string length
;
; Handles negative numbers with leading '-'.
;-----------------------------------------------------------
        MACRO
&lab    _Dec16SToStr &dst
&lab    sta @ds2s_val
        ; Check sign
        bpl @ds2s_pos
        ; Negative - store minus sign
        lda #'-'
        sta &dst
        ; Negate value
        lda @ds2s_val
        eor #$FFFF
        inc a
        _Dec16ToStr &dst+1
        iny                     ; Include minus sign
        bra @ds2s_done
@ds2s_pos
        _Dec16ToStr &dst
@ds2s_done
        bra @ds2s_exit
@ds2s_val ds 2
@ds2s_exit
        MEND

;-----------------------------------------------------------
; _Hex8ToStr - Convert 8-bit to 2-char hex string
;
; INPUT:
;   A = 8-bit value (in low byte)
;   &dst = destination buffer (3 bytes min)
;
; OUTPUT:
;   Destination contains 2 hex chars + null
;-----------------------------------------------------------
        MACRO
&lab    _Hex8ToStr &dst
&lab    sta @h8s_val
        ; High nibble
        lsr a
        lsr a
        lsr a
        lsr a
        and #$0F
        cmp #10
        bcc @h8s_hi09
        clc
        adc #'A'-10
        bra @h8s_histore
@h8s_hi09
        clc
        adc #'0'
@h8s_histore
        sta &dst
        ; Low nibble
        lda @h8s_val
        and #$0F
        cmp #10
        bcc @h8s_lo09
        clc
        adc #'A'-10
        bra @h8s_lostore
@h8s_lo09
        clc
        adc #'0'
@h8s_lostore
        sta &dst+1
        stz &dst+2
        bra @h8s_exit
@h8s_val ds 2
@h8s_exit
        MEND

;-----------------------------------------------------------
; _Hex16ToStr - Convert 16-bit to 4-char hex string
;
; INPUT:
;   A = 16-bit value
;   &dst = destination buffer (5 bytes min)
;
; OUTPUT:
;   Destination contains 4 hex chars + null
;-----------------------------------------------------------
        MACRO
&lab    _Hex16ToStr &dst
&lab    sta @h16s_val
        ; High byte
        xba
        and #$FF
        _Hex8ToStr &dst
        ; Low byte
        lda @h16s_val
        and #$FF
        _Hex8ToStr &dst+2
        stz &dst+4
        bra @h16s_exit
@h16s_val ds 2
@h16s_exit
        MEND

;-----------------------------------------------------------
; _Bin8ToStr - Convert 8-bit to 8-char binary string
;
; INPUT:
;   A = 8-bit value (in low byte)
;   &dst = destination buffer (9 bytes min)
;
; OUTPUT:
;   Destination contains 8 binary chars + null
;-----------------------------------------------------------
        MACRO
&lab    _Bin8ToStr &dst
&lab    sta @b8s_val
        ldx #7
@b8s_loop
        lda @b8s_val
        and #1
        clc
        adc #'0'
        sta &dst,x
        lsr @b8s_val
        dex
        bpl @b8s_loop
        stz &dst+8
        bra @b8s_exit
@b8s_val ds 2
@b8s_exit
        MEND

;-----------------------------------------------------------
; _StrToDec16 - Parse decimal string to 16-bit unsigned
;
; INPUT:
;   &src = null-terminated decimal string
;
; OUTPUT:
;   A = parsed value
;   C = set if error (invalid char or overflow)
;-----------------------------------------------------------
        MACRO
&lab    _StrToDec16 &src
&lab    stz @s2d_val
        ldy #0
        ; Skip leading spaces
@s2d_skip
        lda &src,y
        and #$FF
        cmp #' '
        bne @s2d_parse
        iny
        bra @s2d_skip
@s2d_parse
        lda &src,y
        and #$FF
        beq @s2d_ok             ; End of string
        cmp #'0'
        bcc @s2d_err
        cmp #'9'+1
        bcs @s2d_err
        ; Digit found - multiply current by 10 and add
        sec
        sbc #'0'
        sta @s2d_digit
        ; val = val * 10
        lda @s2d_val
        asl a
        sta @s2d_tmp            ; *2
        asl a
        asl a                   ; *8
        clc
        adc @s2d_tmp            ; *10
        bcs @s2d_err            ; Overflow
        ; Add digit
        clc
        adc @s2d_digit
        bcs @s2d_err            ; Overflow
        sta @s2d_val
        iny
        bra @s2d_parse
@s2d_ok
        lda @s2d_val
        clc
        bra @s2d_done
@s2d_err
        lda @s2d_val
        sec
@s2d_done
        bra @s2d_exit
@s2d_val ds 2
@s2d_digit ds 2
@s2d_tmp ds 2
@s2d_exit
        MEND

;-----------------------------------------------------------
; _StrToHex16 - Parse hex string to 16-bit
;
; INPUT:
;   &src = null-terminated hex string (with or without $)
;
; OUTPUT:
;   A = parsed value
;   C = set if error
;-----------------------------------------------------------
        MACRO
&lab    _StrToHex16 &src
&lab    stz @s2h_val
        ldy #0
        ; Skip leading spaces
@s2h_skip
        lda &src,y
        and #$FF
        cmp #' '
        bne @s2h_chkpfx
        iny
        bra @s2h_skip
@s2h_chkpfx
        ; Skip optional $ prefix
        cmp #'$'
        bne @s2h_parse
        iny
@s2h_parse
        lda &src,y
        and #$FF
        beq @s2h_ok
        ; Check 0-9
        cmp #'0'
        bcc @s2h_err
        cmp #'9'+1
        bcc @s2h_digit09
        ; Check A-F
        cmp #'A'
        bcc @s2h_err
        cmp #'F'+1
        bcc @s2h_digitAF
        ; Check a-f
        cmp #'a'
        bcc @s2h_err
        cmp #'f'+1
        bcs @s2h_err
        sec
        sbc #'a'-10
        bra @s2h_add
@s2h_digitAF
        sec
        sbc #'A'-10
        bra @s2h_add
@s2h_digit09
        sec
        sbc #'0'
@s2h_add
        sta @s2h_digit
        ; val = val * 16 + digit
        lda @s2h_val
        asl a
        asl a
        asl a
        asl a
        bcs @s2h_err            ; Overflow
        clc
        adc @s2h_digit
        sta @s2h_val
        iny
        bra @s2h_parse
@s2h_ok
        lda @s2h_val
        clc
        bra @s2h_done
@s2h_err
        lda @s2h_val
        sec
@s2h_done
        bra @s2h_exit
@s2h_val ds 2
@s2h_digit ds 2
@s2h_exit
        MEND

;-----------------------------------------------------------
; _StrToBin8 - Parse binary string to 8-bit
;
; INPUT:
;   &src = null-terminated binary string (0s and 1s)
;
; OUTPUT:
;   A = parsed value (8-bit in low byte)
;   C = set if error
;-----------------------------------------------------------
        MACRO
&lab    _StrToBin8 &src
&lab    stz @s2b_val
        ldy #0
        ldx #0                  ; Bit counter
        ; Skip leading spaces
@s2b_skip
        lda &src,y
        and #$FF
        cmp #' '
        bne @s2b_chkpfx
        iny
        bra @s2b_skip
@s2b_chkpfx
        ; Skip optional % prefix
        cmp #'%'
        bne @s2b_parse
        iny
@s2b_parse
        lda &src,y
        and #$FF
        beq @s2b_ok
        cmp #'0'
        beq @s2b_zero
        cmp #'1'
        bne @s2b_err
        ; Shift in a 1
        lda @s2b_val
        asl a
        ora #1
        sta @s2b_val
        bra @s2b_next
@s2b_zero
        lda @s2b_val
        asl a
        sta @s2b_val
@s2b_next
        inx
        cpx #8
        bcs @s2b_ok             ; Max 8 bits
        iny
        bra @s2b_parse
@s2b_ok
        lda @s2b_val
        and #$FF
        clc
        bra @s2b_done
@s2b_err
        lda @s2b_val
        sec
@s2b_done
        bra @s2b_exit
@s2b_val ds 2
@s2b_exit
        MEND

;-----------------------------------------------------------
; _FormatDec - Format number with padding
;
; INPUT:
;   A = 16-bit value
;   &dst = destination buffer
;   &width = minimum width
;   &padchar = padding character ('0' or ' ')
;
; OUTPUT:
;   Y = string length
;-----------------------------------------------------------
        MACRO
&lab    _FormatDec &dst,&width,&padchar
&lab    sta @fd_val
        ; First convert to string in temp buffer
        _Dec16ToStr @fd_buf
        sty @fd_len
        ; Calculate padding needed
        lda #&width
        sec
        sbc @fd_len
        bcc @fd_copy            ; No padding needed
        beq @fd_copy
        sta @fd_pad
        ; Add padding
        ldy #0
@fd_padloop
        lda #&padchar
        sta &dst,y
        iny
        dec @fd_pad
        bne @fd_padloop
        ; Copy digits
        ldx #0
@fd_copypad
        lda @fd_buf,x
        beq @fd_term
        sta &dst,y
        iny
        inx
        bra @fd_copypad
@fd_term
        stz &dst,y
        bra @fd_done
@fd_copy
        ; Just copy without padding
        ldy #0
@fd_cloop
        lda @fd_buf,y
        sta &dst,y
        beq @fd_len2
        iny
        bra @fd_cloop
@fd_len2
        ; Y has length
@fd_done
        bra @fd_exit
@fd_val ds 2
@fd_len ds 2
@fd_pad ds 2
@fd_buf ds 8
@fd_exit
        MEND

;-----------------------------------------------------------
; _FormatHex - Format hex with optional prefix
;
; INPUT:
;   A = 16-bit value
;   &dst = destination buffer
;   &prefix = 1 to add '$' prefix, 0 for no prefix
;
; OUTPUT:
;   Destination contains hex string + null
;-----------------------------------------------------------
        MACRO
&lab    _FormatHex &dst,&prefix
&lab    sta @fh_val
        ldy #0
        lda #&prefix
        beq @fh_noprefix
        lda #'$'
        sta &dst
        ldy #1
@fh_noprefix
        lda @fh_val
        _Hex16ToStr &dst,y
        bra @fh_exit
@fh_val ds 2
@fh_exit
        MEND




