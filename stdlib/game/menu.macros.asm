;-----------------------------------------------------------
; menu.macros.asm - Simple Menu System Macros
; Part of the Rosetta Standard Library
;
; Provides a lightweight menu system for games:
; - Vertical menus with cursor
; - Menu item callbacks
; - Basic text rendering helpers
;-----------------------------------------------------------

;-----------------------------------------------------------
; MENU STRUCTURE
;
;   +0: Item count (word)
;   +2: Selected index (word)
;   +4: X position (word)
;   +6: Y position (word)
;   +8: Item height (word, lines between items)
;  +10: Item list pointer (long)
;  +14: Flags (word)
;  +16: Cursor character (word)
;  +18: Scroll offset (word, for scrolling menus)
;  +20: Visible items (word, 0=all visible)
;-----------------------------------------------------------

MENU_COUNT      equ 0
MENU_SELECTED   equ 2
MENU_X          equ 4
MENU_Y          equ 6
MENU_HEIGHT     equ 8
MENU_ITEMS      equ 10
MENU_FLAGS      equ 14
MENU_CURSOR     equ 16
MENU_SCROLL     equ 18
MENU_VISIBLE    equ 20
MENU_SIZE       equ 22

; Menu item structure (pointed to by MENU_ITEMS)
;   +0: Text pointer (long)
;   +4: Callback pointer (long, or 0)
;   +8: User data (word)
;  +10: Flags (word)
MITEM_TEXT      equ 0
MITEM_CALLBACK  equ 4
MITEM_DATA      equ 8
MITEM_FLAGS     equ 10
MITEM_SIZE      equ 12

; Menu flags
MENUF_ACTIVE    equ $0001
MENUF_WRAP      equ $0002       ; Wrap cursor at ends
MENUF_CHANGED   equ $0004       ; Selection changed this frame
MENUF_CONFIRM   equ $0008       ; Item confirmed this frame

; Item flags
MITEMF_DISABLED equ $0001
MITEMF_HIDDEN   equ $0002

;-----------------------------------------------------------
; _MenuInit - Initialize menu
;
; INPUT:
;   &menu = menu structure
;   &items = item array pointer
;   &count = number of items
;   &x = X position (character column)
;   &y = Y position (character row)
;-----------------------------------------------------------
        MACRO
&lab    _MenuInit &menu,&items,&count,&x,&y
&lab    lda #&count
        sta &menu+MENU_COUNT
        stz &menu+MENU_SELECTED
        lda #&x
        sta &menu+MENU_X
        lda #&y
        sta &menu+MENU_Y
        lda #1                  ; Default 1 line per item
        sta &menu+MENU_HEIGHT
        lda #<&items
        sta &menu+MENU_ITEMS
        lda #>&items
        sta &menu+MENU_ITEMS+2
        lda #MENUF_ACTIVE+MENUF_WRAP
        sta &menu+MENU_FLAGS
        lda #'>'                ; Default cursor
        sta &menu+MENU_CURSOR
        stz &menu+MENU_SCROLL
        stz &menu+MENU_VISIBLE
        MEND

;-----------------------------------------------------------
; _MenuSetCursor - Set cursor character
;
; INPUT:
;   &menu = menu structure
;   A = cursor character
;-----------------------------------------------------------
        MACRO
&lab    _MenuSetCursor &menu
&lab    sta &menu+MENU_CURSOR
        MEND

;-----------------------------------------------------------
; _MenuUpdate - Update menu input (call once per frame)
;
; INPUT:
;   &menu = menu structure
;   &input = input state structure (from input.macros.asm)
;
; Handles up/down navigation and button confirm.
;-----------------------------------------------------------
        MACRO
&lab    _MenuUpdate &menu,&input
&lab    ; Check if active
        lda &menu+MENU_FLAGS
        and #MENUF_ACTIVE
        beq @mu_done
        ; Clear frame flags
        lda &menu+MENU_FLAGS
        and #$FFFF-MENUF_CHANGED-MENUF_CONFIRM
        sta &menu+MENU_FLAGS
        ; Check up
        lda #BTN_UP
        _InputPressed &input
        beq @mu_noup
        ; Move up
        lda &menu+MENU_SELECTED
        beq @mu_upwrap
        dec a
        sta &menu+MENU_SELECTED
        bra @mu_changed
