;-----------------------------------------------------------
; string.macros.asm - String Manipulation Macros
; Part of the Rosetta Standard Library
;
; These macros provide common string operations for
; null-terminated (C) and length-prefixed (Pascal) strings.
;-----------------------------------------------------------

;-----------------------------------------------------------
; _StrLen - Get length of null-terminated string
;
; INPUT:
;   &str = pointer to string (must be in same bank)
;
; OUTPUT:
;   A = string length (0-65535)
;   Y = points past null terminator
;
; CLOBBERS: A, Y
;-----------------------------------------------------------
        MACRO
&lab    _StrLen &str
&lab    ldy #0
@loop
        lda &str,y
        and #$00FF
        beq @done
        iny
        bne @loop
@done
        tya
        MEND

;-----------------------------------------------------------
; _PStrLen - Get length of Pascal string
;
; INPUT:
;   &str = pointer to Pascal string
;
; OUTPUT:
;   A = string length (from first byte)
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _PStrLen &str
&lab    lda &str
        and #$00FF
        MEND

;-----------------------------------------------------------
; _StrCpy - Copy null-terminated string
;
; INPUT:
;   &src = source string pointer
;   &dst = destination pointer
;
; OUTPUT:
;   Y = bytes copied (including null)
;
; CLOBBERS: A, Y
;-----------------------------------------------------------
        MACRO
&lab    _StrCpy &src,&dst
&lab    ldy #0
@loop
        lda &src,y
        sta &dst,y
        and #$00FF
        beq @done
        iny
        bne @loop
@done
        iny
        MEND

;-----------------------------------------------------------
; _StrCat - Concatenate null-terminated strings
;
; INPUT:
;   &dst = destination string (will be appended to)
;   &src = source string to append
;
; OUTPUT:
;   Y = final string length
;
; CLOBBERS: A, X, Y
;-----------------------------------------------------------
        MACRO
&lab    _StrCat &dst,&src
&lab    ; Find end of dst
        ldy #0
@find
        lda &dst,y
        and #$00FF
        beq @copy
        iny
        bne @find
@copy
        ; Y = position to start copying
        ldx #0
@loop
        lda &src,x
        sta &dst,y
        and #$00FF
        beq @done
        inx
        iny
        bne @loop
@done
        MEND

;-----------------------------------------------------------
; _StrCmp - Compare two null-terminated strings
;
; INPUT:
;   &str1 = first string pointer
;   &str2 = second string pointer
;
; OUTPUT:
;   A = 0 if equal
;   A < 0 if str1 < str2
;   A > 0 if str1 > str2
;   Z flag = set if equal
;
; CLOBBERS: A, Y
;-----------------------------------------------------------
        MACRO
&lab    _StrCmp &str1,&str2
&lab    ldy #0
@loop
        lda &str1,y
        and #$00FF
        beq @check2
        cmp &str2,y
        bne @diff
        iny
        bne @loop
@check2
        ; str1 ended, check if str2 also ended
        lda &str2,y
        and #$00FF
        bra @exit
@diff
        sec
        sbc &str2,y
@exit
        MEND

;-----------------------------------------------------------
; _StrChr - Find character in string
;
; INPUT:
;   &str = string pointer
;   &char = character to find (byte)
;
; OUTPUT:
;   Y = index of character (or -1 if not found)
;   Carry = clear if found, set if not found
;
; CLOBBERS: A, Y
;-----------------------------------------------------------
        MACRO
&lab    _StrChr &str,&char
&lab    ldy #0
@loop
        lda &str,y
        and #$00FF
        beq @notfound
        cmp &char
        beq @found
        iny
        bne @loop
@notfound
        ldy #$FFFF
        sec
        bra @exit
@found
        clc
@exit
        MEND

;-----------------------------------------------------------
; _ToUpper - Convert character to uppercase
;
; INPUT:
;   A = character (low byte)
;
; OUTPUT:
;   A = uppercase character
;
; CLOBBERS: none
;-----------------------------------------------------------
        MACRO
&lab    _ToUpper
&lab    cmp #'a'
        bcc @done
        cmp #'z'+1
        bcs @done
        and #$DF            ; Clear bit 5
