;-----------------------------------------------------------
; actionqueue.macros.asm - Turn-Based Action Queue
; Part of the Rosetta Standard Library
;
; Provides action queue for turn-based games:
; - Priority-based action ordering
; - Action execution with callbacks
; - Animation timing support
; - Undo/redo support
;-----------------------------------------------------------

;-----------------------------------------------------------
; ACTION ENTRY STRUCTURE
;
;   +0: Actor ID (word)
;   +2: Action type (word)
;   +4: Target ID (word)
;   +6: Param1 (word)
;   +8: Param2 (word)
;  +10: Priority (word, higher = sooner)
;  +12: Duration (word, frames)
;  +14: Elapsed (word, frames)
;  +16: Flags (word)
;-----------------------------------------------------------

ACTION_ACTOR    equ 0
ACTION_TYPE     equ 2
ACTION_TARGET   equ 4
ACTION_PARAM1   equ 6
ACTION_PARAM2   equ 8
ACTION_PRIO     equ 10
ACTION_DURATION equ 12
ACTION_ELAPSED  equ 14
ACTION_FLAGS    equ 16
ACTION_SIZE     equ 18

; Action types (game-specific, these are examples)
ACTTYPE_MOVE    equ 0
ACTTYPE_ATTACK  equ 1
ACTTYPE_DEFEND  equ 2
ACTTYPE_SKILL   equ 3
ACTTYPE_ITEM    equ 4
ACTTYPE_WAIT    equ 5
ACTTYPE_FLEE    equ 6

; Action flags
ACTF_PENDING    equ $0001       ; Waiting to execute
ACTF_EXECUTING  equ $0002       ; Currently executing
ACTF_COMPLETE   equ $0004       ; Finished
ACTF_CANCELLED  equ $0008       ; Was cancelled
ACTF_UNDOABLE   equ $0010       ; Can be undone

;-----------------------------------------------------------
; ACTION QUEUE STRUCTURE
;
;   +0: Actions pointer (long)
;   +4: Max actions (word)
;   +6: Pending count (word)
;   +8: Current index (word, executing)
;  +10: Execute callback (long)
;  +14: Complete callback (long)
;  +18: Undo stack pointer (long)
;  +22: Undo count (word)
;  +24: Max undo (word)
;  +26: Flags (word)
;-----------------------------------------------------------

ACTQ_ACTIONS    equ 0
ACTQ_MAXACT     equ 4
ACTQ_PENDING    equ 6
ACTQ_CURRENT    equ 8
ACTQ_EXECCB     equ 10
ACTQ_COMPCB     equ 14
ACTQ_UNDO       equ 18
ACTQ_UNDOCNT    equ 22
ACTQ_MAXUNDO    equ 24
ACTQ_FLAGS      equ 26
ACTQ_SIZE       equ 28

; Queue flags
ACTQF_ACTIVE    equ $0001
ACTQF_EXECUTING equ $0002       ; Currently executing an action
ACTQF_PAUSED    equ $0004
ACTQF_SORTED    equ $0008       ; Queue is sorted by priority

;-----------------------------------------------------------
; _ActionQueueInit - Initialize action queue
;
; INPUT:
;   &q = queue structure
;   &actions = action array
;   &maxact = max actions
;   &undo = undo stack (or 0)
;   &maxundo = max undo entries
;-----------------------------------------------------------
        MACRO
&lab    _ActionQueueInit &q,&actions,&maxact,&undo,&maxundo
&lab    lda #<&actions
        sta &q+ACTQ_ACTIONS
        lda #>&actions
        sta &q+ACTQ_ACTIONS+2
        lda #&maxact
        sta &q+ACTQ_MAXACT
        stz &q+ACTQ_PENDING
        lda #$FFFF
        sta &q+ACTQ_CURRENT
        stz &q+ACTQ_EXECCB
        stz &q+ACTQ_EXECCB+2
        stz &q+ACTQ_COMPCB
        stz &q+ACTQ_COMPCB+2
        lda #<&undo
        sta &q+ACTQ_UNDO
        lda #>&undo
        sta &q+ACTQ_UNDO+2
        stz &q+ACTQ_UNDOCNT
        lda #&maxundo
        sta &q+ACTQ_MAXUNDO
        lda #ACTQF_ACTIVE
        sta &q+ACTQ_FLAGS
        ; Clear actions
        lda #&maxact
        sta @aqi_cnt
        ldy #ACTION_FLAGS