@mu_upwrap
        ; At top - check wrap
        lda &menu+MENU_FLAGS
        and #MENUF_WRAP
        beq @mu_noup
        lda &menu+MENU_COUNT
        dec a
        sta &menu+MENU_SELECTED
@mu_changed
        lda &menu+MENU_FLAGS
        ora #MENUF_CHANGED
        sta &menu+MENU_FLAGS
@mu_noup
        ; Check down
        lda #BTN_DOWN
        _InputPressed &input
        beq @mu_nodown
        ; Move down
        lda &menu+MENU_SELECTED
        inc a
        cmp &menu+MENU_COUNT
        bcc @mu_downok
        ; At bottom - check wrap
        lda &menu+MENU_FLAGS
        and #MENUF_WRAP
        beq @mu_nodown
        lda #0
@mu_downok
        sta &menu+MENU_SELECTED
        lda &menu+MENU_FLAGS
        ora #MENUF_CHANGED
        sta &menu+MENU_FLAGS
@mu_nodown
        ; Check confirm (button 0 or Start)
        lda #BTN_BUTTON0+BTN_START
        _InputPressed &input
        beq @mu_noconfirm
        ; Confirm selected item
        lda &menu+MENU_FLAGS
        ora #MENUF_CONFIRM
        sta &menu+MENU_FLAGS
        ; Call item callback if present
        jsr @mu_callback
@mu_noconfirm
@mu_done
        bra @mu_exit
@mu_callback
        ; Get selected item
        lda &menu+MENU_SELECTED
        ; Multiply by item size
        asl a
        asl a                   ; *4
        sta @mu_off
        asl a                   ; *8
        clc
        adc @mu_off             ; *12 (MITEM_SIZE)
        clc
        adc &menu+MENU_ITEMS
        sta @mu_ptr
        lda &menu+MENU_ITEMS+2
        adc #0
        sta @mu_ptr+2
        ; Check if disabled
        ldy #MITEM_FLAGS
        lda (@mu_ptr),y
        and #MITEMF_DISABLED
        bne @mu_cbret
        ; Get callback
        ldy #MITEM_CALLBACK
        lda (@mu_ptr),y
        sta @mu_cb
        iny
        iny
        lda (@mu_ptr),y
        sta @mu_cb+2
        ; Check if null
        ora @mu_cb
        beq @mu_cbret
        ; Get user data
        ldy #MITEM_DATA
        lda (@mu_ptr),y
        ; Call callback (A = user data)
        jsr @mu_docb
@mu_cbret
        rts
@mu_docb
        jml [@mu_cb]
@mu_off ds 2
@mu_ptr ds 4
@mu_cb  ds 4
@mu_exit
        MEND

;-----------------------------------------------------------
; _MenuDraw - Draw menu (text mode)
;
; INPUT:
;   &menu = menu structure
;
; Draws menu items at specified position with cursor.
; Uses text screen at $E00400 (80-col) or $0400 (40-col).
;-----------------------------------------------------------
        MACRO
&lab    _MenuDraw &menu,&textbase
&lab    ; For each item
        ldx #0                  ; Item index
        lda &menu+MENU_Y
        sta @md_y
@md_lp  cpx &menu+MENU_COUNT
        bcs @md_done
        phx
        ; Calculate screen position
        ; Address = base + y * 80 + x (simplified for 40-col)
        lda @md_y
        asl a
        asl a
        asl a                   ; *8
        sta @md_t
        asl a
        asl a                   ; *32
        clc
        adc @md_t               ; *40
        clc
        adc &menu+MENU_X
        tay                     ; Y = screen offset
        ; Draw cursor or space
        plx
        phx
        cpx &menu+MENU_SELECTED
        bne @md_nocur
        lda &menu+MENU_CURSOR
        bra @md_cur
@md_nocur
        lda #' '
