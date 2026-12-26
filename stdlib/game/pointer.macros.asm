;-----------------------------------------------------------
; pointer.macros.asm - Pointer/Mouse Input System
; Part of the Rosetta Standard Library
;
; Provides pointer input handling:
; - Position tracking
; - Click/drag detection
; - Double-click detection
; - Drag regions
;-----------------------------------------------------------

;-----------------------------------------------------------
; POINTER STATE STRUCTURE
;
;   +0: Current X (word)
;   +2: Current Y (word)
;   +4: Previous X (word)
;   +6: Previous Y (word)
;   +8: Delta X (word, signed)
;  +10: Delta Y (word, signed)
;  +12: Button state (word)
;  +14: Previous button (word)
;  +16: Click X (word, where button went down)
;  +18: Click Y (word)
;  +20: Click time (word, frames since click)
;  +22: Double click timer (word)
;  +24: Drag start X (word)
;  +26: Drag start Y (word)
;  +28: Flags (word)
;-----------------------------------------------------------

PTR_X           equ 0
PTR_Y           equ 2
PTR_PREVX       equ 4
PTR_PREVY       equ 6
PTR_DX          equ 8
PTR_DY          equ 10
PTR_BUTTON      equ 12
PTR_PREVBTN     equ 14
PTR_CLICKX      equ 16
PTR_CLICKY      equ 18
PTR_CLICKTIME   equ 20
PTR_DBLTIME     equ 22
PTR_DRAGX       equ 24
PTR_DRAGY       equ 26
PTR_FLAGS       equ 28
PTR_SIZE        equ 30

; Button bits
PTRBTN_LEFT     equ $0001
PTRBTN_RIGHT    equ $0002
PTRBTN_MIDDLE   equ $0004

; Pointer flags
PTRF_ACTIVE     equ $0001
PTRF_VISIBLE    equ $0002
PTRF_CLICKED    equ $0004       ; Button just pressed
PTRF_RELEASED   equ $0008       ; Button just released
PTRF_DRAGGING   equ $0010       ; Currently dragging
PTRF_DBLCLICK   equ $0020       ; Double click detected
PTRF_MOVED      equ $0040       ; Moved this frame

; Configuration
PTR_DRAGTHRESH  equ 4           ; Pixels before drag starts
PTR_DBLCLICKMAX equ 20          ; Frames for double-click

;-----------------------------------------------------------
; _PointerInit - Initialize pointer state
;
; INPUT:
;   &ptr = pointer structure
;-----------------------------------------------------------
        MACRO
&lab    _PointerInit &ptr
&lab    stz &ptr+PTR_X
        stz &ptr+PTR_Y
        stz &ptr+PTR_PREVX
        stz &ptr+PTR_PREVY
        stz &ptr+PTR_DX
        stz &ptr+PTR_DY
        stz &ptr+PTR_BUTTON
        stz &ptr+PTR_PREVBTN
        stz &ptr+PTR_CLICKX
        stz &ptr+PTR_CLICKY
        stz &ptr+PTR_CLICKTIME
        stz &ptr+PTR_DBLTIME
        stz &ptr+PTR_DRAGX
        stz &ptr+PTR_DRAGY
        lda #PTRF_ACTIVE+PTRF_VISIBLE
        sta &ptr+PTR_FLAGS
        MEND

;-----------------------------------------------------------
; _PointerUpdate - Update pointer state
;
; INPUT:
;   &ptr = pointer structure
;   A = current X
;   X = current Y
;   Y = button state
;
; Call once per frame with current mouse position.
;-----------------------------------------------------------
        MACRO
&lab    _PointerUpdate &ptr
&lab    sta @pu_x
        stx @pu_y
        sty @pu_btn
        ; Save previous
        lda &ptr+PTR_X
        sta &ptr+PTR_PREVX
        lda &ptr+PTR_Y
        sta &ptr+PTR_PREVY
        lda &ptr+PTR_BUTTON
        sta &ptr+PTR_PREVBTN
        ; Set current
        lda @pu_x
        sta &ptr+PTR_X
        lda @pu_y
        sta &ptr+PTR_Y
        lda @pu_btn
        sta &ptr+PTR_BUTTON
        ; Calculate delta
        lda &ptr+PTR_X
        sec
        sbc &ptr+PTR_PREVX
        sta &ptr+PTR_DX
        lda &ptr+PTR_Y
        sec
        sbc &ptr+PTR_PREVY
        sta &ptr+PTR_DY
        ; Clear transient flags
        lda &ptr+PTR_FLAGS
        and #$FFFF-PTRF_CLICKED-PTRF_RELEASED-PTRF_DBLCLICK-PTRF_MOVED
        sta &ptr+PTR_FLAGS
        ; Check movement
        lda &ptr+PTR_DX
        ora &ptr+PTR_DY
        beq @pu_chkbtn
        lda &ptr+PTR_FLAGS
        ora #PTRF_MOVED
        sta &ptr+PTR_FLAGS
