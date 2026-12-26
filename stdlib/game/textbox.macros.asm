;-----------------------------------------------------------
; textbox.macros.asm - Text Box Display System
; Part of the Rosetta Standard Library
;
; Provides text box rendering:
; - Typewriter effect
; - Word wrapping
; - Portrait support
; - Choice menus
;-----------------------------------------------------------

;-----------------------------------------------------------
; TEXT BOX STRUCTURE
;
;   +0: Text pointer (long)
;   +4: Text length (word)
;   +6: Displayed chars (word)
;   +8: Box X (word)
;  +10: Box Y (word)
;  +12: Box width (word, chars)
;  +14: Box height (word, lines)
;  +16: Current line (word)
;  +18: Char delay (word, frames)
;  +20: Delay timer (word)
;  +22: Portrait ID (word, 0=none)
;  +24: Draw callback (long)
;  +28: Flags (word)
;-----------------------------------------------------------

TBOX_TEXT       equ 0
TBOX_TEXTLEN    equ 4
TBOX_DISPLAYED  equ 6
TBOX_X          equ 8
TBOX_Y          equ 10
TBOX_WIDTH      equ 12
TBOX_HEIGHT     equ 14
TBOX_LINE       equ 16
TBOX_DELAY      equ 18
TBOX_TIMER      equ 20
TBOX_PORTRAIT   equ 22
TBOX_DRAWCB     equ 24
TBOX_FLAGS      equ 28
TBOX_SIZE       equ 30

; Text box flags
TBOXF_ACTIVE    equ $0001
TBOXF_TYPING    equ $0002       ; Typewriter in progress
TBOXF_DONE      equ $0004       ; All text shown
TBOXF_WAITING   equ $0008       ; Waiting for input
TBOXF_INSTANT   equ $0010       ; Show all instantly
TBOXF_PORTRAIT  equ $0020       ; Has portrait

;-----------------------------------------------------------
; CHOICE STRUCTURE
;
;   +0: Text pointer (long)
;   +4: Callback (long)
;   +8: Flags (word)
;-----------------------------------------------------------

CHOICE_TEXT     equ 0
CHOICE_CALLBACK equ 4
CHOICE_FLAGS    equ 8
CHOICE_SIZE     equ 10

CHOICEF_ACTIVE  equ $0001
CHOICEF_DISABLED equ $0002

;-----------------------------------------------------------
; CHOICE MENU STRUCTURE
;
;   +0: Choices pointer (long)
;   +4: Choice count (word)
;   +6: Current selection (word)
;   +8: X position (word)
;  +10: Y position (word)
;  +12: Flags (word)
;-----------------------------------------------------------

CMENU_CHOICES   equ 0
CMENU_COUNT     equ 4
CMENU_SEL       equ 6
CMENU_X         equ 8
CMENU_Y         equ 10
CMENU_FLAGS     equ 12
CMENU_SIZE      equ 14

CMENUF_ACTIVE   equ $0001
CMENUF_VISIBLE  equ $0002

;-----------------------------------------------------------
; _TextBoxInit - Initialize text box
;
; INPUT:
;   &box = text box structure
;   &x = X position
;   &y = Y position
;   &width = width in chars
;   &height = height in lines
;-----------------------------------------------------------
        MACRO
&lab    _TextBoxInit &box,&x,&y,&width,&height
&lab    stz &box+TBOX_TEXT
        stz &box+TBOX_TEXT+2
        stz &box+TBOX_TEXTLEN
        stz &box+TBOX_DISPLAYED
        lda #&x
        sta &box+TBOX_X
        lda #&y
        sta &box+TBOX_Y
        lda #&width
        sta &box+TBOX_WIDTH
        lda #&height
        sta &box+TBOX_HEIGHT
        stz &box+TBOX_LINE
        lda #2                  ; Default 2 frame delay
        sta &box+TBOX_DELAY
        stz &box+TBOX_TIMER
        stz &box+TBOX_PORTRAIT
        stz &box+TBOX_DRAWCB
        stz &box+TBOX_DRAWCB+2
        lda #0
        sta &box+TBOX_FLAGS
        MEND

;-----------------------------------------------------------
; _TextBoxSetText - Set text to display
;
; INPUT:
;   &box = text box structure
;   A = text pointer low
;   X = text pointer high
;   Y = text length
;-----------------------------------------------------------
        MACRO
