;-----------------------------------------------------------
; text.macros.asm - Text Rendering for Graphics
; Part of the Rosetta Standard Library
;
; Provides text rendering for SHR graphics mode:
; - Bitmap font support
; - Text positioning
; - Color text
; - Number formatting
;-----------------------------------------------------------

;-----------------------------------------------------------
; FONT STRUCTURE
;
;   +0: Character width (pixels)
;   +2: Character height (pixels)
;   +4: First character (ASCII)
;   +6: Last character (ASCII)
;   +8: Bytes per character
;  +10: Font data pointer (long)
;-----------------------------------------------------------

FONT_CHARW      equ 0
FONT_CHARH      equ 2
FONT_FIRST      equ 4
FONT_LAST       equ 6
FONT_BYTESPER   equ 8
FONT_DATA       equ 10
FONT_SIZE       equ 14

;-----------------------------------------------------------
; TEXT CONTEXT STRUCTURE
;
;   +0: Current font pointer (long)
;   +4: Cursor X (word)
;   +6: Cursor Y (word)
;   +8: Color (word)
;  +10: Background color (word, $FFFF = transparent)
;  +12: Screen pointer (long)
;  +16: Screen width (word)
;-----------------------------------------------------------

TCTX_FONT       equ 0
TCTX_X          equ 4
TCTX_Y          equ 6
TCTX_COLOR      equ 8
TCTX_BGCOLOR    equ 10
TCTX_SCREEN     equ 12
TCTX_WIDTH      equ 16
TCTX_SIZE       equ 18

;-----------------------------------------------------------
; _FontInit - Initialize font structure
;
; INPUT:
;   &font = font structure
;   &data = font bitmap data
;   &charw = character width
;   &charh = character height
;   &first = first ASCII character
;   &last = last ASCII character
;-----------------------------------------------------------
        MACRO
&lab    _FontInit &font,&data,&charw,&charh,&first,&last
&lab    lda #&charw
        sta &font+FONT_CHARW
        lda #&charh
        sta &font+FONT_CHARH
        lda #&first
        sta &font+FONT_FIRST
        lda #&last
        sta &font+FONT_LAST
        ; Calculate bytes per character
        lda #&charw
        clc
        adc #7
        lsr a
        lsr a
        lsr a                   ; (charw+7)/8 = bytes per row
        ldx #&charh
        stx @fi_t
        ; Multiply by height
        tay
        lda #0
@fi_mul dey
        bmi @fi_md
        clc
        adc @fi_t
        bra @fi_mul
@fi_md  sta &font+FONT_BYTESPER
        lda #<&data
        sta &font+FONT_DATA
        lda #>&data
        sta &font+FONT_DATA+2
        bra @fi_exit
@fi_t   ds 2
@fi_exit
        MEND

;-----------------------------------------------------------
; _TextCtxInit - Initialize text context
;
; INPUT:
;   &ctx = text context structure
;   &font = font to use
;   &screen = screen buffer pointer
;   &width = screen width in bytes
;-----------------------------------------------------------
        MACRO
&lab    _TextCtxInit &ctx,&font,&screen,&width
&lab    lda #<&font
        sta &ctx+TCTX_FONT
        lda #>&font
        sta &ctx+TCTX_FONT+2
        stz &ctx+TCTX_X
        stz &ctx+TCTX_Y
        lda #$0F                ; White
        sta &ctx+TCTX_COLOR
        lda #$FFFF              ; Transparent
        sta &ctx+TCTX_BGCOLOR
        lda #<&screen
        sta &ctx+TCTX_SCREEN
        lda #>&screen
        sta &ctx+TCTX_SCREEN+2
        lda #&width
        sta &ctx+TCTX_WIDTH
        MEND

;-----------------------------------------------------------
; _TextSetPos - Set text cursor position
;
; INPUT:
;   &ctx = text context
;   &x = X position (pixels)
;   &y = Y position (pixels)
;-----------------------------------------------------------
        MACRO
&lab    _TextSetPos &ctx,&x,&y
&lab    lda #&x
        sta &ctx+TCTX_X
        lda #&y
        sta &ctx+TCTX_Y
        MEND

;-----------------------------------------------------------
; _TextSetColor - Set text color
;
; INPUT:
;   &ctx = text context
;   &fg = foreground color
;   &bg = background color ($FFFF = transparent)
;-----------------------------------------------------------
        MACRO
&lab    _TextSetColor &ctx,&fg,&bg
&lab    lda #&fg
        sta &ctx+TCTX_COLOR
        lda #&bg
        sta &ctx+TCTX_BGCOLOR
        MEND

;-----------------------------------------------------------
; _TextDrawChar - Draw single character
;
; INPUT:
;   &ctx = text context
;   A = character to draw
;
; Advances cursor by character width.
;-----------------------------------------------------------
        MACRO
&lab    _TextDrawChar &ctx
&lab    sta @tdc_char
        ; Check character range
        ldy #FONT_FIRST
        lda [&ctx+TCTX_FONT],y
        cmp @tdc_char
        bcs @tdc_space          ; Below range
        ldy #FONT_LAST
        lda [&ctx+TCTX_FONT],y
        cmp @tdc_char
        bcc @tdc_space          ; Above range
        ; Calculate character offset in font
        lda @tdc_char
        ldy #FONT_FIRST
        sec
        sbc [&ctx+TCTX_FONT],y
        ; Multiply by bytes per character
        ldy #FONT_BYTESPER
        ldx [&ctx+TCTX_FONT],y
        stx @tdc_bpc
        tay
        lda #0