@pu_chkbtn
        ; Check button press
        lda &ptr+PTR_BUTTON
        and #PTRBTN_LEFT
        beq @pu_chkrel
        lda &ptr+PTR_PREVBTN
        and #PTRBTN_LEFT
        bne @pu_chkdrag
        ; Button just pressed
        lda &ptr+PTR_FLAGS
        ora #PTRF_CLICKED
        sta &ptr+PTR_FLAGS
        ; Record click position
        lda &ptr+PTR_X
        sta &ptr+PTR_CLICKX
        sta &ptr+PTR_DRAGX
        lda &ptr+PTR_Y
        sta &ptr+PTR_CLICKY
        sta &ptr+PTR_DRAGY
        ; Check double-click
        lda &ptr+PTR_DBLTIME
        beq @pu_startdbl
        cmp #PTR_DBLCLICKMAX
        bcs @pu_startdbl
        ; Double click!
        lda &ptr+PTR_FLAGS
        ora #PTRF_DBLCLICK
        sta &ptr+PTR_FLAGS
        stz &ptr+PTR_DBLTIME
        bra @pu_chkdrag
@pu_startdbl
        stz &ptr+PTR_DBLTIME
        stz &ptr+PTR_CLICKTIME
        bra @pu_chkdrag
@pu_chkrel
        ; Check button release
        lda &ptr+PTR_PREVBTN
        and #PTRBTN_LEFT
        beq @pu_updtime
        ; Button just released
        lda &ptr+PTR_FLAGS
        ora #PTRF_RELEASED
        and #$FFFF-PTRF_DRAGGING
        sta &ptr+PTR_FLAGS
        bra @pu_updtime
@pu_chkdrag
        ; Check if dragging
        lda &ptr+PTR_FLAGS
        and #PTRF_DRAGGING
        bne @pu_updtime
        ; Check drag threshold
        lda &ptr+PTR_X
        sec
        sbc &ptr+PTR_DRAGX
        bpl @pu_dxpos
        eor #$FFFF
        inc a
@pu_dxpos
        cmp #PTR_DRAGTHRESH
        bcs @pu_startdrag
        lda &ptr+PTR_Y
        sec
        sbc &ptr+PTR_DRAGY
        bpl @pu_dypos
        eor #$FFFF
        inc a
@pu_dypos
        cmp #PTR_DRAGTHRESH
        bcc @pu_updtime
@pu_startdrag
        lda &ptr+PTR_FLAGS
        ora #PTRF_DRAGGING
        sta &ptr+PTR_FLAGS
@pu_updtime
        ; Update timers
        inc &ptr+PTR_CLICKTIME
        lda &ptr+PTR_DBLTIME
        beq @pu_chkdblstart
        inc &ptr+PTR_DBLTIME
        bra @pu_done
@pu_chkdblstart
        lda &ptr+PTR_FLAGS
        and #PTRF_RELEASED
        beq @pu_done
        lda #1
        sta &ptr+PTR_DBLTIME
@pu_done
        bra @pu_exit
@pu_x   ds 2
@pu_y   ds 2
@pu_btn ds 2
@pu_exit
        MEND

;-----------------------------------------------------------
; _PointerClicked - Check if clicked this frame
;
; INPUT:
;   &ptr = pointer structure
;
; OUTPUT:
;   C = set if clicked
;-----------------------------------------------------------
        MACRO
&lab    _PointerClicked &ptr
&lab    lda &ptr+PTR_FLAGS
        and #PTRF_CLICKED
        beq @pc_no
        sec
        bra @pc_done
@pc_no  clc
@pc_done
        MEND

;-----------------------------------------------------------
; _PointerReleased - Check if released this frame
;
; INPUT:
;   &ptr = pointer structure
;
; OUTPUT:
;   C = set if released
;-----------------------------------------------------------
        MACRO
&lab    _PointerReleased &ptr
&lab    lda &ptr+PTR_FLAGS
        and #PTRF_RELEASED
        beq @pr_no
        sec
        bra @pr_done
@pr_no  clc
@pr_done
        MEND

;-----------------------------------------------------------
; _PointerDoubleClick - Check double-click
;
; INPUT:
;   &ptr = pointer structure
;
; OUTPUT:
;   C = set if double-clicked
;-----------------------------------------------------------
        MACRO
&lab    _PointerDoubleClick &ptr
&lab    lda &ptr+PTR_FLAGS
        and #PTRF_DBLCLICK
        beq @pdc_no
        sec
        bra @pdc_done
@pdc_no clc
@pdc_done
        MEND

;-----------------------------------------------------------
; _PointerDragging - Check if dragging
;
; INPUT:
;   &ptr = pointer structure
;
; OUTPUT:
;   C = set if dragging
;-----------------------------------------------------------
        MACRO