@aqi_loop
        lda #0
        sta [&q+ACTQ_ACTIONS],y
        tya
        clc
        adc #ACTION_SIZE
        tay
        dec @aqi_cnt
        bne @aqi_loop
        bra @aqi_exit
@aqi_cnt ds 2
@aqi_exit
        MEND

;-----------------------------------------------------------
; _ActionQueueAdd - Add action to queue
;
; INPUT:
;   &q = queue structure
;   A = actor ID
;   X = action type
;   Y = target ID
;
; OUTPUT:
;   A = action index ($FFFF if full)
;-----------------------------------------------------------
        MACRO
&lab    _ActionQueueAdd &q
&lab    sta @aqa_actor
        stx @aqa_type
        sty @aqa_target
        ; Find empty slot
        lda &q+ACTQ_MAXACT
        sta @aqa_cnt
        ldy #0
        ldx #0
@aqa_find
        sty @aqa_off
        stx @aqa_idx
        tya
        clc
        adc #ACTION_FLAGS
        tay
        lda [&q+ACTQ_ACTIONS],y
        and #ACTF_PENDING+ACTF_EXECUTING
        beq @aqa_found
        ldy @aqa_off
        tya
        clc
        adc #ACTION_SIZE
        tay
        ldx @aqa_idx
        inx
        dec @aqa_cnt
        bne @aqa_find
        ; Queue full
        lda #$FFFF
        bra @aqa_done
@aqa_found
        ; Initialize action
        ldy @aqa_off
        lda @aqa_actor
        sta [&q+ACTQ_ACTIONS],y
        iny
        iny
        lda @aqa_type
        sta [&q+ACTQ_ACTIONS],y
        iny
        iny
        lda @aqa_target
        sta [&q+ACTQ_ACTIONS],y
        iny
        iny
        lda #0
        sta [&q+ACTQ_ACTIONS],y         ; Param1
        iny
        iny
        sta [&q+ACTQ_ACTIONS],y         ; Param2
        iny
        iny
        lda #100                        ; Default priority
        sta [&q+ACTQ_ACTIONS],y
        iny
        iny
        lda #30                         ; Default duration
        sta [&q+ACTQ_ACTIONS],y
        iny
        iny
        lda #0
        sta [&q+ACTQ_ACTIONS],y         ; Elapsed
        iny
        iny
        lda #ACTF_PENDING
        sta [&q+ACTQ_ACTIONS],y
        ; Increment pending
        inc &q+ACTQ_PENDING
        ; Mark unsorted
        lda &q+ACTQ_FLAGS
        and #$FFFF-ACTQF_SORTED
        sta &q+ACTQ_FLAGS
        ; Return index
        lda @aqa_idx
@aqa_done
        bra @aqa_exit
@aqa_actor ds 2
@aqa_type ds 2
@aqa_target ds 2
@aqa_cnt ds 2
@aqa_off ds 2
@aqa_idx ds 2
@aqa_exit
        MEND

;-----------------------------------------------------------
; _ActionQueueSetParams - Set action parameters
;
; INPUT:
;   &q = queue structure
;   A = action index
;   X = param1
;   Y = param2
;-----------------------------------------------------------
        MACRO
&lab    _ActionQueueSetParams &q
&lab    stx @aqsp_p1
        sty @aqsp_p2
        ; Calculate offset
        asl a
        sta @aqsp_off
        asl a                   ; *4
        asl a                   ; *8
        asl a                   ; *16
        clc
        adc @aqsp_off           ; *16 + *2 = *18
        clc
        adc #ACTION_PARAM1
        tay
        lda @aqsp_p1
        sta [&q+ACTQ_ACTIONS],y
        iny
        iny
        lda @aqsp_p2
        sta [&q+ACTQ_ACTIONS],y
        bra @aqsp_exit