@md_cur sep #$20
        sta &textbase,y
        rep #$20
        iny
        ; Get item text pointer
        plx
        phx
        txa
        ; Multiply by MITEM_SIZE (12)
        asl a
        asl a
        sta @md_off
        asl a
        clc
        adc @md_off
        clc
        adc &menu+MENU_ITEMS
        sta @md_iptr
        lda &menu+MENU_ITEMS+2
        adc #0
        sta @md_iptr+2
        ; Get text pointer
        lda (@md_iptr)
        sta @md_tptr
        ldx #2
        lda (@md_iptr,x)
        sta @md_tptr+2
        ; Draw text
        ldx #0
@md_txt sep #$20
        lda (@md_tptr,x)
        beq @md_txtdn
        sta &textbase,y
        rep #$20
        iny
        inx
        cpx #36                 ; Max text length
        bcc @md_txt
@md_txtdn
        rep #$20
        ; Next item
        inc @md_y
        plx
        inx
        bra @md_lp
@md_done
        bra @md_exit
@md_y   ds 2
@md_t   ds 2
@md_off ds 2
@md_iptr ds 4
@md_tptr ds 4
@md_exit
        MEND

;-----------------------------------------------------------
; _MenuGetSelected - Get selected item index
;
; INPUT:
;   &menu = menu structure
;
; OUTPUT:
;   A = selected index
;-----------------------------------------------------------
        MACRO
&lab    _MenuGetSelected &menu
&lab    lda &menu+MENU_SELECTED
        MEND

;-----------------------------------------------------------
; _MenuSetSelected - Set selected item
;
; INPUT:
;   &menu = menu structure
;   A = item index
;-----------------------------------------------------------
        MACRO
&lab    _MenuSetSelected &menu
&lab    cmp &menu+MENU_COUNT
        bcs @mss_done
        sta &menu+MENU_SELECTED
@mss_done
        MEND

;-----------------------------------------------------------
; _MenuConfirmed - Check if item was confirmed this frame
;
; INPUT:
;   &menu = menu structure
;
; OUTPUT:
;   Z = clear if confirmed
;-----------------------------------------------------------
        MACRO
&lab    _MenuConfirmed &menu
&lab    lda &menu+MENU_FLAGS
        and #MENUF_CONFIRM
        MEND

;-----------------------------------------------------------
; _MenuChanged - Check if selection changed this frame
;
; INPUT:
;   &menu = menu structure
;
; OUTPUT:
;   Z = clear if changed
;-----------------------------------------------------------
        MACRO
&lab    _MenuChanged &menu
&lab    lda &menu+MENU_FLAGS
        and #MENUF_CHANGED
        MEND

;-----------------------------------------------------------
; _MenuEnable - Enable menu
;
; INPUT:
;   &menu = menu structure
;-----------------------------------------------------------
        MACRO
&lab    _MenuEnable &menu
&lab    lda &menu+MENU_FLAGS
        ora #MENUF_ACTIVE
        sta &menu+MENU_FLAGS
        MEND

;-----------------------------------------------------------
; _MenuDisable - Disable menu
;
; INPUT:
;   &menu = menu structure
;-----------------------------------------------------------
        MACRO
&lab    _MenuDisable &menu
&lab    lda &menu+MENU_FLAGS
        and #$FFFF-MENUF_ACTIVE
        sta &menu+MENU_FLAGS
        MEND

;-----------------------------------------------------------
; MENU ITEM BUILDER MACROS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _MenuItem - Define a menu item
;
; INPUT:
;   &text = text string pointer
;   &callback = callback function (or 0)
;   &data = user data
;-----------------------------------------------------------
        MACRO
&lab    _MenuItem &text,&callback,&data
&lab    dc.l &text
        dc.l &callback
        dc.w &data
        dc.w 0                  ; flags
        MEND

;-----------------------------------------------------------
; _MenuItemDisabled - Define a disabled menu item
;
; INPUT:
;   &text = text string pointer
;-----------------------------------------------------------
        MACRO
&lab    _MenuItemDisabled &text
&lab    dc.l &text
        dc.l 0
        dc.w 0
        dc.w MITEMF_DISABLED
        MEND


