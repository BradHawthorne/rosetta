;-----------------------------------------------------------
; cooldown.macros.asm - Cooldown and Debounce Utilities
; Part of the Rosetta Standard Library
;
; Provides timing utilities:
; - Named cooldown timers
; - Debounce for input
; - Rate limiting
; - Interval timers
;-----------------------------------------------------------

;-----------------------------------------------------------
; COOLDOWN ENTRY STRUCTURE
;
;   +0: ID (word)
;   +2: Duration (word, frames)
;   +4: Remaining (word, frames)
;   +6: Flags (word)
;-----------------------------------------------------------

COOL_ID         equ 0
COOL_DURATION   equ 2
COOL_REMAIN     equ 4
COOL_FLAGS      equ 6
COOL_SIZE       equ 8

; Cooldown flags
COOLF_ACTIVE    equ $0001       ; Timer is active
COOLF_RUNNING   equ $0002       ; Currently counting down
COOLF_DONE      equ $0004       ; Just finished this frame
COOLF_AUTO      equ $0008       ; Auto-restart when done

;-----------------------------------------------------------
; COOLDOWN MANAGER STRUCTURE
;
;   +0: Timers pointer (long)
;   +4: Max timers (word)
;   +6: Active count (word)
;   +8: Flags (word)
;-----------------------------------------------------------

COOLMGR_TIMERS  equ 0
COOLMGR_MAX     equ 4
COOLMGR_COUNT   equ 6
COOLMGR_FLAGS   equ 8
COOLMGR_SIZE    equ 10

;-----------------------------------------------------------
; _CooldownMgrInit - Initialize cooldown manager
;
; INPUT:
;   &mgr = manager structure
;   &timers = timer array
;   &max = max timers
;-----------------------------------------------------------
        MACRO
&lab    _CooldownMgrInit &mgr,&timers,&max
&lab    lda #<&timers
        sta &mgr+COOLMGR_TIMERS
        lda #>&timers
        sta &mgr+COOLMGR_TIMERS+2
        lda #&max
        sta &mgr+COOLMGR_MAX
        stz &mgr+COOLMGR_COUNT
        lda #1
        sta &mgr+COOLMGR_FLAGS
        ; Clear timers
        lda #&max
        sta @cmi_cnt
        ldy #0
@cmi_loop
        lda #0
        sta [&mgr+COOLMGR_TIMERS],y
        iny
        iny
        sta [&mgr+COOLMGR_TIMERS],y
        iny
        iny
        sta [&mgr+COOLMGR_TIMERS],y
        iny
        iny
        sta [&mgr+COOLMGR_TIMERS],y
        iny
        iny
        dec @cmi_cnt
        bne @cmi_loop
        bra @cmi_exit
@cmi_cnt ds 2
@cmi_exit
        MEND

;-----------------------------------------------------------
; _CooldownStart - Start a cooldown timer
;
; INPUT:
;   &mgr = manager structure
;   A = timer ID
;   X = duration (frames)
;
; OUTPUT:
;   A = timer index ($FFFF if failed)
;-----------------------------------------------------------
        MACRO
&lab    _CooldownStart &mgr
&lab    sta @cs_id
        stx @cs_dur
        ; Find existing or empty slot
        lda &mgr+COOLMGR_MAX
        sta @cs_cnt
        ldy #0
        ldx #0
        lda #$FFFF
        sta @cs_empty
@cs_find
        sty @cs_off
        stx @cs_idx
        ; Check if this ID exists
        lda [&mgr+COOLMGR_TIMERS],y
        cmp @cs_id
        bne @cs_chkempty
        ; Found existing, check active
        tya
        clc
        adc #COOL_FLAGS
        tay
        lda [&mgr+COOLMGR_TIMERS],y
        and #COOLF_ACTIVE
        beq @cs_chkempty
        ; Reuse this slot
        lda @cs_idx
        sta @cs_empty
        bra @cs_setup
@cs_chkempty
        ; Check if empty
        lda @cs_empty
        cmp #$FFFF
        bne @cs_next
        ldy @cs_off
        tya
        clc
        adc #COOL_FLAGS
        tay
        lda [&mgr+COOLMGR_TIMERS],y
        and #COOLF_ACTIVE
        bne @cs_next
        lda @cs_idx
        sta @cs_empty
@cs_next
        ldy @cs_off
        tya
        clc
        adc #COOL_SIZE
        tay
        ldx @cs_idx
        inx
        dec @cs_cnt
        bne @cs_find
