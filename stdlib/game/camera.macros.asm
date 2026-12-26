;-----------------------------------------------------------
; camera.macros.asm - Camera and Viewport System
; Part of the Rosetta Standard Library
;
; Provides camera management for scrolling games:
; - Smooth camera following
; - Viewport bounds
; - Screen shake effects
; - Multiple camera modes
;-----------------------------------------------------------

;-----------------------------------------------------------
; CAMERA STRUCTURE
;
;   +0: X position (16.16 fixed point)
;   +4: Y position (16.16 fixed point)
;   +8: Target X (16.16 fixed point)
;  +12: Target Y (16.16 fixed point)
;  +16: Viewport width (pixels)
;  +18: Viewport height (pixels)
;  +20: World width (pixels, 0=infinite)
;  +22: World height (pixels, 0=infinite)
;  +24: Follow speed (0-256, 256=instant)
;  +26: Mode (word)
;  +28: Flags (word)
;  +30: Shake X offset (word)
;  +32: Shake Y offset (word)
;  +34: Shake intensity (word)
;  +36: Shake duration (frames)
;  +38: Deadzone X (half-width)
;  +40: Deadzone Y (half-height)
;-----------------------------------------------------------

CAM_X           equ 0
CAM_Y           equ 4
CAM_TARGETX     equ 8
CAM_TARGETY     equ 12
CAM_VIEWW       equ 16
CAM_VIEWH       equ 18
CAM_WORLDW      equ 20
CAM_WORLDH      equ 22
CAM_SPEED       equ 24
CAM_MODE        equ 26
CAM_FLAGS       equ 28
CAM_SHAKEX      equ 30
CAM_SHAKEY      equ 32
CAM_SHAKEINT    equ 34
CAM_SHAKEDUR    equ 36
CAM_DEADZONEX   equ 38
CAM_DEADZONEY   equ 40
CAM_SIZE        equ 42

; Camera modes
CAMMODE_FIXED   equ 0           ; No movement
CAMMODE_FOLLOW  equ 1           ; Follow target smoothly
CAMMODE_SNAP    equ 2           ; Snap to target instantly
CAMMODE_LERP    equ 3           ; Linear interpolation

; Camera flags
CAMF_ACTIVE     equ $0001
CAMF_SHAKING    equ $0002
CAMF_BOUNDED    equ $0004       ; Respect world bounds

;-----------------------------------------------------------
; _CameraInit - Initialize camera
;
; INPUT:
;   &cam = camera structure
;   &vieww = viewport width
;   &viewh = viewport height
;-----------------------------------------------------------
        MACRO
&lab    _CameraInit &cam,&vieww,&viewh
&lab    stz &cam+CAM_X
        stz &cam+CAM_X+2
        stz &cam+CAM_Y
        stz &cam+CAM_Y+2
        stz &cam+CAM_TARGETX
        stz &cam+CAM_TARGETX+2
        stz &cam+CAM_TARGETY
        stz &cam+CAM_TARGETY+2
        lda #&vieww
        sta &cam+CAM_VIEWW
        lda #&viewh
        sta &cam+CAM_VIEWH
        stz &cam+CAM_WORLDW
        stz &cam+CAM_WORLDH
        lda #64                 ; Default follow speed
        sta &cam+CAM_SPEED
        lda #CAMMODE_FOLLOW
        sta &cam+CAM_MODE
        lda #CAMF_ACTIVE
        sta &cam+CAM_FLAGS
        stz &cam+CAM_SHAKEX
        stz &cam+CAM_SHAKEY
        stz &cam+CAM_SHAKEINT
        stz &cam+CAM_SHAKEDUR
        lda #16                 ; Default deadzone
        sta &cam+CAM_DEADZONEX
        sta &cam+CAM_DEADZONEY
        MEND

;-----------------------------------------------------------
; _CameraSetWorld - Set world bounds
;
; INPUT:
;   &cam = camera structure
;   &w = world width (0=infinite)
;   &h = world height (0=infinite)
;-----------------------------------------------------------
        MACRO
&lab    _CameraSetWorld &cam,&w,&h
&lab    lda #&w
        sta &cam+CAM_WORLDW
        lda #&h
        sta &cam+CAM_WORLDH
        lda &cam+CAM_FLAGS
        ora #CAMF_BOUNDED
        sta &cam+CAM_FLAGS
        MEND

;-----------------------------------------------------------
; _CameraSetTarget - Set camera target position
;
; INPUT:
;   &cam = camera structure
;   &x = target X (screen center)
;   &y = target Y (screen center)
;-----------------------------------------------------------
        MACRO
&lab    _CameraSetTarget &cam,&x,&y
&lab    ; Convert to fixed point and offset by half viewport
        lda #&x
        sec
        sbc &cam+CAM_VIEWW
        lsr a                   ; Already subtracted half
        clc
        adc #&x
        stz &cam+CAM_TARGETX
        sta &cam+CAM_TARGETX+2
        lda #&y
        sec
        sbc &cam+CAM_VIEWH
        lsr a
        clc
        adc #&y
        stz &cam+CAM_TARGETY
        sta &cam+CAM_TARGETY+2
        MEND

