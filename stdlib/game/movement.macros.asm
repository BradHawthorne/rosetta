;-----------------------------------------------------------
; movement.macros.asm - Character Movement Controller
; Part of the Rosetta Standard Library
;
; Provides smooth character movement:
; - Acceleration/deceleration
; - Top speed limiting
; - Friction
; - Dash mechanics
; - Direction facing
;-----------------------------------------------------------

;-----------------------------------------------------------
; MOVEMENT CONTROLLER STRUCTURE
;
;   +0: X velocity (word, 8.8 signed)
;   +2: Y velocity (word, 8.8 signed)
;   +4: Max speed (word, 8.8)
;   +6: Acceleration (word, 8.8)
;   +8: Deceleration (word, 8.8, friction)
;  +10: Facing (word, 0=right, 1=left, 2=up, 3=down)
;  +12: State (word)
;  +14: Dash speed (word, 8.8)
;  +16: Dash duration (word, frames)
;  +18: Dash timer (word, current)
;  +20: Dash cooldown (word, frames)
;  +22: Cooldown timer (word, current)
;  +24: Flags (word)
;-----------------------------------------------------------

MOVE_VX         equ 0
MOVE_VY         equ 2
MOVE_MAXSPD     equ 4
MOVE_ACCEL      equ 6
MOVE_DECEL      equ 8
MOVE_FACING     equ 10
MOVE_STATE      equ 12
MOVE_DASHSPD    equ 14
MOVE_DASHDUR    equ 16
MOVE_DASHTIMER  equ 18
MOVE_DASHCD     equ 20
MOVE_CDTIMER    equ 22
MOVE_FLAGS      equ 24
MOVE_SIZE       equ 26

; Facing directions
FACE_RIGHT      equ 0
FACE_LEFT       equ 1
FACE_UP         equ 2
FACE_DOWN       equ 3

; Movement states
MOVEST_IDLE     equ 0
MOVEST_WALK     equ 1
MOVEST_RUN      equ 2
MOVEST_DASH     equ 3
MOVEST_SLIDE    equ 4           ; Sliding (no control)

; Movement flags
MOVEF_ACTIVE    equ $0001
MOVEF_CANMOVE   equ $0002       ; Can accept input
MOVEF_CANDASH   equ $0004       ; Dash enabled
MOVEF_8WAY      equ $0008       ; 8-directional (vs 4-way)
MOVEF_DIAGSLOW  equ $0010       ; Slow diagonal movement

;-----------------------------------------------------------
; _MoveCtrlInit - Initialize movement controller
;
; INPUT:
;   &ctrl = controller structure
;   &maxspd = maximum speed (8.8)
;   &accel = acceleration (8.8)
;   &decel = deceleration (8.8)
;-----------------------------------------------------------
        MACRO
&lab    _MoveCtrlInit &ctrl,&maxspd,&accel,&decel
&lab    stz &ctrl+MOVE_VX
        stz &ctrl+MOVE_VY
        lda #&maxspd
        sta &ctrl+MOVE_MAXSPD
        lda #&accel
        sta &ctrl+MOVE_ACCEL
        lda #&decel
        sta &ctrl+MOVE_DECEL
        lda #FACE_RIGHT
        sta &ctrl+MOVE_FACING
        lda #MOVEST_IDLE
        sta &ctrl+MOVE_STATE
        lda #$0400              ; 4.0 dash speed
        sta &ctrl+MOVE_DASHSPD
        lda #15                 ; 0.25s dash
        sta &ctrl+MOVE_DASHDUR
        stz &ctrl+MOVE_DASHTIMER
        lda #30                 ; 0.5s cooldown
        sta &ctrl+MOVE_DASHCD
        stz &ctrl+MOVE_CDTIMER
        lda #MOVEF_ACTIVE|MOVEF_CANMOVE|MOVEF_CANDASH|MOVEF_8WAY
        sta &ctrl+MOVE_FLAGS
        MEND

;-----------------------------------------------------------
; _MoveInput - Apply movement input
;
; INPUT:
;   &ctrl = controller structure
;   A = X input (-1, 0, +1)
;   X = Y input (-1, 0, +1)
;
; Call with desired direction each frame.
;-----------------------------------------------------------
        MACRO
&lab    _MoveInput &ctrl
&lab    sta @mi_dx
        stx @mi_dy
        ; Check if can move
        lda &ctrl+MOVE_FLAGS
        and #MOVEF_CANMOVE
        beq @mi_done
        ; Check if dashing
        lda &ctrl+MOVE_STATE
        cmp #MOVEST_DASH
        beq @mi_done
        ; Check for input
        lda @mi_dx
        ora @mi_dy
        bne @mi_hasinput
        ; No input - decelerate
        lda &ctrl+MOVE_STATE
        cmp #MOVEST_IDLE
        beq @mi_done
        ; Decel X
        lda &ctrl+MOVE_VX
        beq @mi_decy
        bpl @mi_decxp
        clc
        adc &ctrl+MOVE_DECEL
        bpl @mi_zerox
        sta &ctrl+MOVE_VX
        bra @mi_decy
