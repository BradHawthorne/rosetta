;-----------------------------------------------------------
; hint.macros.asm - Contextual Hint System
; Part of the Rosetta Standard Library
;
; Provides hint management:
; - Context-triggered hints
; - Cooldown system
; - Progressive hints
; - Dismiss tracking
;-----------------------------------------------------------

;-----------------------------------------------------------
; HINT DEFINITION STRUCTURE
;
;   +0: ID (word)
;   +2: Text ID (word, string table)
;   +4: Context (word)
;   +6: Priority (word, higher = more important)
;   +8: Cooldown (word, frames between shows)
;  +10: Times shown (word)
;  +12: Max shows (word, 0=unlimited)
;  +14: Flags (word)
;-----------------------------------------------------------

HINT_ID         equ 0
HINT_TEXT       equ 2
HINT_CONTEXT    equ 4
HINT_PRIO       equ 6
HINT_COOLDOWN   equ 8
HINT_SHOWN      equ 10
HINT_MAXSHOW    equ 12
HINT_FLAGS      equ 14
HINT_SIZE       equ 16

; Hint contexts
HCTX_IDLE       equ 0           ; Player standing still
HCTX_COMBAT     equ 1           ; In combat
HCTX_LOWHP      equ 2           ; Low health
HCTX_NEWAREA    equ 3           ; Entered new area
HCTX_STUCK      equ 4           ; Haven't progressed
HCTX_FIRSTTIME  equ 5           ; First time action
HCTX_TUTORIAL   equ 6           ; Tutorial mode
HCTX_CUSTOM     equ 7           ; Custom trigger

; Hint flags
HINTF_ACTIVE    equ $0001
HINTF_DISMISSED equ $0002       ; Permanently dismissed
HINTF_ONCOOL    equ $0004       ; On cooldown
HINTF_SHOWN     equ $0008       ; Currently shown
HINTF_MODAL     equ $0010       ; Requires dismiss

;-----------------------------------------------------------
; HINT MANAGER STRUCTURE
;
;   +0: Hints pointer (long)
;   +4: Hint count (word)
;   +6: Current hint (word, index)
;   +8: Current context (word)
;  +10: Show timer (word, frames until auto-hide)
;  +12: Cooldown timers pointer (long)
;  +16: Display callback (long)
;  +20: Flags (word)
;-----------------------------------------------------------

HINTMGR_HINTS   equ 0
HINTMGR_COUNT   equ 4
HINTMGR_CURRENT equ 6
HINTMGR_CONTEXT equ 8
HINTMGR_TIMER   equ 10
HINTMGR_COOLS   equ 12
HINTMGR_DISPCB  equ 16
HINTMGR_FLAGS   equ 20
HINTMGR_SIZE    equ 22

; Manager flags
HINTMGRF_ENABLED equ $0001
HINTMGRF_SHOWING equ $0002

;-----------------------------------------------------------
; _HintMgrInit - Initialize hint manager
;
; INPUT:
;   &mgr = manager structure
;   &hints = hint array
;   &count = number of hints
;   &cooldowns = cooldown timer array (words)
;-----------------------------------------------------------
        MACRO
&lab    _HintMgrInit &mgr,&hints,&count,&cooldowns
&lab    lda #<&hints
        sta &mgr+HINTMGR_HINTS
        lda #>&hints
        sta &mgr+HINTMGR_HINTS+2
        lda #&count
        sta &mgr+HINTMGR_COUNT
        lda #$FFFF
        sta &mgr+HINTMGR_CURRENT
        stz &mgr+HINTMGR_CONTEXT
        stz &mgr+HINTMGR_TIMER
        lda #<&cooldowns
        sta &mgr+HINTMGR_COOLS
        lda #>&cooldowns
        sta &mgr+HINTMGR_COOLS+2
        stz &mgr+HINTMGR_DISPCB
        stz &mgr+HINTMGR_DISPCB+2
        lda #HINTMGRF_ENABLED
        sta &mgr+HINTMGR_FLAGS
        ; Clear cooldowns
        lda #&count
        sta @hmi_cnt
        ldy #0
@hmi_loop
        lda #0
        sta [&mgr+HINTMGR_COOLS],y
        iny
        iny
        dec @hmi_cnt
        bne @hmi_loop
        ; Initialize hints
        lda #&count
        sta @hmi_cnt
        ldy #HINT_FLAGS
@hmi_hloop
        lda #HINTF_ACTIVE
        sta [&mgr+HINTMGR_HINTS],y
        tya
        clc
        adc #HINT_SIZE
        tay
        dec @hmi_cnt
        bne @hmi_hloop
        bra @hmi_exit