@tdc_mul
        dey
        bmi @tdc_muld
        clc
        adc @tdc_bpc
        bra @tdc_mul
@tdc_muld
        sta @tdc_off
        ; Get font data pointer
        ldy #FONT_DATA
        lda [&ctx+TCTX_FONT],y
        clc
        adc @tdc_off
        sta @tdc_fptr
        iny
        iny
        lda [&ctx+TCTX_FONT],y
        adc #0
        sta @tdc_fptr+2
        ; Get character dimensions
        ldy #FONT_CHARW
        lda [&ctx+TCTX_FONT],y
        sta @tdc_w
        ldy #FONT_CHARH
        lda [&ctx+TCTX_FONT],y
        sta @tdc_h
        ; Draw character
        ; (Simplified - actual drawing would blit pixels)
        ; Calculate screen position
        lda &ctx+TCTX_Y
        ldx &ctx+TCTX_WIDTH
        ; y * width
        stx @tdc_t
        tay
        lda #0
@tdc_sm dey
        bmi @tdc_smd
        clc
        adc @tdc_t
        bra @tdc_sm
@tdc_smd
        ; Add x/2 (2 pixels per byte in SHR)
        clc
        adc &ctx+TCTX_X
        lsr a
        ; This would be screen offset
        ; Actual pixel drawing code goes here
@tdc_space
        ; Advance cursor
        ldy #FONT_CHARW
        lda [&ctx+TCTX_FONT],y
        clc
        adc &ctx+TCTX_X
        sta &ctx+TCTX_X
        bra @tdc_exit
@tdc_char ds 2
@tdc_off ds 2
@tdc_bpc ds 2
@tdc_fptr ds 4
@tdc_w  ds 2
@tdc_h  ds 2
@tdc_t  ds 2
@tdc_exit
        MEND

;-----------------------------------------------------------
; _TextDrawString - Draw null-terminated string
;
; INPUT:
;   &ctx = text context
;   &str = string pointer
;-----------------------------------------------------------
        MACRO
&lab    _TextDrawString &ctx,&str
&lab    ldy #0
@tds_lp lda &str,y
        and #$FF
        beq @tds_done
        phy
        _TextDrawChar &ctx
        ply
        iny
        bra @tds_lp
@tds_done
        MEND

;-----------------------------------------------------------
; _TextDrawNumber - Draw number
;
; INPUT:
;   &ctx = text context
;   A = number to draw (0-65535)
;   X = minimum digits (pad with zeros)
;-----------------------------------------------------------
        MACRO
&lab    _TextDrawNumber &ctx
&lab    sta @tdn_num
        stx @tdn_mindig
        ; Convert to string (reverse)
        ldy #0
@tdn_div
        ; Divide by 10
        lda @tdn_num
        stz @tdn_q
@tdn_d10
        cmp #10
        bcc @tdn_rem
        sec
        sbc #10
        inc @tdn_q
        bra @tdn_d10
@tdn_rem
        ; A = remainder (digit)
        clc
        adc #'0'
        sta @tdn_buf,y
        iny
        lda @tdn_q
        sta @tdn_num
        bne @tdn_div
        ; Pad with zeros if needed
@tdn_pad
        cpy @tdn_mindig
        bcs @tdn_out
        lda #'0'
        sta @tdn_buf,y
        iny
        bra @tdn_pad
@tdn_out
        ; Output in reverse
        sty @tdn_len
@tdn_olp
        dey
        bmi @tdn_done
        lda @tdn_buf,y
        _TextDrawChar &ctx
        bra @tdn_olp
@tdn_done
        bra @tdn_exit
@tdn_num ds 2
@tdn_q  ds 2
@tdn_mindig ds 2
@tdn_len ds 2
@tdn_buf ds 8
@tdn_exit
        MEND

;-----------------------------------------------------------
; _TextNewLine - Move to next line
;
; INPUT:
;   &ctx = text context
;-----------------------------------------------------------
        MACRO
&lab    _TextNewLine &ctx
&lab    stz &ctx+TCTX_X
        ldy #FONT_CHARH
        lda [&ctx+TCTX_FONT],y
        clc
        adc &ctx+TCTX_Y
        sta &ctx+TCTX_Y
        MEND

;-----------------------------------------------------------
; _TextGetWidth - Get string width in pixels
;
; INPUT:
;   &ctx = text context
;   &str = string pointer
;
; OUTPUT:
;   A = width in pixels
;-----------------------------------------------------------
        MACRO
&lab    _TextGetWidth &ctx,&str
&lab    stz @tgw_w
        ldy #0
@tgw_lp lda &str,y
        and #$FF
        beq @tgw_done
        ; Add character width
        phy
        ldy #FONT_CHARW
        lda [&ctx+TCTX_FONT],y
        clc
        adc @tgw_w
        sta @tgw_w
        ply
        iny
        bra @tgw_lp
@tgw_done
        lda @tgw_w
        bra @tgw_exit
@tgw_w  ds 2
@tgw_exit
        MEND