@done
        MEND

;-----------------------------------------------------------
; _ToLower - Convert character to lowercase
;
; INPUT:
;   A = character (low byte)
;
; OUTPUT:
;   A = lowercase character
;
; CLOBBERS: none
;-----------------------------------------------------------
        MACRO
&lab    _ToLower
&lab    cmp #'A'
        bcc @done
        cmp #'Z'+1
        bcs @done
        ora #$20            ; Set bit 5
@done
        MEND

;-----------------------------------------------------------
; _IsDigit - Check if character is a digit
;
; INPUT:
;   A = character
;
; OUTPUT:
;   Z flag = set if digit (0-9)
;   Carry = set if digit
;
; CLOBBERS: none
;-----------------------------------------------------------
        MACRO
&lab    _IsDigit
&lab    cmp #'0'
        bcc @no
        cmp #'9'+1
        bcs @no
        sec
        bra @exit
@no
        clc
@exit
        MEND

;-----------------------------------------------------------
; _IsAlpha - Check if character is alphabetic
;
; INPUT:
;   A = character
;
; OUTPUT:
;   Carry = set if alphabetic
;
; CLOBBERS: none (preserves A)
;-----------------------------------------------------------
        MACRO
&lab    _IsAlpha
&lab    cmp #'A'
        bcc @no
        cmp #'Z'+1
        bcc @yes
        cmp #'a'
        bcc @no
        cmp #'z'+1
        bcs @no
@yes
        sec
        bra @exit
@no
        clc
@exit
        MEND

;-----------------------------------------------------------
; _IsSpace - Check if character is whitespace
;
; INPUT:
;   A = character
;
; OUTPUT:
;   Carry = set if whitespace (space, tab, CR, LF)
;
; CLOBBERS: none (preserves A)
;-----------------------------------------------------------
        MACRO
&lab    _IsSpace
&lab    cmp #' '
        beq @yes
        cmp #$09            ; Tab
        beq @yes
        cmp #$0D            ; CR
        beq @yes
        cmp #$0A            ; LF
        beq @yes
        clc
        bra @exit
@yes
        sec
@exit
        MEND

;-----------------------------------------------------------
; _SkipSpaces - Skip whitespace in string
;
; INPUT:
;   &str = string pointer
;   Y = starting index
;
; OUTPUT:
;   Y = index of first non-whitespace (or null)
;
; CLOBBERS: A, Y
;-----------------------------------------------------------
        MACRO
&lab    _SkipSpaces &str
@loop
        lda &str,y
        and #$00FF
        beq @done
        cmp #' '
        beq @next
        cmp #$09
        beq @next
        bra @done
@next
        iny
        bra @loop
@done
        MEND

;-----------------------------------------------------------
; _StrFill - Fill string with character
;
; INPUT:
;   &dst = destination pointer
;   &char = fill character
;   &count = number of characters
;
; OUTPUT:
;   String filled, null-terminated
;
; CLOBBERS: A, Y
;-----------------------------------------------------------
        MACRO
&lab    _StrFill &dst,&char,&count
&lab    lda &char
        and #$00FF
        ldy #0
@loop
        cpy &count
        bcs @term
        sta &dst,y
        iny
        bra @loop
@term
        lda #0
        sta &dst,y
        MEND

;-----------------------------------------------------------
; _HexToNibble - Convert hex character to nibble
;
; INPUT:
;   A = hex character ('0'-'9', 'A'-'F', 'a'-'f')
;
; OUTPUT:
;   A = nibble value (0-15), or $FF if invalid
;
; CLOBBERS: none
;-----------------------------------------------------------
        MACRO
&lab    _HexToNibble
&lab    cmp #'0'
        bcc @invalid
        cmp #'9'+1
        bcc @digit
        cmp #'A'
        bcc @invalid
        cmp #'F'+1
        bcc @upper
        cmp #'a'
        bcc @invalid
        cmp #'f'+1
        bcs @invalid
        ; Lowercase a-f
        sec
        sbc #'a'-10
        bra @done
@upper
        sec
        sbc #'A'-10
        bra @done