@hmi_cnt ds 2
@hmi_exit
        MEND

;-----------------------------------------------------------
; _HintSetContext - Set current context
;
; INPUT:
;   &mgr = manager structure
;   A = context (HCTX_xxx)
;-----------------------------------------------------------
        MACRO
&lab    _HintSetContext &mgr
&lab    sta &mgr+HINTMGR_CONTEXT
        MEND

;-----------------------------------------------------------
; _HintTrigger - Try to trigger a hint for context
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = hint ID triggered ($FFFF if none)
;-----------------------------------------------------------
        MACRO
&lab    _HintTrigger &mgr
&lab    ; Check if enabled and not showing
        lda &mgr+HINTMGR_FLAGS
        and #HINTMGRF_ENABLED
        beq @ht_none
        lda &mgr+HINTMGR_FLAGS
        and #HINTMGRF_SHOWING
        bne @ht_none
        ; Find best hint for context
        lda #$FFFF
        sta @ht_best
        stz @ht_bestpri
        lda &mgr+HINTMGR_COUNT
        sta @ht_cnt
        ldy #0
        ldx #0
@ht_loop
        sty @ht_off
        stx @ht_idx
        ; Check active
        tya
        clc
        adc #HINT_FLAGS
        tay
        lda [&mgr+HINTMGR_HINTS],y
        and #HINTF_ACTIVE
        beq @ht_next
        ; Check not dismissed
        lda [&mgr+HINTMGR_HINTS],y
        and #HINTF_DISMISSED
        bne @ht_next
        ; Check context
        ldy @ht_off
        tya
        clc
        adc #HINT_CONTEXT
        tay
        lda [&mgr+HINTMGR_HINTS],y
        cmp &mgr+HINTMGR_CONTEXT
        bne @ht_next
        ; Check cooldown
        lda @ht_idx
        asl a
        tay
        lda [&mgr+HINTMGR_COOLS],y
        bne @ht_next
        ; Check max shows
        ldy @ht_off
        tya
        clc
        adc #HINT_MAXSHOW
        tay
        lda [&mgr+HINTMGR_HINTS],y
        beq @ht_chkpri          ; 0 = unlimited
        sta @ht_max
        dey
        dey
        lda [&mgr+HINTMGR_HINTS],y       ; Shown count
        cmp @ht_max
        bcs @ht_next
@ht_chkpri
        ; Check priority
        ldy @ht_off
        tya
        clc
        adc #HINT_PRIO
        tay
        lda [&mgr+HINTMGR_HINTS],y
        cmp @ht_bestpri
        bcc @ht_next
        sta @ht_bestpri
        lda @ht_idx
        sta @ht_best
@ht_next
        ldy @ht_off
        tya
        clc
        adc #HINT_SIZE
        tay
        ldx @ht_idx
        inx
        dec @ht_cnt
        bne @ht_loop
        ; Show best hint if found
        lda @ht_best
        cmp #$FFFF
        beq @ht_none
        ; Show it
        _HintShow &mgr
        bra @ht_done
@ht_none
        lda #$FFFF
@ht_done
        bra @ht_exit
@ht_cnt ds 2
@ht_off ds 2
@ht_idx ds 2
@ht_best ds 2
@ht_bestpri ds 2
@ht_max ds 2
@ht_exit
        MEND

;-----------------------------------------------------------
; _HintShow - Show a specific hint
;
; INPUT:
;   &mgr = manager structure
;   A = hint index
;
; OUTPUT:
;   A = hint ID
;-----------------------------------------------------------
        MACRO
&lab    _HintShow &mgr
&lab    sta @hs_idx
        sta &mgr+HINTMGR_CURRENT
        ; Get hint offset
        asl a
        asl a
        asl a
        asl a
        sta @hs_off
        ; Increment shown count
        clc
        adc #HINT_SHOWN
        tay
        lda [&mgr+HINTMGR_HINTS],y
        inc a
        sta [&mgr+HINTMGR_HINTS],y
        ; Set cooldown
        ldy @hs_off
        tya
        clc
        adc #HINT_COOLDOWN
        tay
        lda [&mgr+HINTMGR_HINTS],y
        sta @hs_cool
        lda @hs_idx
        asl a
        tay
        lda @hs_cool
        sta [&mgr+HINTMGR_COOLS],y
        ; Set showing flag
        lda &mgr+HINTMGR_FLAGS
        ora #HINTMGRF_SHOWING
        sta &mgr+HINTMGR_FLAGS
        ; Set timer (3 seconds)
        lda #180
        sta &mgr+HINTMGR_TIMER
        ; Get ID and call callback
        ldy @hs_off
        lda [&mgr+HINTMGR_HINTS],y
        sta @hs_id
        iny
        iny
        lda [&mgr+HINTMGR_HINTS],y       ; Text ID
        sta @hs_text
        ; Call callback
        lda &mgr+HINTMGR_DISPCB+2
        ora &mgr+HINTMGR_DISPCB
        beq @hs_ret
        ldx @hs_text
        lda @hs_id
        jsr @hs_cb