@mi_decxp
        sec
        sbc &ctrl+MOVE_DECEL
        bmi @mi_zerox
        sta &ctrl+MOVE_VX
        bra @mi_decy
@mi_zerox
        stz &ctrl+MOVE_VX
@mi_decy
        lda &ctrl+MOVE_VY
        beq @mi_checkidle
        bpl @mi_decyp
        clc
        adc &ctrl+MOVE_DECEL
        bpl @mi_zeroy
        sta &ctrl+MOVE_VY
        bra @mi_checkidle
@mi_decyp
        sec
        sbc &ctrl+MOVE_DECEL
        bmi @mi_zeroy
        sta &ctrl+MOVE_VY
        bra @mi_checkidle
@mi_zeroy
        stz &ctrl+MOVE_VY
@mi_checkidle
        lda &ctrl+MOVE_VX
        ora &ctrl+MOVE_VY
        bne @mi_done
        lda #MOVEST_IDLE
        sta &ctrl+MOVE_STATE
        bra @mi_done
@mi_hasinput
        ; Set facing
        lda @mi_dx
        beq @mi_facey
        bpl @mi_faceright
        lda #FACE_LEFT
        bra @mi_setface
@mi_faceright
        lda #FACE_RIGHT
        bra @mi_setface
@mi_facey
        lda @mi_dy
        beq @mi_accel
        bpl @mi_facedown
        lda #FACE_UP
        bra @mi_setface
@mi_facedown
        lda #FACE_DOWN
@mi_setface
        sta &ctrl+MOVE_FACING
@mi_accel
        ; Accelerate X
        lda @mi_dx
        beq @mi_accely
        bpl @mi_accelxp
        ; Accelerate left
        lda &ctrl+MOVE_VX
        sec
        sbc &ctrl+MOVE_ACCEL
        sta @mi_newvx
        ; Clamp to -max
        lda &ctrl+MOVE_MAXSPD
        eor #$FFFF
        inc a
        sta @mi_negmax
        lda @mi_newvx
        cmp @mi_negmax
        bpl @mi_storex
        lda @mi_negmax
        bra @mi_storex
@mi_accelxp
        ; Accelerate right
        lda &ctrl+MOVE_VX
        clc
        adc &ctrl+MOVE_ACCEL
        sta @mi_newvx
        cmp &ctrl+MOVE_MAXSPD
        bmi @mi_storex
        lda &ctrl+MOVE_MAXSPD
@mi_storex
        sta &ctrl+MOVE_VX
@mi_accely
        lda @mi_dy
        beq @mi_setstate
        bpl @mi_accelyp
        ; Accelerate up
        lda &ctrl+MOVE_VY
        sec
        sbc &ctrl+MOVE_ACCEL
        sta @mi_newvy
        lda &ctrl+MOVE_MAXSPD
        eor #$FFFF
        inc a
        sta @mi_negmax
        lda @mi_newvy
        cmp @mi_negmax
        bpl @mi_storey
        lda @mi_negmax
        bra @mi_storey
@mi_accelyp
        ; Accelerate down
        lda &ctrl+MOVE_VY
        clc
        adc &ctrl+MOVE_ACCEL
        sta @mi_newvy
        cmp &ctrl+MOVE_MAXSPD
        bmi @mi_storey
        lda &ctrl+MOVE_MAXSPD
@mi_storey
        sta &ctrl+MOVE_VY
@mi_setstate
        lda #MOVEST_WALK
        sta &ctrl+MOVE_STATE
@mi_done
        bra @mi_exit
@mi_dx  ds 2
@mi_dy  ds 2
@mi_newvx ds 2
@mi_newvy ds 2
@mi_negmax ds 2
@mi_exit
        MEND

;-----------------------------------------------------------
; _MoveDash - Initiate a dash
;
; INPUT:
;   &ctrl = controller structure
;
; OUTPUT:
;   C = set if dash started
;-----------------------------------------------------------
        MACRO
&lab    _MoveDash &ctrl
&lab    ; Check if can dash
        lda &ctrl+MOVE_FLAGS
        and #MOVEF_CANDASH
        beq @md_fail
        lda &ctrl+MOVE_CDTIMER
        bne @md_fail
        lda &ctrl+MOVE_STATE
        cmp #MOVEST_DASH
        beq @md_fail
        ; Start dash in facing direction
        lda &ctrl+MOVE_FACING
        cmp #FACE_RIGHT
        bne @md_chkleft
        lda &ctrl+MOVE_DASHSPD
        sta &ctrl+MOVE_VX
        stz &ctrl+MOVE_VY
        bra @md_start
@md_chkleft
        cmp #FACE_LEFT
        bne @md_chkup
        lda &ctrl+MOVE_DASHSPD
        eor #$FFFF
        inc a
        sta &ctrl+MOVE_VX
        stz &ctrl+MOVE_VY
        bra @md_start