;-----------------------------------------------------------
; _CameraSetTargetMem - Set target from memory
;
; INPUT:
;   &cam = camera structure
;   X = target X
;   Y = target Y
;-----------------------------------------------------------
        MACRO
&lab    _CameraSetTargetMem &cam
&lab    ; Center camera on target
        txa
        sec
        sbc &cam+CAM_VIEWW
        lsr a
        stx @cstm_t
        clc
        adc @cstm_t
        stz &cam+CAM_TARGETX
        sta &cam+CAM_TARGETX+2
        tya
        sec
        sbc &cam+CAM_VIEWH
        lsr a
        sty @cstm_t
        clc
        adc @cstm_t
        stz &cam+CAM_TARGETY
        sta &cam+CAM_TARGETY+2
        bra @cstm_done
@cstm_t ds 2
@cstm_done
        MEND

;-----------------------------------------------------------
; _CameraUpdate - Update camera (call once per frame)
;
; INPUT:
;   &cam = camera structure
;-----------------------------------------------------------
        MACRO
&lab    _CameraUpdate &cam
&lab    ; Check if active
        lda &cam+CAM_FLAGS
        and #CAMF_ACTIVE
        beq @cu_done
        ; Update based on mode
        lda &cam+CAM_MODE
        cmp #CAMMODE_SNAP
        beq @cu_snap
        cmp #CAMMODE_FOLLOW
        beq @cu_follow
        cmp #CAMMODE_LERP
        beq @cu_lerp
        bra @cu_shake           ; FIXED mode, just do shake
@cu_snap
        ; Instant snap to target
        lda &cam+CAM_TARGETX
        sta &cam+CAM_X
        lda &cam+CAM_TARGETX+2
        sta &cam+CAM_X+2
        lda &cam+CAM_TARGETY
        sta &cam+CAM_Y
        lda &cam+CAM_TARGETY+2
        sta &cam+CAM_Y+2
        bra @cu_bounds
@cu_follow
        ; Smooth follow with deadzone
        ; Check X deadzone
        lda &cam+CAM_TARGETX+2
        sec
        sbc &cam+CAM_X+2
        bpl @cu_fxpos
        eor #$FFFF
        inc a
@cu_fxpos
        cmp &cam+CAM_DEADZONEX
        bcc @cu_fy              ; Within deadzone
        ; Move X toward target
        lda &cam+CAM_TARGETX+2
        cmp &cam+CAM_X+2
        bcc @cu_fxleft
        ; Move right
        inc &cam+CAM_X+2
        bra @cu_fy
@cu_fxleft
        dec &cam+CAM_X+2
@cu_fy  ; Check Y deadzone
        lda &cam+CAM_TARGETY+2
        sec
        sbc &cam+CAM_Y+2
        bpl @cu_fypos
        eor #$FFFF
        inc a
@cu_fypos
        cmp &cam+CAM_DEADZONEY
        bcc @cu_bounds          ; Within deadzone
        ; Move Y toward target
        lda &cam+CAM_TARGETY+2
        cmp &cam+CAM_Y+2
        bcc @cu_fyup
        inc &cam+CAM_Y+2
        bra @cu_bounds
@cu_fyup
        dec &cam+CAM_Y+2
        bra @cu_bounds
@cu_lerp
        ; Linear interpolation
        ; X = X + (target - X) * speed / 256
        lda &cam+CAM_TARGETX+2
        sec
        sbc &cam+CAM_X+2
        sta @cu_dx
        ; Multiply by speed
        ldx &cam+CAM_SPEED
        lda #0
        sta @cu_acc
@cu_lxm cpx #0
        beq @cu_lxd
        lda @cu_acc
        clc
        adc @cu_dx
        sta @cu_acc
        dex
        bra @cu_lxm
@cu_lxd ; Divide by 256 (use high byte)
        lda @cu_acc+1
        clc
        adc &cam+CAM_X+2
        sta &cam+CAM_X+2
        ; Same for Y
        lda &cam+CAM_TARGETY+2
        sec
        sbc &cam+CAM_Y+2
        sta @cu_dy
        ldx &cam+CAM_SPEED
        lda #0
        sta @cu_acc
@cu_lym cpx #0
        beq @cu_lyd
        lda @cu_acc
        clc
        adc @cu_dy
        sta @cu_acc
        dex
        bra @cu_lym
@cu_lyd lda @cu_acc+1
        clc
        adc &cam+CAM_Y+2
        sta &cam+CAM_Y+2
@cu_bounds
        ; Apply world bounds
        lda &cam+CAM_FLAGS
        and #CAMF_BOUNDED
        beq @cu_shake
        ; Clamp X
        lda &cam+CAM_X+2
        bpl @cu_bxpos
        stz &cam+CAM_X+2        ; Min 0
        bra @cu_by
@cu_bxpos
        lda &cam+CAM_WORLDW
        beq @cu_by              ; No bound
        sec
        sbc &cam+CAM_VIEWW
        cmp &cam+CAM_X+2
        bcs @cu_by
        sta &cam+CAM_X+2        ; Clamp to max
