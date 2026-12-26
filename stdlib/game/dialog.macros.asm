;-----------------------------------------------------------
; dialog.macros.asm - Dialog and Text Box System
; Part of the Rosetta Standard Library
;
; Provides text display for games:
; - Text boxes with borders
; - Character-by-character reveal
; - Multiple pages with advancement
; - Simple markup (pause, speed, etc.)
;-----------------------------------------------------------

;-----------------------------------------------------------
; DIALOG BOX STRUCTURE
;
;   +0: X position (pixels)
;   +2: Y position (pixels)
;   +4: Width (characters)
;   +6: Height (lines)
;   +8: Current text pointer (long)
;  +12: Current character offset
;  +14: Current line
;  +16: Reveal counter (for typewriter effect)
;  +18: Reveal speed (frames per char)
;  +20: Flags
;  +22: Border style
;-----------------------------------------------------------

DLG_X           equ 0
DLG_Y           equ 2
DLG_W           equ 4
DLG_H           equ 6
DLG_TEXT        equ 8
DLG_CHAROFF     equ 12
DLG_LINE        equ 14
DLG_REVEAL      equ 16
DLG_SPEED       equ 18
DLG_FLAGS       equ 20
DLG_BORDER      equ 22
DLG_SIZE        equ 24

; Dialog flags
DLGF_ACTIVE     equ $0001
DLGF_REVEALING  equ $0002       ; Text is still appearing
DLGF_WAITING    equ $0004       ; Waiting for input
DLGF_DONE       equ $0008       ; Dialog finished
DLGF_INSTANT    equ $0010       ; Show all text instantly

; Border styles
DLGBORD_NONE    equ 0
DLGBORD_SINGLE  equ 1
DLGBORD_DOUBLE  equ 2
DLGBORD_SHADOW  equ 3

; Control codes in text (use high bit set)
CTRL_PAUSE      equ $80         ; Pause briefly
CTRL_NEWLINE    equ $81         ; Explicit newline
CTRL_WAIT       equ $82         ; Wait for input
CTRL_SPEED      equ $83         ; Change speed (followed by byte)
CTRL_END        equ $FF         ; End of text

;-----------------------------------------------------------
; _DialogInit - Initialize dialog box
;
; INPUT:
;   &dlg = dialog structure
;   &x = X position
;   &y = Y position
;   &w = width in characters
;   &h = height in lines
;-----------------------------------------------------------
        MACRO
&lab    _DialogInit &dlg,&x,&y,&w,&h
&lab    lda #&x
        sta &dlg+DLG_X
        lda #&y
        sta &dlg+DLG_Y
        lda #&w
        sta &dlg+DLG_W
        lda #&h
        sta &dlg+DLG_H
        stz &dlg+DLG_TEXT
        stz &dlg+DLG_TEXT+2
        stz &dlg+DLG_CHAROFF
        stz &dlg+DLG_LINE
        stz &dlg+DLG_REVEAL
        lda #2                  ; Default speed
        sta &dlg+DLG_SPEED
        stz &dlg+DLG_FLAGS
        lda #DLGBORD_SINGLE
        sta &dlg+DLG_BORDER
        MEND

;-----------------------------------------------------------
; _DialogSetText - Set dialog text
;
; INPUT:
;   &dlg = dialog structure
;   &text = pointer to text string (null-terminated or CTRL_END)
;-----------------------------------------------------------
        MACRO
&lab    _DialogSetText &dlg,&text
&lab    lda #<&text
        sta &dlg+DLG_TEXT
        lda #>&text
        sta &dlg+DLG_TEXT+2
        stz &dlg+DLG_CHAROFF
        stz &dlg+DLG_LINE
        stz &dlg+DLG_REVEAL
        lda #DLGF_ACTIVE+DLGF_REVEALING
        sta &dlg+DLG_FLAGS
        MEND

;-----------------------------------------------------------
; _DialogUpdate - Update dialog (call per frame)
;
; INPUT:
;   &dlg = dialog structure
;   A = input (0=none, 1=advance pressed)
;
; Handles text reveal and input.
;-----------------------------------------------------------
        MACRO