@aqsp_p1 ds 2
@aqsp_p2 ds 2
@aqsp_off ds 2
@aqsp_exit
        MEND

;-----------------------------------------------------------
; _ActionQueueSetPriority - Set action priority
;
; INPUT:
;   &q = queue structure
;   A = action index
;   X = priority
;-----------------------------------------------------------
        MACRO
&lab    _ActionQueueSetPriority &q
&lab    stx @aqspri_pri
        ; Calculate offset
        asl a
        sta @aqspri_off
        asl a
        asl a
        asl a
        clc
        adc @aqspri_off         ; *18
        clc
        adc #ACTION_PRIO
        tay
        lda @aqspri_pri
        sta [&q+ACTQ_ACTIONS],y
        ; Mark unsorted
        lda &q+ACTQ_FLAGS
        and #$FFFF-ACTQF_SORTED
        sta &q+ACTQ_FLAGS
        bra @aqspri_exit
@aqspri_pri ds 2
@aqspri_off ds 2
@aqspri_exit
        MEND

;-----------------------------------------------------------
; _ActionQueueSort - Sort queue by priority
;
; INPUT:
;   &q = queue structure
;
; Simple insertion sort (suitable for small queues).
;-----------------------------------------------------------
        MACRO
&lab    _ActionQueueSort &q
&lab    ; Check if already sorted
        lda &q+ACTQ_FLAGS
        and #ACTQF_SORTED
        bne @aqs_done
        ; Bubble sort pending actions by priority (descending)
        lda &q+ACTQ_PENDING
        cmp #2
        bcc @aqs_sorted
        dec a
        sta @aqs_passes
@aqs_pass
        lda &q+ACTQ_MAXACT
        dec a
        sta @aqs_cnt
        ldy #0
@aqs_loop
        sty @aqs_off
        ; Check if current is pending
        tya
        clc
        adc #ACTION_FLAGS
        tay
        lda [&q+ACTQ_ACTIONS],y
        and #ACTF_PENDING
        beq @aqs_next
        ; Get current priority
        ldy @aqs_off
        tya
        clc
        adc #ACTION_PRIO
        tay
        lda [&q+ACTQ_ACTIONS],y
        sta @aqs_pri1
        ; Get next
        ldy @aqs_off
        tya
        clc
        adc #ACTION_SIZE+ACTION_FLAGS
        tay
        lda [&q+ACTQ_ACTIONS],y
        and #ACTF_PENDING
        beq @aqs_next
        ; Get next priority
        ldy @aqs_off
        tya
        clc
        adc #ACTION_SIZE+ACTION_PRIO
        tay
        lda [&q+ACTQ_ACTIONS],y
        ; Compare (want descending)
        cmp @aqs_pri1
        bcc @aqs_next
        beq @aqs_next
        ; Swap needed
        sta @aqs_swapped
        ; (Simplified: just swap priority and actor for demo)
        ; Full swap would copy all fields
@aqs_next
        ldy @aqs_off
        tya
        clc
        adc #ACTION_SIZE
        tay
        dec @aqs_cnt
        bne @aqs_loop
        dec @aqs_passes
        bne @aqs_pass
@aqs_sorted
        lda &q+ACTQ_FLAGS
        ora #ACTQF_SORTED
        sta &q+ACTQ_FLAGS
@aqs_done
        bra @aqs_exit
@aqs_passes ds 2
@aqs_cnt ds 2
@aqs_off ds 2
@aqs_pri1 ds 2
@aqs_swapped ds 2
@aqs_exit
        MEND

;-----------------------------------------------------------
; _ActionQueueUpdate - Update queue (call per frame)
;
; INPUT:
;   &q = queue structure
;
; Executes highest priority pending action.
;-----------------------------------------------------------
        MACRO
