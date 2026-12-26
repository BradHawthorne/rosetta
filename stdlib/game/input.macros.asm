;-----------------------------------------------------------
; input.macros.asm - Enhanced Game Input Macros
; Part of the Rosetta Standard Library
;
; Provides macros for game input handling with features
; like button edge detection, joystick deadzones, and
; input buffering.
;-----------------------------------------------------------

;-----------------------------------------------------------
; INPUT STATE STRUCTURE
;
; Tracks current and previous input for edge detection.
;
;   +0: Current buttons (word)
;   +2: Previous buttons (word)
;   +4: Pressed this frame (word) - rising edge
;   +6: Released this frame (word) - falling edge
;   +8: Paddle 0 value (word, 0-255)
;  +10: Paddle 1 value (word, 0-255)
;  +12: Joystick X (word, signed -128 to 127)
;  +14: Joystick Y (word, signed -128 to 127)
;  +16: Deadzone threshold (word, default 16)
;  +18: Last key pressed (word)
;  +20: Key buffer (8 keys)
;  +28: Key buffer head (word)
;  +30: Key buffer tail (word)
;-----------------------------------------------------------

INP_BUTTONS     equ 0
INP_PREVBTN     equ 2
INP_PRESSED     equ 4
INP_RELEASED    equ 6
INP_PADDLE0     equ 8
INP_PADDLE1     equ 10
INP_JOYX        equ 12
INP_JOYY        equ 14
INP_DEADZONE    equ 16
INP_LASTKEY     equ 18
INP_KEYBUF      equ 20
INP_KEYHEAD     equ 28
INP_KEYTAIL     equ 30
INP_SIZE        equ 32

;-----------------------------------------------------------
; Button Bit Definitions
;-----------------------------------------------------------

BTN_BUTTON0     equ $0001       ; Button 0 (open apple)
BTN_BUTTON1     equ $0002       ; Button 1 (closed apple)
BTN_BUTTON2     equ $0004       ; Button 2 (shift key as button)
BTN_UP          equ $0010       ; Joystick up
BTN_DOWN        equ $0020       ; Joystick down
BTN_LEFT        equ $0040       ; Joystick left
BTN_RIGHT       equ $0080       ; Joystick right
BTN_START       equ $0100       ; Start (Escape key)
BTN_SELECT      equ $0200       ; Select (Tab key)

;-----------------------------------------------------------
; _InputInit - Initialize input system
;
; INPUT:
;   &inp = input state structure
;-----------------------------------------------------------
        MACRO
&lab    _InputInit &inp
&lab    stz &inp+INP_BUTTONS
        stz &inp+INP_PREVBTN
        stz &inp+INP_PRESSED
        stz &inp+INP_RELEASED
        stz &inp+INP_PADDLE0
        stz &inp+INP_PADDLE1
        stz &inp+INP_JOYX
        stz &inp+INP_JOYY
        lda #16                 ; Default deadzone
        sta &inp+INP_DEADZONE
        stz &inp+INP_LASTKEY
        stz &inp+INP_KEYHEAD
        stz &inp+INP_KEYTAIL
        MEND

;-----------------------------------------------------------
; _InputSetDeadzone - Set joystick deadzone
;
; INPUT:
;   &inp = input state
;   A = deadzone threshold (0-127)
;-----------------------------------------------------------
        MACRO
&lab    _InputSetDeadzone &inp
&lab    sta &inp+INP_DEADZONE
        MEND

;-----------------------------------------------------------
; _InputUpdate - Read all inputs (call once per frame)
;
; INPUT:
;   &inp = input state structure
;
; Reads buttons, paddles, and keyboard. Updates edge flags.
;-----------------------------------------------------------
        MACRO
&lab    _InputUpdate &inp
&lab    ; Save previous button state
        lda &inp+INP_BUTTONS
        sta &inp+INP_PREVBTN
        ; Read hardware buttons
        stz &inp+INP_BUTTONS
        ; Button 0 (open apple)
        lda $C061
        bpl @iu_nb0
        lda &inp+INP_BUTTONS
        ora #BTN_BUTTON0
        sta &inp+INP_BUTTONS