&lab    _DialogUpdate &dlg
&lab    sta @du_input
        ; Check active
        lda &dlg+DLG_FLAGS
        and #DLGF_ACTIVE
        beq @du_done
        ; Check if done
        lda &dlg+DLG_FLAGS
        and #DLGF_DONE
        bne @du_done
        ; Check if waiting for input
        lda &dlg+DLG_FLAGS
        and #DLGF_WAITING
        beq @du_reveal
        ; Waiting - check for input
        lda @du_input
        beq @du_done
        ; Input received - continue
        lda &dlg+DLG_FLAGS
        and #$FFFF-DLGF_WAITING
        ora #DLGF_REVEALING
        sta &dlg+DLG_FLAGS
        ; Move past CTRL_WAIT
        inc &dlg+DLG_CHAROFF
        bra @du_done
@du_reveal
        ; Revealing text
        lda &dlg+DLG_FLAGS
        and #DLGF_REVEALING
        beq @du_done
        ; Check instant mode
        lda &dlg+DLG_FLAGS
        and #DLGF_INSTANT
        bne @du_revall
        ; Check reveal counter
        inc &dlg+DLG_REVEAL
        lda &dlg+DLG_REVEAL
        cmp &dlg+DLG_SPEED
        bcc @du_done
        stz &dlg+DLG_REVEAL
        ; Reveal next character
        bra @du_nextch
@du_revall
        ; Instant mode - reveal all at once
        lda &dlg+DLG_FLAGS
        and #$FFFF-DLGF_REVEALING
        sta &dlg+DLG_FLAGS
        bra @du_done
@du_nextch
        ; Get next character
        ldy &dlg+DLG_CHAROFF
        lda [&dlg+DLG_TEXT],y
        and #$FF
        beq @du_end             ; Null terminator
        cmp #CTRL_END
        beq @du_end
        cmp #CTRL_PAUSE
        beq @du_pause
        cmp #CTRL_NEWLINE
        beq @du_newln
        cmp #CTRL_WAIT
        beq @du_wait
        cmp #CTRL_SPEED
        beq @du_speed
        ; Normal character - just advance
        inc &dlg+DLG_CHAROFF
        bra @du_done
@du_pause
        ; Brief pause - add to reveal counter
        lda &dlg+DLG_REVEAL
        sec
        sbc #10                 ; Pause for 10 frames
        sta &dlg+DLG_REVEAL
        inc &dlg+DLG_CHAROFF
        bra @du_done
@du_newln
        inc &dlg+DLG_LINE
        inc &dlg+DLG_CHAROFF
        ; Check if past box height
        lda &dlg+DLG_LINE
        cmp &dlg+DLG_H
        bcc @du_done
        ; Need to scroll or wait
        lda &dlg+DLG_FLAGS
        ora #DLGF_WAITING
        and #$FFFF-DLGF_REVEALING
        sta &dlg+DLG_FLAGS
        bra @du_done
@du_wait
        lda &dlg+DLG_FLAGS
        ora #DLGF_WAITING
        and #$FFFF-DLGF_REVEALING
        sta &dlg+DLG_FLAGS
        bra @du_done
@du_speed
        ; Next byte is new speed
        inc &dlg+DLG_CHAROFF
        ldy &dlg+DLG_CHAROFF
        lda [&dlg+DLG_TEXT],y
        and #$FF
        sta &dlg+DLG_SPEED
        inc &dlg+DLG_CHAROFF
        bra @du_done
@du_end
        ; Text finished
        lda &dlg+DLG_FLAGS
        ora #DLGF_DONE
        and #$FFFF-DLGF_REVEALING
        sta &dlg+DLG_FLAGS
@du_done
        bra @du_exit
@du_input ds 2
@du_exit
        MEND

;-----------------------------------------------------------
; _DialogDraw - Draw dialog box (text mode)
;
; INPUT:
;   &dlg = dialog structure
;
; Draws box and revealed text to text screen.
; For SHR mode, use _DialogDrawSHR instead.
;-----------------------------------------------------------
        MACRO
&lab    _DialogDraw &dlg
&lab    lda &dlg+DLG_FLAGS
        and #DLGF_ACTIVE
        beq @dd_done
        ; Draw border if enabled
        lda &dlg+DLG_BORDER
        beq @dd_text
        ; Top border
        ldy &dlg+DLG_Y
        ldx &dlg+DLG_X
        lda #'+'
        jsr @dd_putch
        lda &dlg+DLG_W
        sta @dd_cnt
@dd_top ldx &dlg+DLG_X
        inc a
        tax
        lda #'-'
        jsr @dd_putch
        dec @dd_cnt
        lda @dd_cnt
        bne @dd_top
        inx
        lda #'+'
        jsr @dd_putch
        ; Side borders (simplified)
        ; Draw text