&lab    _TextBoxSetText &box
&lab    sta &box+TBOX_TEXT
        stx &box+TBOX_TEXT+2
        sty &box+TBOX_TEXTLEN
        stz &box+TBOX_DISPLAYED
        stz &box+TBOX_LINE
        stz &box+TBOX_TIMER
        lda &box+TBOX_FLAGS
        ora #TBOXF_ACTIVE+TBOXF_TYPING
        and #$FFFF-TBOXF_DONE-TBOXF_WAITING
        sta &box+TBOX_FLAGS
        MEND

;-----------------------------------------------------------
; _TextBoxUpdate - Update text box
;
; INPUT:
;   &box = text box structure
;
; OUTPUT:
;   C = set if done and waiting for input
;
; Call once per frame.
;-----------------------------------------------------------
        MACRO
&lab    _TextBoxUpdate &box
&lab    ; Check active
        lda &box+TBOX_FLAGS
        and #TBOXF_ACTIVE
        beq @tbu_notwaiting
        ; Check if typing
        lda &box+TBOX_FLAGS
        and #TBOXF_TYPING
        beq @tbu_checkwait
        ; Check instant mode
        lda &box+TBOX_FLAGS
        and #TBOXF_INSTANT
        bne @tbu_showall
        ; Update timer
        dec &box+TBOX_TIMER
        bpl @tbu_notwaiting
        ; Reset timer
        lda &box+TBOX_DELAY
        sta &box+TBOX_TIMER
        ; Show next character
        lda &box+TBOX_DISPLAYED
        cmp &box+TBOX_TEXTLEN
        bcs @tbu_typedone
        inc &box+TBOX_DISPLAYED
        ; Call draw callback
        jsr @tbu_draw
        bra @tbu_notwaiting
@tbu_showall
        lda &box+TBOX_TEXTLEN
        sta &box+TBOX_DISPLAYED
        jsr @tbu_draw
@tbu_typedone
        lda &box+TBOX_FLAGS
        and #$FFFF-TBOXF_TYPING
        ora #TBOXF_DONE+TBOXF_WAITING
        sta &box+TBOX_FLAGS
@tbu_checkwait
        lda &box+TBOX_FLAGS
        and #TBOXF_WAITING
        beq @tbu_notwaiting
        sec
        bra @tbu_done
@tbu_notwaiting
        clc
@tbu_done
        bra @tbu_exit
@tbu_draw
        ; Call draw callback if set
        lda &box+TBOX_DRAWCB+2
        ora &box+TBOX_DRAWCB
        beq @tbu_dret
        jmp @tbu_dcb
@tbu_dret
        rts
@tbu_dcb
        jml [&box+TBOX_DRAWCB]
@tbu_exit
        MEND

;-----------------------------------------------------------
; _TextBoxAdvance - Advance past waiting state
;
; INPUT:
;   &box = text box structure
;
; Call when player presses button while waiting.
;-----------------------------------------------------------
        MACRO
&lab    _TextBoxAdvance &box
&lab    lda &box+TBOX_FLAGS
        and #TBOXF_WAITING
        beq @tba_done
        ; If still typing, show all
        lda &box+TBOX_FLAGS
        and #TBOXF_TYPING
        beq @tba_clear
        lda &box+TBOX_FLAGS
        ora #TBOXF_INSTANT
        sta &box+TBOX_FLAGS
        bra @tba_done
@tba_clear
        ; Clear waiting
        lda &box+TBOX_FLAGS
        and #$FFFF-TBOXF_WAITING-TBOXF_ACTIVE
        sta &box+TBOX_FLAGS
@tba_done
        MEND

;-----------------------------------------------------------
; _TextBoxSetDelay - Set typing delay
;
; INPUT:
;   &box = text box structure
;   A = frames per character
;-----------------------------------------------------------
        MACRO
&lab    _TextBoxSetDelay &box
&lab    sta &box+TBOX_DELAY
        MEND

;-----------------------------------------------------------
; _TextBoxSetPortrait - Set portrait
;
; INPUT:
;   &box = text box structure
;   A = portrait ID (0=none)
;-----------------------------------------------------------
        MACRO
&lab    _TextBoxSetPortrait &box
&lab    sta &box+TBOX_PORTRAIT
        cmp #0
        beq @tbsp_clear
        lda &box+TBOX_FLAGS
        ora #TBOXF_PORTRAIT
        bra @tbsp_store
@tbsp_clear
        lda &box+TBOX_FLAGS
        and #$FFFF-TBOXF_PORTRAIT
@tbsp_store
        sta &box+TBOX_FLAGS
        MEND

;-----------------------------------------------------------
; _TextBoxSetCallback - Set draw callback
;
; INPUT:
;   &box = text box structure
;   &callback = callback (called each character)
;-----------------------------------------------------------
        MACRO