@iu_nb0
        ; Button 1 (closed apple)
        lda $C062
        bpl @iu_nb1
        lda &inp+INP_BUTTONS
        ora #BTN_BUTTON1
        sta &inp+INP_BUTTONS
@iu_nb1
        ; Button 2 (shift)
        lda $C063
        bpl @iu_nb2
        lda &inp+INP_BUTTONS
        ora #BTN_BUTTON2
        sta &inp+INP_BUTTONS
@iu_nb2
        ; Read paddle 0
        jsr @iu_rdpdl0
        sta &inp+INP_PADDLE0
        ; Read paddle 1
        jsr @iu_rdpdl1
        sta &inp+INP_PADDLE1
        ; Convert to signed joystick (-128 to 127)
        ; Center is ~128, so subtract 128
        lda &inp+INP_PADDLE0
        sec
        sbc #128
        sta &inp+INP_JOYX
        lda &inp+INP_PADDLE1
        sec
        sbc #128
        sta &inp+INP_JOYY
        ; Apply deadzone and set direction buttons
        lda &inp+INP_JOYX
        bpl @iu_xpos
        ; X negative - check left
        eor #$FFFF
        inc a                   ; Negate to get magnitude
        cmp &inp+INP_DEADZONE
        bcc @iu_xdone
        lda &inp+INP_BUTTONS
        ora #BTN_LEFT
        sta &inp+INP_BUTTONS
        bra @iu_xdone
@iu_xpos
        ; X positive - check right
        cmp &inp+INP_DEADZONE
        bcc @iu_xdone
        lda &inp+INP_BUTTONS
        ora #BTN_RIGHT
        sta &inp+INP_BUTTONS
@iu_xdone
        lda &inp+INP_JOYY
        bpl @iu_ypos
        ; Y negative - check up
        eor #$FFFF
        inc a
        cmp &inp+INP_DEADZONE
        bcc @iu_ydone
        lda &inp+INP_BUTTONS
        ora #BTN_UP
        sta &inp+INP_BUTTONS
        bra @iu_ydone
@iu_ypos
        ; Y positive - check down
        cmp &inp+INP_DEADZONE
        bcc @iu_ydone
        lda &inp+INP_BUTTONS
        ora #BTN_DOWN
        sta &inp+INP_BUTTONS
@iu_ydone
        ; Check keyboard for Start/Select
        lda $C000
        bpl @iu_nokey
        sta &inp+INP_LASTKEY
        sta $C010               ; Clear strobe
        and #$7F
        cmp #$1B                ; Escape = Start
        bne @iu_notesc
        lda &inp+INP_BUTTONS
        ora #BTN_START
        sta &inp+INP_BUTTONS
@iu_notesc
        lda &inp+INP_LASTKEY
        and #$7F
        cmp #$09                ; Tab = Select
        bne @iu_nottab
        lda &inp+INP_BUTTONS
        ora #BTN_SELECT
        sta &inp+INP_BUTTONS
@iu_nottab
@iu_nokey
        ; Calculate edge detection
        ; Pressed = current AND NOT previous
        lda &inp+INP_BUTTONS
        sta @iu_cur
        lda &inp+INP_PREVBTN
        eor #$FFFF
        and @iu_cur
        sta &inp+INP_PRESSED
        ; Released = previous AND NOT current
        lda &inp+INP_PREVBTN
        sta @iu_prev
        lda &inp+INP_BUTTONS
        eor #$FFFF
        and @iu_prev
        sta &inp+INP_RELEASED
        bra @iu_done
        ; Paddle reading subroutines
@iu_rdpdl0
        lda $C070               ; Trigger paddles
        ldy #0
@iu_p0lp
        lda $C064               ; Paddle 0
        bpl @iu_p0dn
        iny
        bne @iu_p0lp
@iu_p0dn
        tya
        rts
@iu_rdpdl1
        lda $C070               ; Trigger paddles
        ldy #0
@iu_p1lp
        lda $C065               ; Paddle 1
        bpl @iu_p1dn
        iny
        bne @iu_p1lp