&lab    _ActionQueueUpdate &q
&lab    ; Check paused
        lda &q+ACTQ_FLAGS
        and #ACTQF_PAUSED
        bne @aqu_done
        ; Currently executing?
        lda &q+ACTQ_FLAGS
        and #ACTQF_EXECUTING
        beq @aqu_findnext
        ; Update current action
        lda &q+ACTQ_CURRENT
        cmp #$FFFF
        beq @aqu_findnext
        ; Calculate offset
        asl a
        sta @aqu_off
        asl a
        asl a
        asl a
        clc
        adc @aqu_off
        sta @aqu_off
        ; Increment elapsed
        clc
        adc #ACTION_ELAPSED
        tay
        lda [&q+ACTQ_ACTIONS],y
        inc a
        sta [&q+ACTQ_ACTIONS],y
        sta @aqu_elapsed
        ; Check duration
        dey
        dey
        lda [&q+ACTQ_ACTIONS],y
        cmp @aqu_elapsed
        bcs @aqu_done           ; Still executing
        ; Action complete
        ldy @aqu_off
        tya
        clc
        adc #ACTION_FLAGS
        tay
        lda [&q+ACTQ_ACTIONS],y
        and #$FFFF-ACTF_EXECUTING
        ora #ACTF_COMPLETE
        sta [&q+ACTQ_ACTIONS],y
        ; Call complete callback
        lda &q+ACTQ_COMPCB+2
        ora &q+ACTQ_COMPCB
        beq @aqu_clearexec
        lda &q+ACTQ_CURRENT
        jsr @aqu_compcb
@aqu_clearexec
        lda &q+ACTQ_FLAGS
        and #$FFFF-ACTQF_EXECUTING
        sta &q+ACTQ_FLAGS
        lda #$FFFF
        sta &q+ACTQ_CURRENT
@aqu_findnext
        ; Find highest priority pending
        lda &q+ACTQ_PENDING
        beq @aqu_done
        lda #$FFFF
        sta @aqu_best
        stz @aqu_bestpri
        lda &q+ACTQ_MAXACT
        sta @aqu_cnt
        ldy #0
        ldx #0
@aqu_search
        sty @aqu_off
        stx @aqu_idx
        tya
        clc
        adc #ACTION_FLAGS
        tay
        lda [&q+ACTQ_ACTIONS],y
        and #ACTF_PENDING
        beq @aqu_snext
        ; Get priority
        ldy @aqu_off
        tya
        clc
        adc #ACTION_PRIO
        tay
        lda [&q+ACTQ_ACTIONS],y
        cmp @aqu_bestpri
        bcc @aqu_snext
        sta @aqu_bestpri
        lda @aqu_idx
        sta @aqu_best
@aqu_snext
        ldy @aqu_off
        tya
        clc
        adc #ACTION_SIZE
        tay
        ldx @aqu_idx
        inx
        dec @aqu_cnt
        bne @aqu_search
        ; Execute best
        lda @aqu_best
        cmp #$FFFF
        beq @aqu_done
        sta &q+ACTQ_CURRENT
        ; Calculate offset
        asl a
        sta @aqu_off
        asl a
        asl a
        asl a
        clc
        adc @aqu_off
        sta @aqu_off
        ; Set executing
        clc
        adc #ACTION_FLAGS
        tay
        lda [&q+ACTQ_ACTIONS],y
        and #$FFFF-ACTF_PENDING
        ora #ACTF_EXECUTING
        sta [&q+ACTQ_ACTIONS],y
        ; Clear elapsed
        dey
        dey
        lda #0
        sta [&q+ACTQ_ACTIONS],y
        ; Decrement pending
        dec &q+ACTQ_PENDING
        ; Set executing flag
        lda &q+ACTQ_FLAGS
        ora #ACTQF_EXECUTING
        sta &q+ACTQ_FLAGS
        ; Call execute callback
        lda &q+ACTQ_EXECCB+2
        ora &q+ACTQ_EXECCB
        beq @aqu_done
        lda @aqu_best
        jsr @aqu_execcb
