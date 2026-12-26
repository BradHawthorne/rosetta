;-----------------------------------------------------------
; timer.macros.asm - Game Timer and Scheduler Macros
; Part of the Rosetta Standard Library
;
; Provides timing utilities for games: frame timers,
; delayed actions, repeating events, and cooldowns.
;-----------------------------------------------------------

;-----------------------------------------------------------
; TIMER STRUCTURE
;
;   +0: Current value (frames)
;   +2: Target value (frames)
;   +4: Callback pointer (long, optional)
;   +8: Flags (bit 0=active, bit 1=repeat, bit 2=paused)
;  +10: Repeat interval (for repeating timers)
;  +12: User data (word)
;-----------------------------------------------------------

TMR_CURRENT     equ 0
TMR_TARGET      equ 2
TMR_CALLBACK    equ 4
TMR_FLAGS       equ 8
TMR_INTERVAL    equ 10
TMR_USERDATA    equ 12
TMR_SIZE        equ 14

TMRF_ACTIVE     equ $0001
TMRF_REPEAT     equ $0002
TMRF_PAUSED     equ $0004
TMRF_FIRED      equ $0008       ; Set when timer fires

;-----------------------------------------------------------
; _TimerInit - Initialize a timer (inactive)
;
; INPUT:
;   &timer = timer structure
;-----------------------------------------------------------
        MACRO
&lab    _TimerInit &timer
&lab    stz &timer+TMR_CURRENT
        stz &timer+TMR_TARGET
        stz &timer+TMR_CALLBACK
        stz &timer+TMR_CALLBACK+2
        stz &timer+TMR_FLAGS
        stz &timer+TMR_INTERVAL
        stz &timer+TMR_USERDATA
        MEND

;-----------------------------------------------------------
; _TimerStart - Start a one-shot timer
;
; INPUT:
;   &timer = timer structure
;   &frames = frames until timer fires
;-----------------------------------------------------------
        MACRO
&lab    _TimerStart &timer,&frames
&lab    stz &timer+TMR_CURRENT
        lda #&frames
        sta &timer+TMR_TARGET
        lda #TMRF_ACTIVE
        sta &timer+TMR_FLAGS
        MEND

;-----------------------------------------------------------
; _TimerStartRepeat - Start a repeating timer
;
; INPUT:
;   &timer = timer structure
;   &interval = frames between fires
;-----------------------------------------------------------
        MACRO
&lab    _TimerStartRepeat &timer,&interval
&lab    stz &timer+TMR_CURRENT
        lda #&interval
        sta &timer+TMR_TARGET
        sta &timer+TMR_INTERVAL
        lda #TMRF_ACTIVE+TMRF_REPEAT
        sta &timer+TMR_FLAGS
        MEND

;-----------------------------------------------------------
; _TimerStop - Stop a timer
;
; INPUT:
;   &timer = timer structure
;-----------------------------------------------------------
        MACRO
&lab    _TimerStop &timer
&lab    stz &timer+TMR_FLAGS
        MEND

;-----------------------------------------------------------
; _TimerPause - Pause a timer
;
; INPUT:
;   &timer = timer structure
;-----------------------------------------------------------
        MACRO
&lab    _TimerPause &timer
&lab    lda &timer+TMR_FLAGS
        ora #TMRF_PAUSED
        sta &timer+TMR_FLAGS
        MEND

;-----------------------------------------------------------
; _TimerResume - Resume a paused timer
;
; INPUT:
;   &timer = timer structure
;-----------------------------------------------------------
        MACRO
&lab    _TimerResume &timer
&lab    lda &timer+TMR_FLAGS
        and #$FFFF-TMRF_PAUSED
        sta &timer+TMR_FLAGS
        MEND

;-----------------------------------------------------------
; _TimerUpdate - Update a timer (call once per frame)
;
; INPUT:
;   &timer = timer structure
;
; OUTPUT:
;   C = set if timer just fired
;-----------------------------------------------------------
        MACRO
&lab    _TimerUpdate &timer
&lab    ; Clear fired flag
        lda &timer+TMR_FLAGS
        and #$FFFF-TMRF_FIRED
        sta &timer+TMR_FLAGS
        ; Check if active and not paused
        and #TMRF_ACTIVE
        beq @tu_nf
        lda &timer+TMR_FLAGS
        and #TMRF_PAUSED
        bne @tu_nf
        ; Increment counter
        inc &timer+TMR_CURRENT
        lda &timer+TMR_CURRENT
        cmp &timer+TMR_TARGET
        bcc @tu_nf
        ; Timer fired!
        lda &timer+TMR_FLAGS
        ora #TMRF_FIRED
        sta &timer+TMR_FLAGS
        ; Check if repeating
        and #TMRF_REPEAT
        beq @tu_stop
        ; Reset for repeat
        stz &timer+TMR_CURRENT
        bra @tu_fire
@tu_stop
        ; One-shot, deactivate
        lda &timer+TMR_FLAGS
        and #$FFFF-TMRF_ACTIVE
        sta &timer+TMR_FLAGS
@tu_fire
        ; Call callback if present
        lda &timer+TMR_CALLBACK
        ora &timer+TMR_CALLBACK+2
        beq @tu_nocb
        lda &timer+TMR_CALLBACK
        sta @tu_cbptr
        lda &timer+TMR_CALLBACK+2
        sta @tu_cbptr+2
        lda #<&timer
        jsr @tu_docb
        bra @tu_nocb
@tu_docb
        jml [@tu_cbptr]
