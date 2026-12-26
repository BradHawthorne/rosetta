;-----------------------------------------------------------
; pascal.macros.asm - Pascal String Operations
; Part of the Rosetta Standard Library
;-----------------------------------------------------------

;-----------------------------------------------------------
; _PStrLen - Get length of Pascal string
;
; INPUT:
;   &str - Address of string
;
; OUTPUT:
;   A - Length (16-bit)
;-----------------------------------------------------------
        MACRO
&lab    _PStrLen &str
&lab    lda &str
        and #$00FF              ; Length byte
        MEND

;-----------------------------------------------------------
; _PStrCopy - Copy Pascal string
;
; INPUT:
;   &src - Source address
;   &dst - Destination address
;
; CLOBBERS: A, X, Y
;-----------------------------------------------------------
        MACRO
&lab    _PStrCopy &src,&dst
&lab    lda &src                ; Get length
        and #$00FF
        tax
        tay
        inc a                   ; +1 for length byte
        
        ; Using MVP if 65816? Or loop?
        ; MVP requires full banks.
        ; Simple loop for small strings (max 255)
        
        sep #$20                ; 8-bit A
@loop   lda &src,X
        sta &dst,X
        dex
        bpl @loop
        rep #$20                ; 16-bit A
        
        MEND

;-----------------------------------------------------------
; _PStrCat - Concatenate Pascal strings
;
; INPUT:
;   &src - String to append
;   &dst - Destination string (must have space)
;
; CLOBBERS: A, X, Y
;-----------------------------------------------------------
        MACRO
&lab    _PStrCat &src,&dst
&lab    ; Get dest length
        sep #$20
        lda &dst
        tax                     ; Current length in X
        
        ; Get src length
        lda &src
        tay                     ; Src length in Y
        
        ; Add lengths check? (Max 255)
        
        ; Copy loop
        phx                     ; Save start offset
        phy                     ; Save count
        
        ldy #1                  ; Start at src[1]
@loop   cpy 1,s                 ; Compare with count (on stack)
        bgt @done
        
        lda (&src),y            ; Load char from src
        inx
        sta (&dst),x            ; Store to dst end
        iny
        bra @loop
        
@done   ply                     ; Drop count
        ply                     ; Drop old length
        
        ; Update new length
        stx &dst                ; X is new length
        
        rep #$20
        MEND