@md_chkup
        cmp #FACE_UP
        bne @md_down
        stz &ctrl+MOVE_VX
        lda &ctrl+MOVE_DASHSPD
        eor #$FFFF
        inc a
        sta &ctrl+MOVE_VY
        bra @md_start
@md_down
        stz &ctrl+MOVE_VX
        lda &ctrl+MOVE_DASHSPD
        sta &ctrl+MOVE_VY
@md_start
        lda #MOVEST_DASH
        sta &ctrl+MOVE_STATE
        lda &ctrl+MOVE_DASHDUR
        sta &ctrl+MOVE_DASHTIMER
        sec
        bra @md_done
@md_fail
        clc
@md_done
        MEND

;-----------------------------------------------------------
; _MoveGetVelocity - Get current velocity
;
; INPUT:
;   &ctrl = controller structure
;
; OUTPUT:
;   A = X velocity (8.8)
;   X = Y velocity (8.8)
;-----------------------------------------------------------
        MACRO
&lab    _MoveGetVelocity &ctrl
&lab    ldx &ctrl+MOVE_VY
        lda &ctrl+MOVE_VX
        MEND

;-----------------------------------------------------------
; _MoveGetDelta - Get position delta (integer)
;
; INPUT:
;   &ctrl = controller structure
;
; OUTPUT:
;   A = X delta
;   X = Y delta
;-----------------------------------------------------------
        MACRO
&lab    _MoveGetDelta &ctrl
&lab    lda &ctrl+MOVE_VX
        bpl @mgd_xp
        ; Negative - shift and sign extend
        xba
        ora #$FF00
        bra @mgd_xdone
@mgd_xp xba
        and #$00FF
@mgd_xdone
        sta @mgd_dx
        lda &ctrl+MOVE_VY
        bpl @mgd_yp
        xba
        ora #$FF00
        bra @mgd_ydone
@mgd_yp xba
        and #$00FF
@mgd_ydone
        tax
        lda @mgd_dx
        bra @mgd_exit
@mgd_dx ds 2
@mgd_exit
        MEND

;-----------------------------------------------------------
; _MoveStop - Stop all movement
;
; INPUT:
;   &ctrl = controller structure
;-----------------------------------------------------------
        MACRO
&lab    _MoveStop &ctrl
&lab    stz &ctrl+MOVE_VX
        stz &ctrl+MOVE_VY
        lda #MOVEST_IDLE
        sta &ctrl+MOVE_STATE
        MEND

;-----------------------------------------------------------
; _MoveSetEnabled - Enable/disable movement input
;
; INPUT:
;   &ctrl = controller structure
;   A = 1=enabled, 0=disabled
;-----------------------------------------------------------
        MACRO
&lab    _MoveSetEnabled &ctrl
&lab    cmp #0
        beq @mse_dis
        lda &ctrl+MOVE_FLAGS
        ora #MOVEF_CANMOVE
        bra @mse_store
@mse_dis
        lda &ctrl+MOVE_FLAGS
        and #$FFFF-MOVEF_CANMOVE
@mse_store
        sta &ctrl+MOVE_FLAGS
        MEND

;-----------------------------------------------------------
; _MoveIsMoving - Check if currently moving
;
; INPUT:
;   &ctrl = controller structure
;
; OUTPUT:
;   Z = clear if moving
;-----------------------------------------------------------
        MACRO
&lab    _MoveIsMoving &ctrl
&lab    lda &ctrl+MOVE_STATE
        cmp #MOVEST_IDLE
        beq @mim_no
        lda #1
        bra @mim_done
@mim_no lda #0
@mim_done
        MEND

;-----------------------------------------------------------
; _MoveIsDashing - Check if currently dashing
;
; INPUT:
;   &ctrl = controller structure
;
; OUTPUT:
;   Z = clear if dashing
;-----------------------------------------------------------
        MACRO
&lab    _MoveIsDashing &ctrl
&lab    lda &ctrl+MOVE_STATE
        cmp #MOVEST_DASH
        beq @mid_yes
        lda #0
        bra @mid_done
@mid_yes
        lda #1
@mid_done
        MEND

;-----------------------------------------------------------
; _MoveUpdate - Update movement controller
;
; INPUT:
;   &ctrl = controller structure
;
; Call once per frame.
;-----------------------------------------------------------
        MACRO
&lab    _MoveUpdate &ctrl
&lab    ; Update dash
        lda &ctrl+MOVE_STATE
        cmp #MOVEST_DASH
        bne @mu_cd
        lda &ctrl+MOVE_DASHTIMER
        beq @mu_enddash
        dec a
        sta &ctrl+MOVE_DASHTIMER
        bra @mu_done
@mu_enddash
        ; End dash, start cooldown
        lda #MOVEST_SLIDE
        sta &ctrl+MOVE_STATE
        lda &ctrl+MOVE_DASHCD
        sta &ctrl+MOVE_CDTIMER
@mu_cd
        ; Update cooldown
        lda &ctrl+MOVE_CDTIMER
        beq @mu_done
        dec a
        sta &ctrl+MOVE_CDTIMER
@mu_done
        MEND