&lab    _PointerDragging &ptr
&lab    lda &ptr+PTR_FLAGS
        and #PTRF_DRAGGING
        beq @pd_no
        sec
        bra @pd_done
@pd_no  clc
@pd_done
        MEND

;-----------------------------------------------------------
; _PointerGetDragDelta - Get drag delta from start
;
; INPUT:
;   &ptr = pointer structure
;
; OUTPUT:
;   A = delta X (signed)
;   X = delta Y (signed)
;-----------------------------------------------------------
        MACRO
&lab    _PointerGetDragDelta &ptr
&lab    lda &ptr+PTR_Y
        sec
        sbc &ptr+PTR_DRAGY
        tax
        lda &ptr+PTR_X
        sec
        sbc &ptr+PTR_DRAGX
        MEND

;-----------------------------------------------------------
; _PointerInRect - Check if pointer in rectangle
;
; INPUT:
;   &ptr = pointer structure
;   Stack: x, y, width, height (words)
;
; OUTPUT:
;   C = set if inside
;-----------------------------------------------------------
        MACRO
&lab    _PointerInRect &ptr
&lab    ply                     ; Return
        pla
        sta @pir_h
        pla
        sta @pir_w
        pla
        sta @pir_y
        pla
        sta @pir_x
        phy
        ; Check X bounds
        lda &ptr+PTR_X
        cmp @pir_x
        bcc @pir_no
        lda @pir_x
        clc
        adc @pir_w
        cmp &ptr+PTR_X
        bcc @pir_no
        beq @pir_no
        ; Check Y bounds
        lda &ptr+PTR_Y
        cmp @pir_y
        bcc @pir_no
        lda @pir_y
        clc
        adc @pir_h
        cmp &ptr+PTR_Y
        bcc @pir_no
        beq @pir_no
        sec
        bra @pir_done
@pir_no clc
@pir_done
        bra @pir_exit
@pir_x  ds 2
@pir_y  ds 2
@pir_w  ds 2
@pir_h  ds 2
@pir_exit
        MEND

;-----------------------------------------------------------
; _PointerClickedInRect - Check click in rectangle
;
; INPUT:
;   &ptr = pointer structure
;   Stack: x, y, width, height (words)
;
; OUTPUT:
;   C = set if clicked inside
;-----------------------------------------------------------
        MACRO
&lab    _PointerClickedInRect &ptr
&lab    ply                     ; Return
        pla
        sta @pcir_h
        pla
        sta @pcir_w
        pla
        sta @pcir_y
        pla
        sta @pcir_x
        phy
        ; Check if clicked
        lda &ptr+PTR_FLAGS
        and #PTRF_CLICKED
        beq @pcir_no
        ; Check X bounds
        lda &ptr+PTR_CLICKX
        cmp @pcir_x
        bcc @pcir_no
        lda @pcir_x
        clc
        adc @pcir_w
        cmp &ptr+PTR_CLICKX
        bcc @pcir_no
        beq @pcir_no
        ; Check Y bounds
        lda &ptr+PTR_CLICKY
        cmp @pcir_y
        bcc @pcir_no
        lda @pcir_y
        clc
        adc @pcir_h
        cmp &ptr+PTR_CLICKY
        bcc @pcir_no
        beq @pcir_no
        sec
        bra @pcir_done
@pcir_no clc
@pcir_done
        bra @pcir_exit
@pcir_x ds 2
@pcir_y ds 2
@pcir_w ds 2
@pcir_h ds 2
@pcir_exit
        MEND

;-----------------------------------------------------------
; _PointerGetPos - Get current position
;
; INPUT:
;   &ptr = pointer structure
;
; OUTPUT:
;   A = X
;   X = Y
;-----------------------------------------------------------
        MACRO
&lab    _PointerGetPos &ptr
&lab    ldx &ptr+PTR_Y
        lda &ptr+PTR_X
        MEND

;-----------------------------------------------------------
; _PointerGetDelta - Get movement delta
;
; INPUT:
;   &ptr = pointer structure
;
; OUTPUT:
;   A = delta X
;   X = delta Y
;-----------------------------------------------------------
        MACRO
&lab    _PointerGetDelta &ptr
&lab    ldx &ptr+PTR_DY
        lda &ptr+PTR_DX
        MEND

;-----------------------------------------------------------
; _PointerButtonDown - Check if button currently down
;
; INPUT:
;   &ptr = pointer structure
;   A = button mask (PTRBTN_*)
;
; OUTPUT:
;   C = set if down
;-----------------------------------------------------------
        MACRO
&lab    _PointerButtonDown &ptr
&lab    and &ptr+PTR_BUTTON
        beq @pbd_no
        sec
        bra @pbd_done
@pbd_no clc
@pbd_done
        MEND