@dd_text
        ; Calculate visible characters
        lda &dlg+DLG_FLAGS
        and #DLGF_REVEALING
        beq @dd_all
        ; Only draw up to CHAROFF
        lda &dlg+DLG_CHAROFF
        sta @dd_max
        bra @dd_draw
@dd_all lda #$FFFF              ; Draw all
        sta @dd_max
@dd_draw
        ; Draw text (simplified - just counts chars)
        ldy #0                  ; Text offset
        ldx &dlg+DLG_X
        inx                     ; Inside border
        stx @dd_cx
        lda &dlg+DLG_Y
        inc a
        sta @dd_cy
@dd_lp  cpy @dd_max
        bcs @dd_done
        lda [&dlg+DLG_TEXT],y
        and #$FF
        beq @dd_done
        cmp #CTRL_END
        beq @dd_done
        cmp #$80                ; Control code
        bcs @dd_skip
        ; Regular character - would draw here
        ; (Actual drawing depends on display mode)
        inc @dd_cx
@dd_skip
        iny
        bra @dd_lp
@dd_done
        bra @dd_exit
        ; Helper to put char at X,Y
@dd_putch
        ; Platform-specific char output would go here
        rts
@dd_cnt ds 2
@dd_max ds 2
@dd_cx  ds 2
@dd_cy  ds 2
@dd_exit
        MEND

;-----------------------------------------------------------
; _DialogIsActive - Check if dialog is active
;
; INPUT:
;   &dlg = dialog structure
;
; OUTPUT:
;   Z = clear if active
;-----------------------------------------------------------
        MACRO
&lab    _DialogIsActive &dlg
&lab    lda &dlg+DLG_FLAGS
        and #DLGF_ACTIVE
        MEND

;-----------------------------------------------------------
; _DialogIsDone - Check if dialog is finished
;
; INPUT:
;   &dlg = dialog structure
;
; OUTPUT:
;   Z = clear if done
;-----------------------------------------------------------
        MACRO
&lab    _DialogIsDone &dlg
&lab    lda &dlg+DLG_FLAGS
        and #DLGF_DONE
        MEND

;-----------------------------------------------------------
; _DialogClose - Close dialog box
;
; INPUT:
;   &dlg = dialog structure
;-----------------------------------------------------------
        MACRO
&lab    _DialogClose &dlg
&lab    stz &dlg+DLG_FLAGS
        MEND

;-----------------------------------------------------------
; _DialogSkip - Skip text reveal (show all)
;
; INPUT:
;   &dlg = dialog structure
;-----------------------------------------------------------
        MACRO
&lab    _DialogSkip &dlg
&lab    lda &dlg+DLG_FLAGS
        ora #DLGF_INSTANT
        sta &dlg+DLG_FLAGS
        MEND

;-----------------------------------------------------------
; _DialogGetLine - Get current line number
;
; INPUT:
;   &dlg = dialog structure
;
; OUTPUT:
;   A = line number
;-----------------------------------------------------------
        MACRO
&lab    _DialogGetLine &dlg
&lab    lda &dlg+DLG_LINE
        MEND

;-----------------------------------------------------------
; TEXT HELPER MACROS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _TextPause - Insert pause control code
;-----------------------------------------------------------
        MACRO
&lab    _TextPause
&lab    dc.b CTRL_PAUSE
        MEND

;-----------------------------------------------------------
; _TextWait - Insert wait for input control code
;-----------------------------------------------------------
        MACRO
&lab    _TextWait
&lab    dc.b CTRL_WAIT
        MEND

;-----------------------------------------------------------
; _TextNewLine - Insert newline control code
;-----------------------------------------------------------
        MACRO
&lab    _TextNewLine
&lab    dc.b CTRL_NEWLINE
        MEND

;-----------------------------------------------------------
; _TextSpeed - Insert speed change control code
;
; INPUT:
;   &speed = new speed (1-255)
;-----------------------------------------------------------
        MACRO
&lab    _TextSpeed &speed
&lab    dc.b CTRL_SPEED,&speed
        MEND

;-----------------------------------------------------------
; _TextEnd - Insert end of text control code
;-----------------------------------------------------------
        MACRO
&lab    _TextEnd
&lab    dc.b CTRL_END
        MEND