@cs_setup
        ; Use empty slot
        lda @cs_empty
        cmp #$FFFF
        beq @cs_done
        ; Calculate offset
        asl a
        asl a
        asl a
        tay
        ; Set ID
        lda @cs_id
        sta [&mgr+COOLMGR_TIMERS],y
        ; Set duration
        iny
        iny
        lda @cs_dur
        sta [&mgr+COOLMGR_TIMERS],y
        ; Set remaining
        iny
        iny
        sta [&mgr+COOLMGR_TIMERS],y
        ; Set flags
        iny
        iny
        lda #COOLF_ACTIVE+COOLF_RUNNING
        sta [&mgr+COOLMGR_TIMERS],y
        ; Increment count if new
        inc &mgr+COOLMGR_COUNT
        lda @cs_empty
@cs_done
        bra @cs_exit
@cs_id  ds 2
@cs_dur ds 2
@cs_cnt ds 2
@cs_off ds 2
@cs_idx ds 2
@cs_empty ds 2
@cs_exit
        MEND

;-----------------------------------------------------------
; _CooldownCheck - Check if cooldown is ready
;
; INPUT:
;   &mgr = manager structure
;   A = timer ID
;
; OUTPUT:
;   C = set if ready (not on cooldown)
;-----------------------------------------------------------
        MACRO
&lab    _CooldownCheck &mgr
&lab    sta @cc_id
        ; Find timer
        lda &mgr+COOLMGR_MAX
        sta @cc_cnt
        ldy #0
@cc_find
        sty @cc_off
        lda [&mgr+COOLMGR_TIMERS],y
        cmp @cc_id
        bne @cc_next
        ; Found, check flags
        tya
        clc
        adc #COOL_FLAGS
        tay
        lda [&mgr+COOLMGR_TIMERS],y
        and #COOLF_RUNNING
        bne @cc_notready
        ; Ready
        sec
        bra @cc_done
@cc_next
        ldy @cc_off
        tya
        clc
        adc #COOL_SIZE
        tay
        dec @cc_cnt
        bne @cc_find
        ; Not found = ready
        sec
        bra @cc_done
@cc_notready
        clc
@cc_done
        bra @cc_exit
@cc_id  ds 2
@cc_cnt ds 2
@cc_off ds 2
@cc_exit
        MEND

;-----------------------------------------------------------
; _CooldownUpdate - Update all cooldowns
;
; INPUT:
;   &mgr = manager structure
;
; Call once per frame.
;-----------------------------------------------------------
        MACRO
&lab    _CooldownUpdate &mgr
&lab    lda &mgr+COOLMGR_COUNT
        beq @cu_done
        lda &mgr+COOLMGR_MAX
        sta @cu_cnt
        ldy #0
@cu_loop
        sty @cu_off
        ; Check active and running
        tya
        clc
        adc #COOL_FLAGS
        tay
        lda [&mgr+COOLMGR_TIMERS],y
        and #COOLF_ACTIVE+COOLF_RUNNING
        cmp #COOLF_ACTIVE+COOLF_RUNNING
        bne @cu_cleardone
        ; Clear done flag
        lda [&mgr+COOLMGR_TIMERS],y
        and #$FFFF-COOLF_DONE
        sta [&mgr+COOLMGR_TIMERS],y
        ; Decrement remaining
        ldy @cu_off
        tya
        clc
        adc #COOL_REMAIN
        tay
        lda [&mgr+COOLMGR_TIMERS],y
        dec a
        sta [&mgr+COOLMGR_TIMERS],y
        bne @cu_next
        ; Timer finished
        ldy @cu_off
        tya
        clc
        adc #COOL_FLAGS
        tay
        lda [&mgr+COOLMGR_TIMERS],y
        ora #COOLF_DONE
        and #$FFFF-COOLF_RUNNING
        sta [&mgr+COOLMGR_TIMERS],y
        ; Check auto-restart
        and #COOLF_AUTO
        beq @cu_next
        ; Restart
        ldy @cu_off
        iny
        iny
        lda [&mgr+COOLMGR_TIMERS],y   ; Duration
        iny
        iny
        sta [&mgr+COOLMGR_TIMERS],y   ; Remaining
        ldy @cu_off
        tya
        clc
        adc #COOL_FLAGS
        tay
        lda [&mgr+COOLMGR_TIMERS],y
        ora #COOLF_RUNNING
        sta [&mgr+COOLMGR_TIMERS],y
        bra @cu_next
@cu_cleardone
        ; Clear done flag for non-running
        lda [&mgr+COOLMGR_TIMERS],y
        and #$FFFF-COOLF_DONE
        sta [&mgr+COOLMGR_TIMERS],y
@cu_next
        ldy @cu_off
        tya
        clc
        adc #COOL_SIZE
        tay
        dec @cu_cnt
        bne @cu_loop
@cu_done
        bra @cu_exit
@cu_cnt ds 2
@cu_off ds 2
@cu_exit
        MEND

;-----------------------------------------------------------
; _CooldownCancel - Cancel a cooldown
;
; INPUT:
;   &mgr = manager structure
;   A = timer ID
;-----------------------------------------------------------
        MACRO
