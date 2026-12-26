;-----------------------------------------------------------
; tween.macros.asm - Animation and Tweening Macros
; Part of the Rosetta Standard Library
;
; Provides interpolation functions for smooth animations:
; - Linear, ease-in, ease-out, ease-in-out curves
; - Tween values over time
; - Animation sequences
;-----------------------------------------------------------

;-----------------------------------------------------------
; TWEEN STRUCTURE
;
;   +0: Start value (16-bit)
;   +2: End value (16-bit)
;   +4: Current value (16-bit)
;   +6: Duration (frames)
;   +8: Current frame
;  +10: Easing type
;  +12: Flags (bit 0=active, bit 1=loop, bit 2=pingpong)
;  +14: Direction (for pingpong: 0=forward, 1=reverse)
;-----------------------------------------------------------

TW_START        equ 0
TW_END          equ 2
TW_CURRENT      equ 4
TW_DURATION     equ 6
TW_FRAME        equ 8
TW_EASING       equ 10
TW_FLAGS        equ 12
TW_DIRECTION    equ 14
TW_SIZE         equ 16

TWF_ACTIVE      equ $0001
TWF_LOOP        equ $0002
TWF_PINGPONG    equ $0004
TWF_COMPLETE    equ $0008

; Easing types
EASE_LINEAR     equ 0
EASE_IN_QUAD    equ 1
EASE_OUT_QUAD   equ 2
EASE_INOUT_QUAD equ 3
EASE_IN_CUBIC   equ 4
EASE_OUT_CUBIC  equ 5
EASE_STEP       equ 6           ; Immediate jump at end

;-----------------------------------------------------------
; _TweenInit - Initialize a tween (inactive)
;
; INPUT:
;   &tween = tween structure
;-----------------------------------------------------------
        MACRO
&lab    _TweenInit &tween
&lab    stz &tween+TW_START
        stz &tween+TW_END
        stz &tween+TW_CURRENT
        stz &tween+TW_DURATION
        stz &tween+TW_FRAME
        stz &tween+TW_EASING
        stz &tween+TW_FLAGS
        stz &tween+TW_DIRECTION
        MEND

;-----------------------------------------------------------
; _TweenStart - Start a tween animation
;
; INPUT:
;   &tween = tween structure
;   &start = starting value
;   &end = ending value
;   &duration = duration in frames
;   &easing = easing type (EASE_*)
;-----------------------------------------------------------
        MACRO
&lab    _TweenStart &tween,&start,&end,&duration,&easing
&lab    lda #&start
        sta &tween+TW_START
        sta &tween+TW_CURRENT
        lda #&end
        sta &tween+TW_END
        lda #&duration
        sta &tween+TW_DURATION
        stz &tween+TW_FRAME
        lda #&easing
        sta &tween+TW_EASING
        lda #TWF_ACTIVE
        sta &tween+TW_FLAGS
        stz &tween+TW_DIRECTION
        MEND

;-----------------------------------------------------------
; _TweenStartLoop - Start a looping tween
;
; INPUT:
;   &tween = tween structure
;   &start = starting value
;   &end = ending value
;   &duration = duration in frames
;   &easing = easing type
;-----------------------------------------------------------
        MACRO
&lab    _TweenStartLoop &tween,&start,&end,&duration,&easing
&lab    _TweenStart &tween,&start,&end,&duration,&easing
        lda &tween+TW_FLAGS
        ora #TWF_LOOP
        sta &tween+TW_FLAGS
        MEND

;-----------------------------------------------------------
; _TweenStartPingPong - Start a ping-pong tween
;
; INPUT:
;   &tween = tween structure
;   &start = starting value
;   &end = ending value
;   &duration = duration in frames (one direction)
;   &easing = easing type
;-----------------------------------------------------------
        MACRO
&lab    _TweenStartPingPong &tween,&start,&end,&duration,&easing
&lab    _TweenStart &tween,&start,&end,&duration,&easing
        lda &tween+TW_FLAGS
        ora #TWF_LOOP+TWF_PINGPONG
        sta &tween+TW_FLAGS
        MEND

;-----------------------------------------------------------
; _TweenStop - Stop a tween
;
; INPUT:
;   &tween = tween structure
;-----------------------------------------------------------
        MACRO
&lab    _TweenStop &tween
&lab    lda &tween+TW_FLAGS
        and #$FFFF-TWF_ACTIVE
        sta &tween+TW_FLAGS
        MEND