@digit
        sec
        sbc #'0'
        bra @done
@invalid
        lda #$FF
@done
        MEND

;-----------------------------------------------------------
; _NibbleToHex - Convert nibble to hex character
;
; INPUT:
;   A = nibble value (0-15)
;
; OUTPUT:
;   A = hex character ('0'-'9', 'A'-'F')
;
; CLOBBERS: none
;-----------------------------------------------------------
        MACRO
&lab    _NibbleToHex
&lab    and #$0F
        cmp #10
        bcc @digit
        clc
        adc #'A'-10
        bra @done
@digit
        clc
        adc #'0'
@done
        MEND

;-----------------------------------------------------------
; _StrSubstr - Extract substring
;
; INPUT:
;   &src = source string
;   &dst = destination buffer
;   &offset = starting offset
;   &len = max length to copy
;
; OUTPUT:
;   Y = actual length copied
;
; CLOBBERS: A, X, Y
;-----------------------------------------------------------
        MACRO
&lab    _StrSubstr &src,&dst,&offset,&len
&lab    ldx #&offset
        ldy #0
@loop
        cpy #&len
        bcs @term
        lda &src,x
        and #$00FF
        beq @term
        sta &dst,y
        inx
        iny
        bra @loop
@term
        lda #0
        sta &dst,y
        MEND

;-----------------------------------------------------------
; _StrLeft - Get leftmost N characters
;
; INPUT:
;   &src = source string
;   &dst = destination buffer
;   &count = number of characters
;
; OUTPUT:
;   Y = actual length
;
; CLOBBERS: A, Y
;-----------------------------------------------------------
        MACRO
&lab    _StrLeft &src,&dst,&count
&lab    ldy #0
@loop
        cpy #&count
        bcs @term
        lda &src,y
        and #$00FF
        beq @term
        sta &dst,y
        iny
        bra @loop
@term
        lda #0
        sta &dst,y
        MEND

;-----------------------------------------------------------
; _StrRight - Get rightmost N characters
;
; INPUT:
;   &src = source string
;   &dst = destination buffer
;   &count = number of characters
;
; OUTPUT:
;   Y = actual length
;
; CLOBBERS: A, X, Y
;-----------------------------------------------------------
        MACRO
&lab    _StrRight &src,&dst,&count
&lab    ; First find length
        _StrLen &src
        sta @sr_len
        ; Calculate start position
        sec
        sbc #&count
        bcs @sr_pos
        lda #0                  ; Start at beginning
@sr_pos sta @sr_start
        ; Copy from start
        tax
        ldy #0
@sr_loop
        lda &src,x
        sta &dst,y
        and #$00FF
        beq @sr_done
        inx
        iny
        bra @sr_loop
@sr_done
        bra @sr_exit
@sr_len ds 2
@sr_start ds 2
@sr_exit
        MEND

;-----------------------------------------------------------
; _StrIndex - Find substring in string
;
; INPUT:
;   &str = string to search
;   &sub = substring to find
;
; OUTPUT:
;   A = position (-1 if not found)
;   C = clear if found, set if not found
;
; CLOBBERS: A, X, Y
;-----------------------------------------------------------
        MACRO
&lab    _StrIndex &str,&sub
&lab    stz @si_pos
@si_outer
        ; Check if we're at end of main string
        ldy @si_pos
        lda &str,y
        and #$00FF
        beq @si_notfound
        ; Try to match substring here
        ldx #0
@si_inner
        lda &sub,x
        and #$00FF
        beq @si_found           ; End of substring = match
        cmp &str,y
        bne @si_next
        inx
        iny
        bra @si_inner
@si_next
        inc @si_pos
        bra @si_outer
@si_notfound
        lda #$FFFF
        sec
        bra @si_done
@si_found
        lda @si_pos
        clc
@si_done
        bra @si_exit
@si_pos ds 2
@si_exit
        MEND

;-----------------------------------------------------------
; _StrTrim - Remove leading and trailing whitespace
;
; INPUT:
;   &str = string to trim (modified in place)
;
; OUTPUT:
;   Y = new length
;
; CLOBBERS: A, X, Y
;-----------------------------------------------------------
        MACRO