&lab    _CooldownCancel &mgr
&lab    sta @ccan_id
        lda &mgr+COOLMGR_MAX
        sta @ccan_cnt
        ldy #0
@ccan_find
        sty @ccan_off
        lda [&mgr+COOLMGR_TIMERS],y
        cmp @ccan_id
        bne @ccan_next
        ; Found, deactivate
        tya
        clc
        adc #COOL_FLAGS
        tay
        lda #0
        sta [&mgr+COOLMGR_TIMERS],y
        dec &mgr+COOLMGR_COUNT
        bra @ccan_done
@ccan_next
        ldy @ccan_off
        tya
        clc
        adc #COOL_SIZE
        tay
        dec @ccan_cnt
        bne @ccan_find
@ccan_done
        bra @ccan_exit
@ccan_id ds 2
@ccan_cnt ds 2
@ccan_off ds 2
@ccan_exit
        MEND

;-----------------------------------------------------------
; _CooldownGetRemaining - Get remaining time
;
; INPUT:
;   &mgr = manager structure
;   A = timer ID
;
; OUTPUT:
;   A = frames remaining (0 if ready/not found)
;-----------------------------------------------------------
        MACRO
&lab    _CooldownGetRemaining &mgr
&lab    sta @cgr_id
        lda &mgr+COOLMGR_MAX
        sta @cgr_cnt
        ldy #0
@cgr_find
        sty @cgr_off
        lda [&mgr+COOLMGR_TIMERS],y
        cmp @cgr_id
        bne @cgr_next
        ; Found, get remaining
        tya
        clc
        adc #COOL_FLAGS
        tay
        lda [&mgr+COOLMGR_TIMERS],y
        and #COOLF_RUNNING
        beq @cgr_zero
        ldy @cgr_off
        tya
        clc
        adc #COOL_REMAIN
        tay
        lda [&mgr+COOLMGR_TIMERS],y
        bra @cgr_done
@cgr_next
        ldy @cgr_off
        tya
        clc
        adc #COOL_SIZE
        tay
        dec @cgr_cnt
        bne @cgr_find
@cgr_zero
        lda #0
@cgr_done
        bra @cgr_exit
@cgr_id ds 2
@cgr_cnt ds 2
@cgr_off ds 2
@cgr_exit
        MEND

;-----------------------------------------------------------
; _CooldownSetAuto - Set auto-restart flag
;
; INPUT:
;   &mgr = manager structure
;   A = timer ID
;   X = 1=auto, 0=manual
;-----------------------------------------------------------
        MACRO
&lab    _CooldownSetAuto &mgr
&lab    sta @csa_id
        stx @csa_auto
        lda &mgr+COOLMGR_MAX
        sta @csa_cnt
        ldy #0
@csa_find
        sty @csa_off
        lda [&mgr+COOLMGR_TIMERS],y
        cmp @csa_id
        bne @csa_next
        ; Found, set flag
        tya
        clc
        adc #COOL_FLAGS
        tay
        lda @csa_auto
        beq @csa_clear
        lda [&mgr+COOLMGR_TIMERS],y
        ora #COOLF_AUTO
        bra @csa_store
@csa_clear
        lda [&mgr+COOLMGR_TIMERS],y
        and #$FFFF-COOLF_AUTO
@csa_store
        sta [&mgr+COOLMGR_TIMERS],y
        bra @csa_done
@csa_next
        ldy @csa_off
        tya
        clc
        adc #COOL_SIZE
        tay
        dec @csa_cnt
        bne @csa_find
@csa_done
        bra @csa_exit
@csa_id ds 2
@csa_auto ds 2
@csa_cnt ds 2
@csa_off ds 2
@csa_exit
        MEND

;-----------------------------------------------------------
; _CooldownJustDone - Check if timer just finished
;
; INPUT:
;   &mgr = manager structure
;   A = timer ID
;
; OUTPUT:
;   Z = clear if just finished this frame
;-----------------------------------------------------------
        MACRO
&lab    _CooldownJustDone &mgr
&lab    sta @cjd_id
        lda &mgr+COOLMGR_MAX
        sta @cjd_cnt
        ldy #0
@cjd_find
        sty @cjd_off
        lda [&mgr+COOLMGR_TIMERS],y
        cmp @cjd_id
        bne @cjd_next
        ; Found, check done flag
        tya
        clc
        adc #COOL_FLAGS
        tay
        lda [&mgr+COOLMGR_TIMERS],y
        and #COOLF_DONE
        bra @cjd_done
@cjd_next
        ldy @cjd_off
        tya
        clc
        adc #COOL_SIZE
        tay
        dec @cjd_cnt
        bne @cjd_find
        lda #0
@cjd_done
        bra @cjd_exit
@cjd_id ds 2
@cjd_cnt ds 2
@cjd_off ds 2
@cjd_exit
        MEND