&lab    _TextBoxSetCallback &box,&callback
&lab    lda #<&callback
        sta &box+TBOX_DRAWCB
        lda #>&callback
        sta &box+TBOX_DRAWCB+2
        MEND

;-----------------------------------------------------------
; _TextBoxIsActive - Check if text box active
;
; INPUT:
;   &box = text box structure
;
; OUTPUT:
;   Z = clear if active
;-----------------------------------------------------------
        MACRO
&lab    _TextBoxIsActive &box
&lab    lda &box+TBOX_FLAGS
        and #TBOXF_ACTIVE
        MEND

;-----------------------------------------------------------
; _TextBoxClose - Close text box
;
; INPUT:
;   &box = text box structure
;-----------------------------------------------------------
        MACRO
&lab    _TextBoxClose &box
&lab    lda #0
        sta &box+TBOX_FLAGS
        MEND

;-----------------------------------------------------------
; _ChoiceMenuInit - Initialize choice menu
;
; INPUT:
;   &menu = menu structure
;   &choices = choice array
;   &count = number of choices
;   &x = X position
;   &y = Y position
;-----------------------------------------------------------
        MACRO
&lab    _ChoiceMenuInit &menu,&choices,&count,&x,&y
&lab    lda #<&choices
        sta &menu+CMENU_CHOICES
        lda #>&choices
        sta &menu+CMENU_CHOICES+2
        lda #&count
        sta &menu+CMENU_COUNT
        stz &menu+CMENU_SEL
        lda #&x
        sta &menu+CMENU_X
        lda #&y
        sta &menu+CMENU_Y
        lda #CMENUF_ACTIVE+CMENUF_VISIBLE
        sta &menu+CMENU_FLAGS
        MEND

;-----------------------------------------------------------
; _ChoiceMenuMove - Move selection
;
; INPUT:
;   &menu = menu structure
;   A = direction (-1=up, 1=down)
;-----------------------------------------------------------
        MACRO
&lab    _ChoiceMenuMove &menu
&lab    sta @cmm_dir
        lda &menu+CMENU_SEL
        clc
        adc @cmm_dir
        bmi @cmm_wrap_up
        cmp &menu+CMENU_COUNT
        bcc @cmm_store
        ; Wrap to start
        lda #0
        bra @cmm_store
@cmm_wrap_up
        lda &menu+CMENU_COUNT
        dec a
@cmm_store
        sta &menu+CMENU_SEL
        bra @cmm_exit
@cmm_dir ds 2
@cmm_exit
        MEND

;-----------------------------------------------------------
; _ChoiceMenuSelect - Select current choice
;
; INPUT:
;   &menu = menu structure
;
; OUTPUT:
;   A = selected index
;
; Calls the selected choice's callback.
;-----------------------------------------------------------
        MACRO
&lab    _ChoiceMenuSelect &menu
&lab    lda &menu+CMENU_SEL
        sta @cms_sel
        ; Calculate offset
        asl a
        sta @cms_off
        asl a                   ; *4
        asl a                   ; *8
        clc
        adc @cms_off            ; *10
        sta @cms_off
        ; Check disabled
        clc
        adc #CHOICE_FLAGS
        tay
        lda [&menu+CMENU_CHOICES],y
        and #CHOICEF_DISABLED
        bne @cms_done
        ; Get callback
        ldy @cms_off
        tya
        clc
        adc #CHOICE_CALLBACK
        tay
        lda [&menu+CMENU_CHOICES],y
        sta @cms_cblo
        iny
        iny
        lda [&menu+CMENU_CHOICES],y
        sta @cms_cbhi
        ora @cms_cblo
        beq @cms_done
        ; Call callback
        lda @cms_sel
        jsr @cms_cb
@cms_done
        lda @cms_sel
        bra @cms_exit
@cms_cb jml [@cms_cblo]
@cms_exit
        bra @cms_end
@cms_sel ds 2
@cms_off ds 2
@cms_cblo ds 2
@cms_cbhi ds 2
@cms_end
        MEND

;-----------------------------------------------------------
; _ChoiceMenuGetSelection - Get current selection
;
; INPUT:
;   &menu = menu structure
;
; OUTPUT:
;   A = current selection index
;-----------------------------------------------------------
        MACRO
&lab    _ChoiceMenuGetSelection &menu
&lab    lda &menu+CMENU_SEL
        MEND

;-----------------------------------------------------------
; _ChoiceMenuClose - Close choice menu
;
; INPUT:
;   &menu = menu structure
;-----------------------------------------------------------
        MACRO
&lab    _ChoiceMenuClose &menu
&lab    lda #0
        sta &menu+CMENU_FLAGS
        MEND