&lab    _StrTrim &str
&lab    _StrLTrim &str
        _StrRTrim &str
        MEND

;-----------------------------------------------------------
; _StrLTrim - Remove leading whitespace
;
; INPUT:
;   &str = string to trim (modified in place)
;
; OUTPUT:
;   Y = new length
;
; CLOBBERS: A, X, Y
;-----------------------------------------------------------
        MACRO
&lab    _StrLTrim &str
&lab    ; Find first non-whitespace
        ldy #0
@lt_find
        lda &str,y
        and #$00FF
        beq @lt_done            ; All whitespace
        cmp #' '
        beq @lt_skip
        cmp #$09
        beq @lt_skip
        bra @lt_shift
@lt_skip
        iny
        bra @lt_find
@lt_shift
        ; Shift string left by Y positions
        cpy #0
        beq @lt_done
        sty @lt_off
        ldx #0
@lt_copy
        lda &str,y
        sta &str,x
        and #$00FF
        beq @lt_len
        inx
        iny
        bra @lt_copy
@lt_len
        txa
        tay
        bra @lt_exit
@lt_done
        tya
@lt_exit
        bra @lt_end
@lt_off ds 2
@lt_end
        MEND

;-----------------------------------------------------------
; _StrRTrim - Remove trailing whitespace
;
; INPUT:
;   &str = string to trim (modified in place)
;
; OUTPUT:
;   Y = new length
;
; CLOBBERS: A, Y
;-----------------------------------------------------------
        MACRO
&lab    _StrRTrim &str
&lab    ; Find end of string
        _StrLen &str
        tay
        ; Work backwards removing whitespace
@rt_loop
        dey
        bmi @rt_done
        lda &str,y
        and #$00FF
        cmp #' '
        beq @rt_trim
        cmp #$09
        beq @rt_trim
        ; Non-whitespace found
        iny                     ; Point past last char
        bra @rt_done
@rt_trim
        lda #0
        sta &str,y
        bra @rt_loop
@rt_done
        MEND

;-----------------------------------------------------------
; _StrReverse - Reverse string in place
;
; INPUT:
;   &str = string to reverse
;
; OUTPUT:
;   String reversed in place
;
; CLOBBERS: A, X, Y
;-----------------------------------------------------------
        MACRO
&lab    _StrReverse &str
&lab    ; Find length
        _StrLen &str
        beq @rev_done           ; Empty string
        sta @rev_len
        ; Set up pointers
        ldx #0                  ; Left index
        tay
        dey                     ; Right index (len-1)
@rev_loop
        cpx @rev_len
        bcs @rev_done
        cpy #0
        bmi @rev_done
        cpx @rev_len
        bcs @rev_done
        ; Swap str[x] and str[y]
        lda &str,x
        sta @rev_tmp
        lda &str,y
        sta &str,x
        lda @rev_tmp
        sta &str,y
        inx
        dey
        cpx @rev_len            ; Check if crossed
        bcc @rev_loop
@rev_done
        bra @rev_exit
@rev_len ds 2
@rev_tmp ds 2
@rev_exit
        MEND

;-----------------------------------------------------------
; _StrStartsWith - Check if string starts with prefix
;
; INPUT:
;   &str = string to check
;   &prefix = prefix to look for
;
; OUTPUT:
;   C = set if starts with prefix
;
; CLOBBERS: A, Y
;-----------------------------------------------------------
        MACRO
&lab    _StrStartsWith &str,&prefix
&lab    ldy #0
@sw_loop
        lda &prefix,y
        and #$00FF
        beq @sw_yes             ; End of prefix = match
        cmp &str,y
        bne @sw_no
        iny
        bra @sw_loop
@sw_no
        clc
        bra @sw_done
@sw_yes
        sec
@sw_done
        MEND

;-----------------------------------------------------------
; _StrEndsWith - Check if string ends with suffix
;
; INPUT:
;   &str = string to check
;   &suffix = suffix to look for
;
; OUTPUT:
;   C = set if ends with suffix
;
; CLOBBERS: A, X, Y
;-----------------------------------------------------------
        MACRO