@tu_cbptr ds 4
@tu_nocb
        sec                     ; Return fired
        bra @tu_done
@tu_nf  clc                     ; Didn't fire
@tu_done
        MEND

;-----------------------------------------------------------
; _TimerFired - Check if timer fired this frame
;
; INPUT:
;   &timer = timer structure
;
; OUTPUT:
;   Z = clear if fired
;-----------------------------------------------------------
        MACRO
&lab    _TimerFired &timer
&lab    lda &timer+TMR_FLAGS
        and #TMRF_FIRED
        MEND

;-----------------------------------------------------------
; _TimerIsActive - Check if timer is running
;
; INPUT:
;   &timer = timer structure
;
; OUTPUT:
;   Z = clear if active
;-----------------------------------------------------------
        MACRO
&lab    _TimerIsActive &timer
&lab    lda &timer+TMR_FLAGS
        and #TMRF_ACTIVE
        MEND

;-----------------------------------------------------------
; _TimerGetRemaining - Get frames remaining
;
; INPUT:
;   &timer = timer structure
;
; OUTPUT:
;   A = frames remaining (0 if inactive)
;-----------------------------------------------------------
        MACRO
&lab    _TimerGetRemaining &timer
&lab    lda &timer+TMR_FLAGS
        and #TMRF_ACTIVE
        beq @tgr_zero
        lda &timer+TMR_TARGET
        sec
        sbc &timer+TMR_CURRENT
        bra @tgr_done
@tgr_zero
        lda #0
@tgr_done
        MEND

;-----------------------------------------------------------
; _TimerGetProgress - Get progress as 0-255
;
; INPUT:
;   &timer = timer structure
;
; OUTPUT:
;   A = progress (0=start, 255=complete)
;-----------------------------------------------------------
        MACRO
&lab    _TimerGetProgress &timer
&lab    lda &timer+TMR_FLAGS
        and #TMRF_ACTIVE
        beq @tgp_full
        ; progress = (current * 256) / target
        lda &timer+TMR_CURRENT
        xba                     ; *256
        and #$FF00
        sta @tgp_num
        lda &timer+TMR_TARGET
        beq @tgp_full           ; Avoid div by zero
        sta @tgp_div
        lda @tgp_num
        ; Simple division
        ldx #0
@tgp_lp sec
        sbc @tgp_div
        bcc @tgp_dn
        inx
        bra @tgp_lp
@tgp_dn txa
        and #$FF
        bra @tgp_done
@tgp_full
        lda #255
@tgp_done
        bra @tgp_exit
@tgp_num ds 2
@tgp_div ds 2
@tgp_exit
        MEND

;-----------------------------------------------------------
; COOLDOWN HELPER
;-----------------------------------------------------------

;-----------------------------------------------------------
; _CooldownStart - Start a cooldown period
;
; INPUT:
;   &cd = cooldown variable (word)
;   &frames = cooldown duration
;-----------------------------------------------------------
        MACRO
&lab    _CooldownStart &cd,&frames
&lab    lda #&frames
        sta &cd
        MEND

;-----------------------------------------------------------
; _CooldownUpdate - Update cooldown (call per frame)
;
; INPUT:
;   &cd = cooldown variable
;
; Decrements if > 0.
;-----------------------------------------------------------
        MACRO
&lab    _CooldownUpdate &cd
&lab    lda &cd
        beq @cdu_done
        dec a
        sta &cd
@cdu_done
        MEND

;-----------------------------------------------------------
; _CooldownReady - Check if cooldown is ready
;
; INPUT:
;   &cd = cooldown variable
;
; OUTPUT:
;   Z = set if ready (cooldown = 0)
;-----------------------------------------------------------
        MACRO
&lab    _CooldownReady &cd
&lab    lda &cd
        MEND

;-----------------------------------------------------------
; FRAME COUNTER
;-----------------------------------------------------------

;-----------------------------------------------------------
; _FrameCounterInit - Initialize frame counter
;
; INPUT:
;   &fc = frame counter variable (long)
;-----------------------------------------------------------
        MACRO
&lab    _FrameCounterInit &fc
&lab    stz &fc
        stz &fc+2
        MEND

;-----------------------------------------------------------
; _FrameCounterUpdate - Increment frame counter
;
; INPUT:
;   &fc = frame counter variable (long)
;-----------------------------------------------------------
        MACRO
&lab    _FrameCounterUpdate &fc
&lab    inc &fc
        bne @fcu_done
        inc &fc+2
@fcu_done
        MEND

;-----------------------------------------------------------
; _FrameCounterGet - Get frame counter value
;
; INPUT:
;   &fc = frame counter variable
;
; OUTPUT:
;   X:A = 32-bit frame count
;-----------------------------------------------------------
        MACRO
&lab    _FrameCounterGet &fc
&lab    lda &fc
        ldx &fc+2
        MEND

;-----------------------------------------------------------
; _EveryNFrames - Check if on Nth frame
;
; INPUT:
;   &fc = frame counter
;   &n = frame interval
;
; OUTPUT:
;   Z = set if this is an Nth frame
;-----------------------------------------------------------
        MACRO
&lab    _EveryNFrames &fc,&n
&lab    lda &fc
        ; Modulo by repeatedly subtracting
        sta @enf_val
@enf_mod
        lda @enf_val
        cmp #&n
        bcc @enf_done
        sec
        sbc #&n
        sta @enf_val
        bra @enf_mod
@enf_done
        lda @enf_val            ; Z set if 0
        bra @enf_exit
@enf_val ds 2
@enf_exit
        MEND