;-----------------------------------------------------------
; _TweenUpdate - Update tween (call once per frame)
;
; INPUT:
;   &tween = tween structure
;
; OUTPUT:
;   A = current value
;   C = set if just completed
;-----------------------------------------------------------
        MACRO
&lab    _TweenUpdate &tween
&lab    ; Check if active
        lda &tween+TW_FLAGS
        and #TWF_ACTIVE
        beq @twu_notactive
        ; Clear complete flag
        lda &tween+TW_FLAGS
        and #$FFFF-TWF_COMPLETE
        sta &tween+TW_FLAGS
        ; Advance frame
        inc &tween+TW_FRAME
        lda &tween+TW_FRAME
        cmp &tween+TW_DURATION
        bcc @twu_interp
        ; Reached end
        lda &tween+TW_FLAGS
        and #TWF_LOOP
        beq @twu_done
        ; Looping - check pingpong
        lda &tween+TW_FLAGS
        and #TWF_PINGPONG
        beq @twu_restart
        ; Pingpong - reverse direction
        lda &tween+TW_DIRECTION
        eor #1
        sta &tween+TW_DIRECTION
        stz &tween+TW_FRAME
        bra @twu_interp
@twu_restart
        stz &tween+TW_FRAME
        bra @twu_interp
@twu_done
        ; Set to end value
        lda &tween+TW_DIRECTION
        bne @twu_revend
        lda &tween+TW_END
        bra @twu_setend
@twu_revend
        lda &tween+TW_START
@twu_setend
        sta &tween+TW_CURRENT
        ; Mark complete and deactivate
        lda &tween+TW_FLAGS
        and #$FFFF-TWF_ACTIVE
        ora #TWF_COMPLETE
        sta &tween+TW_FLAGS
        lda &tween+TW_CURRENT
        sec                     ; Completed
        bra @twu_exit
@twu_interp
        ; Calculate interpolation
        ; t = frame / duration (0-255 scaled)
        lda &tween+TW_FRAME
        xba                     ; *256
        and #$FF00
        sta @twu_t
        lda &tween+TW_DURATION
        beq @twu_notactive      ; Avoid div by zero
        ; Divide
        ldx #0
@twu_div
        lda @twu_t
        cmp &tween+TW_DURATION
        bcc @twu_divdn
        sec
        sbc &tween+TW_DURATION
        sta @twu_t
        inx
        bra @twu_div
@twu_divdn
        ; X = t (0-255)
        stx @twu_t
        ; Apply easing
        lda &tween+TW_EASING
        cmp #EASE_IN_QUAD
        beq @twu_inq
        cmp #EASE_OUT_QUAD
        beq @twu_outq
        cmp #EASE_INOUT_QUAD
        beq @twu_inoutq
        cmp #EASE_STEP
        beq @twu_step
        bra @twu_linear         ; Default to linear
@twu_inq
        ; t^2 / 256
        lda @twu_t
        sta @twu_t2
        ldx #0
        stx @twu_acc
@twu_inqlp
        lda @twu_t2
        beq @twu_inqdn
        dec @twu_t2
        lda @twu_acc
        clc
        adc @twu_t
        sta @twu_acc
        bra @twu_inqlp
@twu_inqdn
        lda @twu_acc
        lsr a                   ; /256 (shift 8)
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        sta @twu_t
        bra @twu_linear
@twu_outq
        ; 1 - (1-t)^2
        lda #255
        sec
        sbc @twu_t
        sta @twu_t2
        ldx #0
        stx @twu_acc
@twu_outqlp
        lda @twu_t2
        beq @twu_outqdn
        dec @twu_t2
        lda @twu_acc
        clc
        adc @twu_t2
        inc @twu_t2
        dec @twu_t2
        bra @twu_outqlp
@twu_outqdn
        lda @twu_acc
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        lsr a
        eor #$FF
        inc a
        and #$FF
        sta @twu_t
        bra @twu_linear
@twu_inoutq
        ; Simplified in-out
        lda @twu_t
        cmp #128
        bcs @twu_ioq2
        ; First half: 2*t^2
        asl a                   ; *2
        sta @twu_t
        bra @twu_inq
@twu_ioq2
        ; Second half: 1-2*(1-t)^2
        lda #255
        sec
        sbc @twu_t
        asl a
        sta @twu_t
        bra @twu_outq
@twu_step
        ; Jump at end
        lda @twu_t
        cmp #255
        bcc @twu_stepz
        lda #255
        sta @twu_t
        bra @twu_linear
@twu_stepz
        stz @twu_t