&lab    _StrEndsWith &str,&suffix
&lab    ; Get lengths
        _StrLen &str
        sta @ew_slen
        _StrLen &suffix
        sta @ew_suflen
        ; Check if suffix longer than string
        cmp @ew_slen
        bcs @ew_no
        beq @ew_cmp
        ; Calculate start position in string
        lda @ew_slen
        sec
        sbc @ew_suflen
        tax                     ; X = start position
        ; Compare
        ldy #0
@ew_cmp
        lda &suffix,y
        and #$00FF
        beq @ew_yes
        cmp &str,x
        bne @ew_no
        inx
        iny
        bra @ew_cmp
@ew_no
        clc
        bra @ew_done
@ew_yes
        sec
@ew_done
        bra @ew_exit
@ew_slen ds 2
@ew_suflen ds 2
@ew_exit
        MEND

;-----------------------------------------------------------
; _StrIEqual - Case-insensitive string equality
;
; INPUT:
;   &str1 = first string
;   &str2 = second string
;
; OUTPUT:
;   C = set if equal (ignoring case)
;
; CLOBBERS: A, X, Y
;-----------------------------------------------------------
        MACRO
&lab    _StrIEqual &str1,&str2
&lab    ldy #0
@ie_loop
        lda &str1,y
        and #$00FF
        beq @ie_chk2
        sta @ie_c1
        ; Convert to upper
        cmp #'a'
        bcc @ie_c1ok
        cmp #'z'+1
        bcs @ie_c1ok
        and #$DF
        sta @ie_c1
@ie_c1ok
        lda &str2,y
        and #$00FF
        sta @ie_c2
        cmp #'a'
        bcc @ie_c2ok
        cmp #'z'+1
        bcs @ie_c2ok
        and #$DF
        sta @ie_c2
@ie_c2ok
        lda @ie_c1
        cmp @ie_c2
        bne @ie_no
        iny
        bra @ie_loop
@ie_chk2
        lda &str2,y
        and #$00FF
        bne @ie_no
        sec
        bra @ie_done
@ie_no
        clc
@ie_done
        bra @ie_exit
@ie_c1 ds 2
@ie_c2 ds 2
@ie_exit
        MEND

;-----------------------------------------------------------
; _IsAlphaNum - Check if character is alphanumeric
;
; INPUT:
;   A = character
;
; OUTPUT:
;   C = set if alphanumeric
;
; CLOBBERS: none (preserves A)
;-----------------------------------------------------------
        MACRO
&lab    _IsAlphaNum
&lab    cmp #'0'
        bcc @an_no
        cmp #'9'+1
        bcc @an_yes
        cmp #'A'
        bcc @an_no
        cmp #'Z'+1
        bcc @an_yes
        cmp #'a'
        bcc @an_no
        cmp #'z'+1
        bcs @an_no
@an_yes
        sec
        bra @an_exit
@an_no
        clc
@an_exit
        MEND

;-----------------------------------------------------------
; _IsPrintable - Check if character is printable ASCII
;
; INPUT:
;   A = character
;
; OUTPUT:
;   C = set if printable (32-126)
;
; CLOBBERS: none (preserves A)
;-----------------------------------------------------------
        MACRO
&lab    _IsPrintable
&lab    cmp #32
        bcc @ip_no
        cmp #127
        bcs @ip_no
        sec
        bra @ip_done
@ip_no
        clc
@ip_done
        MEND

;-----------------------------------------------------------
; _StrPadLeft - Left-pad string to width
;
; INPUT:
;   &src = source string
;   &dst = destination buffer
;   &width = target width
;   &padchar = padding character
;
; OUTPUT:
;   Y = result length
;
; CLOBBERS: A, X, Y
;-----------------------------------------------------------
        MACRO
&lab    _StrPadLeft &src,&dst,&width,&padchar
&lab    _StrLen &src
        sta @pl_len
        ; Calculate padding
        lda #&width
        sec
        sbc @pl_len
        bcc @pl_nopad
        beq @pl_nopad
        sta @pl_pad
        ; Add padding
        ldy #0