@cu_by  ; Clamp Y
        lda &cam+CAM_Y+2
        bpl @cu_bypos
        stz &cam+CAM_Y+2
        bra @cu_shake
@cu_bypos
        lda &cam+CAM_WORLDH
        beq @cu_shake
        sec
        sbc &cam+CAM_VIEWH
        cmp &cam+CAM_Y+2
        bcs @cu_shake
        sta &cam+CAM_Y+2
@cu_shake
        ; Update screen shake
        lda &cam+CAM_FLAGS
        and #CAMF_SHAKING
        beq @cu_noshake
        lda &cam+CAM_SHAKEDUR
        beq @cu_stopshake
        dec a
        sta &cam+CAM_SHAKEDUR
        ; Generate random shake offset
        _Rand16XOR
        and #$FF
        sec
        sbc #128
        ; Scale by intensity
        sta @cu_t
        lda &cam+CAM_SHAKEINT
        lsr a
        lsr a
        lsr a
        lsr a                   ; /16
        sta @cu_t2
        lda @cu_t
        ldx @cu_t2
        beq @cu_shx0
@cu_shxm
        asl a
        dex
        bne @cu_shxm
@cu_shx0
        lsr a
        lsr a
        lsr a
        lsr a
        sta &cam+CAM_SHAKEX
        ; Same for Y
        _Rand16XOR
        and #$FF
        sec
        sbc #128
        sta @cu_t
        lda @cu_t
        ldx @cu_t2
        beq @cu_shy0
@cu_shym
        asl a
        dex
        bne @cu_shym
@cu_shy0
        lsr a
        lsr a
        lsr a
        lsr a
        sta &cam+CAM_SHAKEY
        bra @cu_done
@cu_stopshake
        lda &cam+CAM_FLAGS
        and #$FFFF-CAMF_SHAKING
        sta &cam+CAM_FLAGS
@cu_noshake
        stz &cam+CAM_SHAKEX
        stz &cam+CAM_SHAKEY
@cu_done
        bra @cu_exit
@cu_dx  ds 2
@cu_dy  ds 2
@cu_acc ds 4
@cu_t   ds 2
@cu_t2  ds 2
@cu_exit
        MEND

;-----------------------------------------------------------
; _CameraShake - Start screen shake
;
; INPUT:
;   &cam = camera structure
;   &intensity = shake intensity (1-16)
;   &duration = duration in frames
;-----------------------------------------------------------
        MACRO
&lab    _CameraShake &cam,&intensity,&duration
&lab    lda #&intensity
        sta &cam+CAM_SHAKEINT
        lda #&duration
        sta &cam+CAM_SHAKEDUR
        lda &cam+CAM_FLAGS
        ora #CAMF_SHAKING
        sta &cam+CAM_FLAGS
        MEND

;-----------------------------------------------------------
; _CameraGetX - Get camera X position (for rendering)
;
; INPUT:
;   &cam = camera structure
;
; OUTPUT:
;   A = X position (integer, with shake)
;-----------------------------------------------------------
        MACRO
&lab    _CameraGetX &cam
&lab    lda &cam+CAM_X+2
        clc
        adc &cam+CAM_SHAKEX
        MEND

;-----------------------------------------------------------
; _CameraGetY - Get camera Y position (for rendering)
;
; INPUT:
;   &cam = camera structure
;
; OUTPUT:
;   A = Y position (integer, with shake)
;-----------------------------------------------------------
        MACRO
&lab    _CameraGetY &cam
&lab    lda &cam+CAM_Y+2
        clc
        adc &cam+CAM_SHAKEY
        MEND

;-----------------------------------------------------------
; _CameraWorldToScreen - Convert world coords to screen
;
; INPUT:
;   &cam = camera structure
;   X = world X
;   Y = world Y
;
; OUTPUT:
;   X = screen X
;   Y = screen Y
;-----------------------------------------------------------
        MACRO
&lab    _CameraWorldToScreen &cam
&lab    txa
        sec
        sbc &cam+CAM_X+2
        sec
        sbc &cam+CAM_SHAKEX
        tax
        tya
        sec
        sbc &cam+CAM_Y+2
        sec
        sbc &cam+CAM_SHAKEY
        tay
        MEND

;-----------------------------------------------------------
; _CameraIsVisible - Check if point is visible
;
; INPUT:
;   &cam = camera structure
;   X = world X
;   Y = world Y
;
; OUTPUT:
;   Z = clear if visible
;-----------------------------------------------------------
        MACRO
&lab    _CameraIsVisible &cam
&lab    ; Convert to screen coords
        txa
        sec
        sbc &cam+CAM_X+2
        bmi @civ_no
        cmp &cam+CAM_VIEWW
        bcs @civ_no
        tya
        sec
        sbc &cam+CAM_Y+2
        bmi @civ_no
        cmp &cam+CAM_VIEWH
        bcs @civ_no
        lda #1                  ; Visible
        bra @civ_done
@civ_no lda #0                  ; Not visible
@civ_done
        MEND


