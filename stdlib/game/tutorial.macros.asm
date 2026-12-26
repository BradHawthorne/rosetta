;-----------------------------------------------------------
; tutorial.macros.asm - Tutorial and Hint System
; Part of the Rosetta Standard Library
;
; Provides in-game guidance:
; - Context-sensitive hints
; - Tutorial sequences
; - Button prompts
; - Progressive unlocking
;-----------------------------------------------------------

;-----------------------------------------------------------
; HINT STRUCTURE
;
;   +0: Hint ID (word)
;   +2: Trigger condition (word)
;   +4: Trigger value (word)
;   +6: Text ID/pointer (word)
;   +8: Duration (word, frames, 0=until dismissed)
;  +10: Priority (word, higher = more important)
;  +12: Flags (word)
;-----------------------------------------------------------

HINT_ID         equ 0
HINT_COND       equ 2
HINT_CONDVAL    equ 4
HINT_TEXT       equ 6
HINT_DURATION   equ 8
HINT_PRIORITY   equ 10
HINT_FLAGS      equ 12
HINT_SIZE       equ 14

; Hint trigger conditions
HINTCOND_NONE   equ 0           ; Always available
HINTCOND_AREA   equ 1           ; Player in area
HINTCOND_ITEM   equ 2           ; Near item type
HINTCOND_ENEMY  equ 3           ; Near enemy type
HINTCOND_LOWHP  equ 4           ; HP below threshold
HINTCOND_STUCK  equ 5           ; No progress for time
HINTCOND_FIRST  equ 6           ; First time encountering
HINTCOND_DEATH  equ 7           ; After death

; Hint flags
HINTF_ENABLED   equ $0001       ; Hint can appear
HINTF_SHOWN     equ $0002       ; Has been shown
HINTF_ONESHOT   equ $0004       ; Show only once
HINTF_ACTIVE    equ $0008       ; Currently showing
HINTF_PERSIST   equ $0010       ; Don't auto-dismiss

;-----------------------------------------------------------
; TUTORIAL STEP STRUCTURE
;
;   +0: Step ID (word)
;   +2: Required input (word)
;   +4: Text ID (word)
;   +6: Highlight X (word)
;   +8: Highlight Y (word)
;  +10: Highlight W (word)
;  +12: Highlight H (word)
;  +14: Next step (word, $FFFF=end)
;  +16: Flags (word)
;-----------------------------------------------------------

TSTEP_ID        equ 0
TSTEP_INPUT     equ 2
TSTEP_TEXT      equ 4
TSTEP_HLX       equ 6
TSTEP_HLY       equ 8
TSTEP_HLW       equ 10
TSTEP_HLH       equ 12
TSTEP_NEXT      equ 14
TSTEP_FLAGS     equ 16
TSTEP_SIZE      equ 18

; Tutorial step flags
TSTEPF_WAIT     equ $0001       ; Wait for input
TSTEPF_PAUSE    equ $0002       ; Pause game during step
TSTEPF_ARROW    equ $0004       ; Show arrow to highlight
TSTEPF_DONE     equ $0008       ; Step completed

;-----------------------------------------------------------
; TUTORIAL MANAGER STRUCTURE
;
;   +0: Hint array pointer (long)
;   +4: Hint count (word)
;   +6: Current hint index (word, $FFFF=none)
;   +8: Current hint timer (word)
;  +10: Tutorial step array (long)
;  +14: Tutorial step count (word)
;  +16: Current step index (word, $FFFF=not in tutorial)
;  +18: Show callback (long)
;  +22: Dismiss callback (long)
;-----------------------------------------------------------

TUTMGR_HINTS    equ 0
TUTMGR_HINTCNT  equ 4
TUTMGR_CURHINT  equ 6
TUTMGR_TIMER    equ 8
TUTMGR_STEPS    equ 10
TUTMGR_STEPCNT  equ 14
TUTMGR_CURSTEP  equ 16
TUTMGR_SHOWCB   equ 18
TUTMGR_DISMISSCB equ 22
TUTMGR_SIZE     equ 26

;-----------------------------------------------------------
; _HintDefine - Define a hint
;
; INPUT:
;   &hint = hint structure
;   &id = hint ID
;   &cond = trigger condition
;   &text = text ID
;   &duration = display duration (0=manual dismiss)
;-----------------------------------------------------------
        MACRO
&lab    _HintDefine &hint,&id,&cond,&text,&duration
&lab    lda #&id
        sta &hint+HINT_ID
        lda #&cond
        sta &hint+HINT_COND
        stz &hint+HINT_CONDVAL
        lda #&text
        sta &hint+HINT_TEXT
        lda #&duration
        sta &hint+HINT_DURATION
        lda #5                  ; Default priority
        sta &hint+HINT_PRIORITY
        lda #HINTF_ENABLED
        sta &hint+HINT_FLAGS
        MEND