@pl_padloop
        lda #&padchar
        sta &dst,y
        iny
        dec @pl_pad
        bne @pl_padloop
        ; Copy string
        ldx #0
@pl_copy
        lda &src,x
        sta &dst,y
        and #$00FF
        beq @pl_done
        inx
        iny
        bra @pl_copy
@pl_nopad
        ; Just copy
        _StrCpy &src,&dst
        bra @pl_done
@pl_done
        bra @pl_exit
@pl_len ds 2
@pl_pad ds 2
@pl_exit
        MEND

;-----------------------------------------------------------
; _StrPadRight - Right-pad string to width
;
; INPUT:
;   &src = source string
;   &dst = destination buffer
;   &width = target width
;   &padchar = padding character
;
; OUTPUT:
;   Y = result length
;
; CLOBBERS: A, X, Y
;-----------------------------------------------------------
        MACRO
&lab    _StrPadRight &src,&dst,&width,&padchar
&lab    ; Copy string first
        ldy #0
@pr_copy
        lda &src,y
        sta &dst,y
        and #$00FF
        beq @pr_pad
        iny
        bra @pr_copy
@pr_pad
        ; Y = current length, add padding
@pr_padloop
        cpy #&width
        bcs @pr_term
        lda #&padchar
        sta &dst,y
        iny
        bra @pr_padloop
@pr_term
        lda #0
        sta &dst,y
        MEND

;-----------------------------------------------------------
; _StrCenter - Center string in field
;
; INPUT:
;   &src = source string
;   &dst = destination buffer
;   &width = field width
;   &padchar = padding character
;
; OUTPUT:
;   Y = result length
;
; CLOBBERS: A, X, Y
;-----------------------------------------------------------
        MACRO
&lab    _StrCenter &src,&dst,&width,&padchar
&lab    _StrLen &src
        sta @sc_len
        ; Calculate left padding
        lda #&width
        sec
        sbc @sc_len
        bcc @sc_nopad
        beq @sc_nopad
        lsr a                   ; Divide by 2
        sta @sc_lpad
        ; Add left padding
        ldy #0
@sc_lloop
        cpy @sc_lpad
        bcs @sc_copy
        lda #&padchar
        sta &dst,y
        iny
        bra @sc_lloop
@sc_copy
        ; Copy string
        ldx #0
@sc_cloop
        lda &src,x
        sta &dst,y
        and #$00FF
        beq @sc_rpad
        inx
        iny
        bra @sc_cloop
@sc_rpad
        ; Add right padding to reach width
@sc_rloop
        cpy #&width
        bcs @sc_term
        lda #&padchar
        sta &dst,y
        iny
        bra @sc_rloop
@sc_term
        lda #0
        sta &dst,y
        bra @sc_done
@sc_nopad
        _StrCpy &src,&dst
@sc_done
        bra @sc_exit
@sc_len ds 2
@sc_lpad ds 2
@sc_exit
        MEND

;-----------------------------------------------------------
; _PStrCpy - Copy Pascal string
;
; INPUT:
;   &src = source Pascal string
;   &dst = destination buffer
;
; OUTPUT:
;   Y = bytes copied (including length byte)
;
; CLOBBERS: A, Y
;-----------------------------------------------------------
        MACRO
&lab    _PStrCpy &src,&dst
&lab    lda &src
        and #$00FF
        sta @pc_len
        tay
        iny                     ; Include length byte
@pc_loop
        lda &src,y
        sta &dst,y
        dey
        bpl @pc_loop
        ldy @pc_len
        iny
        bra @pc_exit
@pc_len ds 2
@pc_exit
        MEND

;-----------------------------------------------------------
; _PStrCat - Concatenate Pascal strings
;
; INPUT:
;   &dst = destination Pascal string (will be appended to)
;   &src = source Pascal string to append
;
; OUTPUT:
;   Y = new total length
;
; CLOBBERS: A, X, Y
;-----------------------------------------------------------
        MACRO