@twu_linear
        ; Interpolate: start + (end-start) * t / 256
        ; Handle direction for pingpong
        lda &tween+TW_DIRECTION
        bne @twu_rev
        lda &tween+TW_END
        sec
        sbc &tween+TW_START
        bra @twu_dodelta
@twu_rev
        lda &tween+TW_START
        sec
        sbc &tween+TW_END
@twu_dodelta
        ; A = delta, multiply by t (8-bit)
        sta @twu_delta
        ; Signed multiply delta * t
        ldx @twu_t
        lda #0
        sta @twu_acc
@twu_mul
        cpx #0
        beq @twu_muldn
        lda @twu_acc
        clc
        adc @twu_delta
        sta @twu_acc
        dex
        bra @twu_mul
@twu_muldn
        ; Divide by 256
        lda @twu_acc+1          ; High byte
        ; Add to start (or end if reversed)
        lda &tween+TW_DIRECTION
        bne @twu_revbase
        lda &tween+TW_START
        bra @twu_addbase
@twu_revbase
        lda &tween+TW_END
@twu_addbase
        clc
        adc @twu_acc+1
        sta &tween+TW_CURRENT
        clc                     ; Not completed
        bra @twu_exit
@twu_notactive
        lda &tween+TW_CURRENT
        clc
@twu_exit
        bra @twu_exitf
@twu_t  ds 2
@twu_t2 ds 2
@twu_acc ds 4
@twu_delta ds 2
@twu_exitf
        MEND

;-----------------------------------------------------------
; _TweenGetValue - Get current tween value
;
; INPUT:
;   &tween = tween structure
;
; OUTPUT:
;   A = current value
;-----------------------------------------------------------
        MACRO
&lab    _TweenGetValue &tween
&lab    lda &tween+TW_CURRENT
        MEND

;-----------------------------------------------------------
; _TweenIsActive - Check if tween is running
;
; INPUT:
;   &tween = tween structure
;
; OUTPUT:
;   Z = clear if active
;-----------------------------------------------------------
        MACRO
&lab    _TweenIsActive &tween
&lab    lda &tween+TW_FLAGS
        and #TWF_ACTIVE
        MEND

;-----------------------------------------------------------
; _TweenIsComplete - Check if tween just completed
;
; INPUT:
;   &tween = tween structure
;
; OUTPUT:
;   Z = clear if just completed
;-----------------------------------------------------------
        MACRO
&lab    _TweenIsComplete &tween
&lab    lda &tween+TW_FLAGS
        and #TWF_COMPLETE
        MEND

;-----------------------------------------------------------
; INTERPOLATION HELPERS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _Lerp - Linear interpolation
;
; INPUT:
;   &a = start value
;   &b = end value
;   A = t (0-255)
;
; OUTPUT:
;   A = interpolated value
;-----------------------------------------------------------
        MACRO
&lab    _Lerp &a,&b
&lab    sta @lrp_t
        ; result = a + (b-a) * t / 256
        lda #&b
        sec
        sbc #&a
        sta @lrp_delta
        ; Multiply
        ldx @lrp_t
        lda #0
        sta @lrp_acc
@lrp_mul
        cpx #0
        beq @lrp_dn
        clc
        adc @lrp_delta
        sta @lrp_acc
        dex
        bra @lrp_mul
@lrp_dn ; Result in high byte
        lda @lrp_acc+1
        clc
        adc #&a
        bra @lrp_exit
@lrp_t  ds 2
@lrp_delta ds 2
@lrp_acc ds 4
@lrp_exit
        MEND

;-----------------------------------------------------------
; _LerpMem - Linear interpolation from memory
;
; INPUT:
;   X = start value
;   Y = end value
;   A = t (0-255)
;
; OUTPUT:
;   A = interpolated value
;-----------------------------------------------------------
        MACRO
&lab    _LerpMem
&lab    sta @lm_t
        stx @lm_a
        sty @lm_b
        tya
        sec
        sbc @lm_a
        sta @lm_delta
        ldx @lm_t
        lda #0
        sta @lm_acc
@lm_mul cpx #0
        beq @lm_dn
        clc
        adc @lm_delta
        sta @lm_acc
        dex
        bra @lm_mul
@lm_dn  lda @lm_acc+1
        clc
        adc @lm_a
        bra @lm_exit
@lm_t   ds 2
@lm_a   ds 2
@lm_b   ds 2
@lm_delta ds 2
@lm_acc ds 4
@lm_exit
        MEND