;-----------------------------------------------------------
; _TutorialStepDefine - Define a tutorial step
;
; INPUT:
;   &step = step structure
;   &id = step ID
;   &input = required input to advance
;   &text = text ID
;   &next = next step ID ($FFFF for end)
;-----------------------------------------------------------
        MACRO
&lab    _TutorialStepDefine &step,&id,&input,&text,&next
&lab    lda #&id
        sta &step+TSTEP_ID
        lda #&input
        sta &step+TSTEP_INPUT
        lda #&text
        sta &step+TSTEP_TEXT
        stz &step+TSTEP_HLX
        stz &step+TSTEP_HLY
        stz &step+TSTEP_HLW
        stz &step+TSTEP_HLH
        lda #&next
        sta &step+TSTEP_NEXT
        lda #TSTEPF_WAIT
        sta &step+TSTEP_FLAGS
        MEND

;-----------------------------------------------------------
; _TutorialMgrInit - Initialize tutorial manager
;
; INPUT:
;   &mgr = manager structure
;   &hints = hint array
;   &hintcnt = hint count
;   &steps = tutorial step array
;   &stepcnt = step count
;-----------------------------------------------------------
        MACRO
&lab    _TutorialMgrInit &mgr,&hints,&hintcnt,&steps,&stepcnt
&lab    lda #<&hints
        sta &mgr+TUTMGR_HINTS
        lda #>&hints
        sta &mgr+TUTMGR_HINTS+2
        lda #&hintcnt
        sta &mgr+TUTMGR_HINTCNT
        lda #$FFFF
        sta &mgr+TUTMGR_CURHINT
        stz &mgr+TUTMGR_TIMER
        lda #<&steps
        sta &mgr+TUTMGR_STEPS
        lda #>&steps
        sta &mgr+TUTMGR_STEPS+2
        lda #&stepcnt
        sta &mgr+TUTMGR_STEPCNT
        lda #$FFFF
        sta &mgr+TUTMGR_CURSTEP
        stz &mgr+TUTMGR_SHOWCB
        stz &mgr+TUTMGR_SHOWCB+2
        stz &mgr+TUTMGR_DISMISSCB
        stz &mgr+TUTMGR_DISMISSCB+2
        MEND

;-----------------------------------------------------------
; _HintShow - Show a specific hint
;
; INPUT:
;   &mgr = manager structure
;   A = hint index
;-----------------------------------------------------------
        MACRO
&lab    _HintShow &mgr
&lab    sta @hs_idx
        ; Calculate offset
        asl a                   ; *2
        sta @hs_t
        asl a                   ; *4
        asl a                   ; *8
        clc
        adc @hs_t               ; *10
        adc @hs_t               ; *12
        adc @hs_t               ; *14 = HINT_SIZE
        tay
        sty @hs_off
        ; Check if enabled
        tya
        clc
        adc #HINT_FLAGS
        tay
        lda [&mgr+TUTMGR_HINTS],y
        and #HINTF_ENABLED
        beq @hs_done
        ; Check oneshot and already shown
        lda [&mgr+TUTMGR_HINTS],y
        sta @hs_fl
        and #HINTF_ONESHOT+HINTF_SHOWN
        cmp #HINTF_ONESHOT+HINTF_SHOWN
        beq @hs_done
        ; Mark as active and shown
        lda @hs_fl
        ora #HINTF_ACTIVE+HINTF_SHOWN
        sta [&mgr+TUTMGR_HINTS],y
        ; Set current
        lda @hs_idx
        sta &mgr+TUTMGR_CURHINT
        ; Set timer
        ldy @hs_off
        tya
        clc
        adc #HINT_DURATION
        tay
        lda [&mgr+TUTMGR_HINTS],y
        sta &mgr+TUTMGR_TIMER
        ; Call show callback
        lda &mgr+TUTMGR_SHOWCB+2
        ora &mgr+TUTMGR_SHOWCB
        beq @hs_done
        lda @hs_idx
        jsr @hs_call
        bra @hs_done
@hs_call
        jml [&mgr+TUTMGR_SHOWCB]
@hs_done
        bra @hs_exit
@hs_idx ds 2
@hs_off ds 2
@hs_t   ds 2
@hs_fl  ds 2
@hs_exit
        MEND

;-----------------------------------------------------------
; _HintDismiss - Dismiss current hint
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _HintDismiss &mgr
&lab    lda &mgr+TUTMGR_CURHINT
        cmp #$FFFF
        beq @hd_done
        ; Calculate offset
        asl a
        sta @hd_t
        asl a
        asl a
        clc
        adc @hd_t
        adc @hd_t
        adc @hd_t
        clc
        adc #HINT_FLAGS
        tay
        ; Clear active flag
        lda [&mgr+TUTMGR_HINTS],y
        and #$FFFF-HINTF_ACTIVE
        sta [&mgr+TUTMGR_HINTS],y
        ; Call dismiss callback
        lda &mgr+TUTMGR_DISMISSCB+2
        ora &mgr+TUTMGR_DISMISSCB
        beq @hd_nocb
        lda &mgr+TUTMGR_CURHINT
        jsr @hd_call
        bra @hd_nocb