&lab    _PStrCat &dst,&src
&lab    lda &dst
        and #$00FF
        sta @pcat_dlen
        lda &src
        and #$00FF
        sta @pcat_slen
        ; Calculate new length
        clc
        adc @pcat_dlen
        cmp #256
        bcc @pcat_ok
        lda #255                ; Max Pascal string length
@pcat_ok
        sta &dst                ; Store new length
        ; Copy source chars
        ldy @pcat_dlen
        iny                     ; Start after dst content
        ldx #1                  ; Start after src length byte
@pcat_loop
        cpx @pcat_slen
        bcs @pcat_done
        beq @pcat_last
@pcat_last
        lda &src,x
        sta &dst,y
        inx
        iny
        cpx @pcat_slen
        bcc @pcat_loop
        beq @pcat_loop
@pcat_done
        lda &dst
        and #$00FF
        tay
        bra @pcat_exit
@pcat_dlen ds 2
@pcat_slen ds 2
@pcat_exit
        MEND

;-----------------------------------------------------------
; _PStrCmp - Compare Pascal strings
;
; INPUT:
;   &str1 = first Pascal string
;   &str2 = second Pascal string
;
; OUTPUT:
;   A = 0 if equal, <0 if str1<str2, >0 if str1>str2
;   Z = set if equal
;
; CLOBBERS: A, X, Y
;-----------------------------------------------------------
        MACRO
&lab    _PStrCmp &str1,&str2
&lab    lda &str1
        and #$00FF
        sta @pcmp_l1
        lda &str2
        and #$00FF
        sta @pcmp_l2
        ; Compare byte by byte
        ldy #1
@pcmp_loop
        ; Check if past end of str1
        tya
        cmp @pcmp_l1
        bcs @pcmp_chk2
        beq @pcmp_chk2a
@pcmp_chk2a
        ; Check if past end of str2
        cmp @pcmp_l2
        bcs @pcmp_s1longer
        beq @pcmp_s1longer
        ; Compare chars
        lda &str1,y
        cmp &str2,y
        bne @pcmp_diff
        iny
        bra @pcmp_loop
@pcmp_chk2
        ; str1 ended, check str2
        tya
        cmp @pcmp_l2
        bcs @pcmp_equal
        beq @pcmp_equal
        ; str2 still has chars
        lda #$FFFF              ; str1 < str2
        bra @pcmp_done
@pcmp_s1longer
        ; str1 still has chars
        lda #1                  ; str1 > str2
        bra @pcmp_done
@pcmp_equal
        lda #0
        bra @pcmp_done
@pcmp_diff
        bcc @pcmp_less
        lda #1
        bra @pcmp_done
@pcmp_less
        lda #$FFFF
@pcmp_done
        bra @pcmp_exit
@pcmp_l1 ds 2
@pcmp_l2 ds 2
@pcmp_exit
        MEND

;-----------------------------------------------------------
; _PStrToC - Convert Pascal string to C string
;
; INPUT:
;   &src = Pascal string
;   &dst = destination buffer
;
; OUTPUT:
;   Y = length (not including null)
;
; CLOBBERS: A, X, Y
;-----------------------------------------------------------
        MACRO
&lab    _PStrToC &src,&dst
&lab    lda &src
        and #$00FF
        sta @p2c_len
        beq @p2c_empty
        ; Copy chars
        ldx #1
        ldy #0
@p2c_loop
        lda &src,x
        sta &dst,y
        inx
        iny
        cpy @p2c_len
        bcc @p2c_loop
@p2c_empty
        lda #0
        sta &dst,y
        bra @p2c_exit
@p2c_len ds 2
@p2c_exit
        MEND

;-----------------------------------------------------------
; _CStrToP - Convert C string to Pascal string
;
; INPUT:
;   &src = C string (null-terminated)
;   &dst = destination buffer
;
; OUTPUT:
;   Y = length (including length byte)
;
; CLOBBERS: A, X, Y
;-----------------------------------------------------------
        MACRO
&lab    _CStrToP &src,&dst
&lab    ; First get length
        _StrLen &src
        cmp #256
        bcc @c2p_ok
        lda #255                ; Max Pascal string length
@c2p_ok
        sta &dst                ; Store length
        sta @c2p_len
        ; Copy chars
        ldy #0
        ldx #1