@iu_p1dn
        tya
        rts
@iu_cur ds 2
@iu_prev ds 2
@iu_done
        MEND

;-----------------------------------------------------------
; _InputButton - Check if button is currently held
;
; INPUT:
;   &inp = input state
;   A = button mask (BTN_*)
;
; OUTPUT:
;   Z = clear if held, set if not held
;-----------------------------------------------------------
        MACRO
&lab    _InputButton &inp
&lab    and &inp+INP_BUTTONS
        MEND

;-----------------------------------------------------------
; _InputPressed - Check if button was just pressed
;
; INPUT:
;   &inp = input state
;   A = button mask
;
; OUTPUT:
;   Z = clear if just pressed
;-----------------------------------------------------------
        MACRO
&lab    _InputPressed &inp
&lab    and &inp+INP_PRESSED
        MEND

;-----------------------------------------------------------
; _InputReleased - Check if button was just released
;
; INPUT:
;   &inp = input state
;   A = button mask
;
; OUTPUT:
;   Z = clear if just released
;-----------------------------------------------------------
        MACRO
&lab    _InputReleased &inp
&lab    and &inp+INP_RELEASED
        MEND

;-----------------------------------------------------------
; _InputJoyX - Get joystick X axis
;
; INPUT:
;   &inp = input state
;
; OUTPUT:
;   A = X value (-128 to 127, signed)
;-----------------------------------------------------------
        MACRO
&lab    _InputJoyX &inp
&lab    lda &inp+INP_JOYX
        MEND

;-----------------------------------------------------------
; _InputJoyY - Get joystick Y axis
;
; INPUT:
;   &inp = input state
;
; OUTPUT:
;   A = Y value (-128 to 127, signed)
;-----------------------------------------------------------
        MACRO
&lab    _InputJoyY &inp
&lab    lda &inp+INP_JOYY
        MEND

;-----------------------------------------------------------
; _InputAnyButton - Check if any button pressed
;
; INPUT:
;   &inp = input state
;
; OUTPUT:
;   Z = clear if any button pressed
;   A = button mask
;-----------------------------------------------------------
        MACRO
&lab    _InputAnyButton &inp
&lab    lda &inp+INP_PRESSED
        MEND

;-----------------------------------------------------------
; _InputDirX - Get X direction (-1, 0, or 1)
;
; INPUT:
;   &inp = input state
;
; OUTPUT:
;   A = -1 (left), 0 (center), or 1 (right)
;-----------------------------------------------------------
        MACRO
&lab    _InputDirX &inp
&lab    lda &inp+INP_BUTTONS
        and #BTN_LEFT
        bne @idx_left
        lda &inp+INP_BUTTONS
        and #BTN_RIGHT
        beq @idx_zero
        lda #1
        bra @idx_done
@idx_left
        lda #$FFFF              ; -1
        bra @idx_done
@idx_zero
        lda #0
@idx_done
        MEND

;-----------------------------------------------------------
; _InputDirY - Get Y direction (-1, 0, or 1)
;
; INPUT:
;   &inp = input state
;
; OUTPUT:
;   A = -1 (up), 0 (center), or 1 (down)
;-----------------------------------------------------------
        MACRO
&lab    _InputDirY &inp
&lab    lda &inp+INP_BUTTONS
        and #BTN_UP
        bne @idy_up
        lda &inp+INP_BUTTONS
        and #BTN_DOWN
        beq @idy_zero
        lda #1
        bra @idy_done
@idy_up
        lda #$FFFF              ; -1
        bra @idy_done
@idy_zero
        lda #0
@idy_done
        MEND

;-----------------------------------------------------------
; _InputWaitRelease - Wait for all buttons to be released
;
; INPUT:
;   &inp = input state
;-----------------------------------------------------------
        MACRO
&lab    _InputWaitRelease &inp
&lab
@iwr_lp _InputUpdate &inp
        lda &inp+INP_BUTTONS
        and #BTN_BUTTON0+BTN_BUTTON1+BTN_START+BTN_SELECT
        bne @iwr_lp
        MEND