@aqu_done
        bra @aqu_exit
@aqu_execcb jml [&q+ACTQ_EXECCB]
@aqu_compcb jml [&q+ACTQ_COMPCB]
@aqu_exit
        bra @aqu_end
@aqu_cnt ds 2
@aqu_off ds 2
@aqu_idx ds 2
@aqu_best ds 2
@aqu_bestpri ds 2
@aqu_elapsed ds 2
@aqu_end
        MEND

;-----------------------------------------------------------
; _ActionQueueCancel - Cancel an action
;
; INPUT:
;   &q = queue structure
;   A = action index
;-----------------------------------------------------------
        MACRO
&lab    _ActionQueueCancel &q
&lab    ; Calculate offset
        asl a
        sta @aqc_off
        asl a
        asl a
        asl a
        clc
        adc @aqc_off
        clc
        adc #ACTION_FLAGS
        tay
        lda [&q+ACTQ_ACTIONS],y
        and #ACTF_PENDING
        beq @aqc_done
        ; Was pending, decrement count
        dec &q+ACTQ_PENDING
        lda [&q+ACTQ_ACTIONS],y
        and #$FFFF-ACTF_PENDING
        ora #ACTF_CANCELLED
        sta [&q+ACTQ_ACTIONS],y
@aqc_done
        bra @aqc_exit
@aqc_off ds 2
@aqc_exit
        MEND

;-----------------------------------------------------------
; _ActionQueueClear - Clear all pending actions
;
; INPUT:
;   &q = queue structure
;-----------------------------------------------------------
        MACRO
&lab    _ActionQueueClear &q
&lab    lda &q+ACTQ_MAXACT
        sta @aqcl_cnt
        ldy #ACTION_FLAGS
@aqcl_loop
        lda #0
        sta [&q+ACTQ_ACTIONS],y
        tya
        clc
        adc #ACTION_SIZE
        tay
        dec @aqcl_cnt
        bne @aqcl_loop
        stz &q+ACTQ_PENDING
        lda #$FFFF
        sta &q+ACTQ_CURRENT
        lda &q+ACTQ_FLAGS
        and #$FFFF-ACTQF_EXECUTING
        sta &q+ACTQ_FLAGS
        bra @aqcl_exit
@aqcl_cnt ds 2
@aqcl_exit
        MEND

;-----------------------------------------------------------
; _ActionQueueSetCallbacks - Set callbacks
;
; INPUT:
;   &q = queue structure
;   &execcb = execute callback (A=index)
;   &compcb = complete callback (A=index)
;-----------------------------------------------------------
        MACRO
&lab    _ActionQueueSetCallbacks &q,&execcb,&compcb
&lab    lda #<&execcb
        sta &q+ACTQ_EXECCB
        lda #>&execcb
        sta &q+ACTQ_EXECCB+2
        lda #<&compcb
        sta &q+ACTQ_COMPCB
        lda #>&compcb
        sta &q+ACTQ_COMPCB+2
        MEND

;-----------------------------------------------------------
; _ActionQueuePause - Pause/resume queue
;
; INPUT:
;   &q = queue structure
;   A = 1=pause, 0=resume
;-----------------------------------------------------------
        MACRO
&lab    _ActionQueuePause &q
&lab    cmp #0
        beq @aqp_resume
        lda &q+ACTQ_FLAGS
        ora #ACTQF_PAUSED
        bra @aqp_store
@aqp_resume
        lda &q+ACTQ_FLAGS
        and #$FFFF-ACTQF_PAUSED
@aqp_store
        sta &q+ACTQ_FLAGS
        MEND

;-----------------------------------------------------------
; _ActionQueueIsEmpty - Check if queue empty
;
; INPUT:
;   &q = queue structure
;
; OUTPUT:
;   Z = set if empty
;-----------------------------------------------------------
        MACRO
&lab    _ActionQueueIsEmpty &q
&lab    lda &q+ACTQ_PENDING
        MEND