@c2p_loop
        cpy @c2p_len
        bcs @c2p_done
        lda &src,y
        sta &dst,x
        iny
        inx
        bra @c2p_loop
@c2p_done
        txa
        tay                     ; Return total bytes
        bra @c2p_exit
@c2p_len ds 2
@c2p_exit
        MEND

;-----------------------------------------------------------
; _StrReplace - Replace first occurrence of substring
;
; INPUT:
;   &str = string to modify (in place, must have room)
;   &old = substring to find
;   &new = replacement string
;
; OUTPUT:
;   C = clear if replaced, set if not found
;   Y = new string length
;
; CLOBBERS: A, X, Y
;-----------------------------------------------------------
        MACRO
&lab    _StrReplace &str,&old,&new
&lab
        ; Find the substring
        _StrIndex &str,&old
        bcs @sr_notfound
        sta @sr_pos
        ; Get lengths
        _StrLen &old
        sta @sr_oldlen
        _StrLen &new
        sta @sr_newlen
        _StrLen &str
        sta @sr_strlen
        ; Calculate shift = newlen - oldlen
        lda @sr_newlen
        sec
        sbc @sr_oldlen
        sta @sr_shift
        beq @sr_copy            ; Same length, just overwrite
        bpl @sr_grow
        ; Shrinking: shift tail left
        lda @sr_pos
        clc
        adc @sr_oldlen
        tax                     ; X = source (pos + oldlen)
        lda @sr_pos
        clc
        adc @sr_newlen
        tay                     ; Y = dest (pos + newlen)
@sr_shl sep #$20
@sr_sl  lda &str,x
        sta &str,y
        beq @sr_copy_w          ; Hit null
        inx
        iny
        bra @sr_sl
@sr_copy_w
        rep #$20
        bra @sr_copy
@sr_grow
        ; Growing: shift tail right
        lda @sr_strlen
        tax                     ; X = end of string (null pos)
        clc
        adc @sr_shift
        tay                     ; Y = new end
        sep #$20
@sr_sr  lda &str,x
        sta &str,y
        cpx @sr_pos+1           ; Compare with pos+oldlen (low byte check)
        beq @sr_chk2
@sr_sr2 dex
        dey
        bra @sr_sr
@sr_chk2
        ; Check if X == pos + oldlen
        rep #$20
        txa
        cmp @sr_pos
        bcc @sr_copy
        sec
        sbc @sr_pos
        cmp @sr_oldlen
        bcc @sr_sr3
        beq @sr_copy
@sr_sr3 sep #$20
        bra @sr_sr2
@sr_copy
        rep #$20
        ; Copy replacement into position
        ldy @sr_pos
        ldx #0
        sep #$20
@sr_cp  lda &new,x
        beq @sr_cpdone
        sta &str,y
        inx
        iny
        bra @sr_cp
@sr_cpdone
        rep #$20
        ; Calculate new length
        lda @sr_strlen
        clc
        adc @sr_shift
        tay
        clc
        bra @sr_exit
@sr_notfound
        sec
        bra @sr_exit
@sr_pos    ds 2
@sr_oldlen ds 2
@sr_newlen ds 2
@sr_strlen ds 2
@sr_shift  ds 2
@sr_exit
        MEND

;-----------------------------------------------------------
; _StrReplaceAll - Replace all occurrences of substring
;
; INPUT:
;   &str = string to modify (in place, must have room)
;   &old = substring to find
;   &new = replacement string
;
; OUTPUT:
;   A = number of replacements made
;   Y = new string length
;
; NOTE: &new must not contain &old or infinite loop results
;
; CLOBBERS: A, X, Y
;-----------------------------------------------------------
        MACRO
&lab    _StrReplaceAll &str,&old,&new
&lab    stz @sra_count
@sra_loop
        _StrReplace &str,&old,&new
        bcs @sra_done
        inc @sra_count
        bra @sra_loop
@sra_done
        _StrLen &str
        tay
        lda @sra_count
        bra @sra_exit
@sra_count ds 2
@sra_exit
        MEND