@hd_call
        jml [&mgr+TUTMGR_DISMISSCB]
@hd_nocb
        lda #$FFFF
        sta &mgr+TUTMGR_CURHINT
@hd_done
        bra @hd_exit
@hd_t   ds 2
@hd_exit
        MEND

;-----------------------------------------------------------
; _HintUpdate - Update hint timer
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _HintUpdate &mgr
&lab    lda &mgr+TUTMGR_CURHINT
        cmp #$FFFF
        beq @hu_done
        ; Check timer
        lda &mgr+TUTMGR_TIMER
        beq @hu_done            ; 0 = manual dismiss
        dec a
        sta &mgr+TUTMGR_TIMER
        bne @hu_done
        ; Timer expired - dismiss
        _HintDismiss &mgr
@hu_done
        MEND

;-----------------------------------------------------------
; _TutorialStart - Start tutorial sequence
;
; INPUT:
;   &mgr = manager structure
;   A = starting step index
;-----------------------------------------------------------
        MACRO
&lab    _TutorialStart &mgr
&lab    sta &mgr+TUTMGR_CURSTEP
        MEND

;-----------------------------------------------------------
; _TutorialAdvance - Advance to next tutorial step
;
; INPUT:
;   &mgr = manager structure
;   A = input received
;
; OUTPUT:
;   A = 1 if advanced, 0 if waiting
;-----------------------------------------------------------
        MACRO
&lab    _TutorialAdvance &mgr
&lab    sta @ta_input
        lda &mgr+TUTMGR_CURSTEP
        cmp #$FFFF
        beq @ta_no
        ; Calculate offset
        asl a                   ; *2
        sta @ta_t
        asl a                   ; *4
        asl a                   ; *8
        asl a                   ; *16
        clc
        adc @ta_t               ; *18 = TSTEP_SIZE
        tay
        sty @ta_off
        ; Check required input
        tya
        clc
        adc #TSTEP_INPUT
        tay
        lda [&mgr+TUTMGR_STEPS],y
        beq @ta_advance         ; 0 = any input
        cmp @ta_input
        bne @ta_no
@ta_advance
        ; Get next step
        ldy @ta_off
        tya
        clc
        adc #TSTEP_NEXT
        tay
        lda [&mgr+TUTMGR_STEPS],y
        sta &mgr+TUTMGR_CURSTEP
        lda #1
        bra @ta_done
@ta_no  lda #0
@ta_done
        bra @ta_exit
@ta_input ds 2
@ta_off ds 2
@ta_t   ds 2
@ta_exit
        MEND

;-----------------------------------------------------------
; _TutorialIsActive - Check if tutorial is active
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   Z = clear if tutorial active
;-----------------------------------------------------------
        MACRO
&lab    _TutorialIsActive &mgr
&lab    lda &mgr+TUTMGR_CURSTEP
        cmp #$FFFF
        MEND

;-----------------------------------------------------------
; _TutorialGetCurrentText - Get current step's text ID
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = text ID ($FFFF if no active step)
;-----------------------------------------------------------
        MACRO
&lab    _TutorialGetCurrentText &mgr
&lab    lda &mgr+TUTMGR_CURSTEP
        cmp #$FFFF
        beq @tgct_none
        asl a
        sta @tgct_t
        asl a
        asl a
        asl a
        clc
        adc @tgct_t
        clc
        adc #TSTEP_TEXT
        tay
        lda [&mgr+TUTMGR_STEPS],y
        bra @tgct_done
@tgct_none
        lda #$FFFF
@tgct_done
        bra @tgct_exit
@tgct_t ds 2
@tgct_exit
        MEND

;-----------------------------------------------------------
; _TutorialEnd - End tutorial
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _TutorialEnd &mgr
&lab    lda #$FFFF
        sta &mgr+TUTMGR_CURSTEP
        MEND

;-----------------------------------------------------------
; _HintGetCurrentText - Get current hint's text ID
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = text ID ($FFFF if no hint showing)
;-----------------------------------------------------------
        MACRO
&lab    _HintGetCurrentText &mgr
&lab    lda &mgr+TUTMGR_CURHINT
        cmp #$FFFF
        beq @hgct_none
        asl a
        sta @hgct_t
        asl a
        asl a
        clc
        adc @hgct_t
        adc @hgct_t
        adc @hgct_t
        clc
        adc #HINT_TEXT
        tay
        lda [&mgr+TUTMGR_HINTS],y
        bra @hgct_done
@hgct_none
        lda #$FFFF
@hgct_done
        bra @hgct_exit
@hgct_t ds 2
@hgct_exit
        MEND