@hs_ret lda @hs_id
        bra @hs_done
@hs_cb  jml [&mgr+HINTMGR_DISPCB]
@hs_done
        bra @hs_exit
@hs_idx ds 2
@hs_off ds 2
@hs_id  ds 2
@hs_text ds 2
@hs_cool ds 2
@hs_exit
        MEND

;-----------------------------------------------------------
; _HintDismiss - Dismiss current hint
;
; INPUT:
;   &mgr = manager structure
;   A = permanent (1=never show again)
;-----------------------------------------------------------
        MACRO
&lab    _HintDismiss &mgr
&lab    sta @hd_perm
        lda &mgr+HINTMGR_CURRENT
        cmp #$FFFF
        beq @hd_done
        ; Clear showing
        lda &mgr+HINTMGR_FLAGS
        and #$FFFF-HINTMGRF_SHOWING
        sta &mgr+HINTMGR_FLAGS
        stz &mgr+HINTMGR_TIMER
        ; Permanently dismiss?
        lda @hd_perm
        beq @hd_clear
        lda &mgr+HINTMGR_CURRENT
        asl a
        asl a
        asl a
        asl a
        clc
        adc #HINT_FLAGS
        tay
        lda [&mgr+HINTMGR_HINTS],y
        ora #HINTF_DISMISSED
        sta [&mgr+HINTMGR_HINTS],y
@hd_clear
        lda #$FFFF
        sta &mgr+HINTMGR_CURRENT
@hd_done
        bra @hd_exit
@hd_perm ds 2
@hd_exit
        MEND

;-----------------------------------------------------------
; _HintUpdate - Update hint system
;
; INPUT:
;   &mgr = manager structure
;
; Call once per frame.
;-----------------------------------------------------------
        MACRO
&lab    _HintUpdate &mgr
&lab    ; Update cooldowns
        lda &mgr+HINTMGR_COUNT
        sta @hu_cnt
        ldy #0
@hu_cloop
        lda [&mgr+HINTMGR_COOLS],y
        beq @hu_cnext
        dec a
        sta [&mgr+HINTMGR_COOLS],y
@hu_cnext
        iny
        iny
        dec @hu_cnt
        bne @hu_cloop
        ; Update show timer
        lda &mgr+HINTMGR_FLAGS
        and #HINTMGRF_SHOWING
        beq @hu_done
        lda &mgr+HINTMGR_TIMER
        beq @hu_done
        dec a
        sta &mgr+HINTMGR_TIMER
        bne @hu_done
        ; Auto-dismiss
        lda #0
        _HintDismiss &mgr
@hu_done
        bra @hu_exit
@hu_cnt ds 2
@hu_exit
        MEND

;-----------------------------------------------------------
; _HintSetCallback - Set display callback
;
; INPUT:
;   &mgr = manager structure
;   &callback = callback (A=hint ID, X=text ID)
;-----------------------------------------------------------
        MACRO
&lab    _HintSetCallback &mgr,&callback
&lab    lda #<&callback
        sta &mgr+HINTMGR_DISPCB
        lda #>&callback
        sta &mgr+HINTMGR_DISPCB+2
        MEND

;-----------------------------------------------------------
; _HintEnable - Enable/disable hints
;
; INPUT:
;   &mgr = manager structure
;   A = 1=enable, 0=disable
;-----------------------------------------------------------
        MACRO
&lab    _HintEnable &mgr
&lab    cmp #0
        beq @he_dis
        lda &mgr+HINTMGR_FLAGS
        ora #HINTMGRF_ENABLED
        bra @he_store
@he_dis lda &mgr+HINTMGR_FLAGS
        and #$FFFF-HINTMGRF_ENABLED
@he_store
        sta &mgr+HINTMGR_FLAGS
        MEND

;-----------------------------------------------------------
; _HintIsShowing - Check if hint is showing
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   Z = clear if showing
;-----------------------------------------------------------
        MACRO
&lab    _HintIsShowing &mgr
&lab    lda &mgr+HINTMGR_FLAGS
        and #HINTMGRF_SHOWING
        MEND



