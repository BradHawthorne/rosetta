;-----------------------------------------------------------
; objective.macros.asm - Objective/Goal System
; Part of the Rosetta Standard Library
;
; Provides objective tracking:
; - Multiple objective types
; - Progress tracking
; - Completion callbacks
; - Optional/required objectives
;-----------------------------------------------------------

;-----------------------------------------------------------
; OBJECTIVE STRUCTURE
;
;   +0: ID (word)
;   +2: Type (word)
;   +4: Target value (word)
;   +6: Current value (word)
;   +8: Text ID (word, for display)
;  +10: Flags (word)
;  +12: Reward type (word)
;  +14: Reward value (word)
;-----------------------------------------------------------

OBJ_ID          equ 0
OBJ_TYPE        equ 2
OBJ_TARGET      equ 4
OBJ_CURRENT     equ 6
OBJ_TEXT        equ 8
OBJ_FLAGS       equ 10
OBJ_REWTYPE     equ 12
OBJ_REWVAL      equ 14
OBJ_SIZE        equ 16

; Objective types
OBJT_KILL       equ 0           ; Kill N enemies
OBJT_COLLECT    equ 1           ; Collect N items
OBJT_REACH      equ 2           ; Reach location
OBJT_SURVIVE    equ 3           ; Survive N seconds
OBJT_ESCORT     equ 4           ; Escort NPC
OBJT_DELIVER    equ 5           ; Deliver item
OBJT_INTERACT   equ 6           ; Interact with object
OBJT_CUSTOM     equ 7           ; Custom condition

; Objective flags
OBJF_ACTIVE     equ $0001
OBJF_COMPLETE   equ $0002
OBJF_FAILED     equ $0004
OBJF_OPTIONAL   equ $0008       ; Optional objective
OBJF_HIDDEN     equ $0010       ; Hidden until revealed
OBJF_TIMED      equ $0020       ; Has time limit

; Reward types
OBJREW_NONE     equ 0
OBJREW_XP       equ 1
OBJREW_GOLD     equ 2
OBJREW_ITEM     equ 3
OBJREW_UNLOCK   equ 4

;-----------------------------------------------------------
; OBJECTIVE MANAGER STRUCTURE
;
;   +0: Objectives pointer (long)
;   +4: Max objectives (word)
;   +6: Active count (word)
;   +8: Complete callback (long)
;  +12: Fail callback (long)
;  +16: All complete callback (long)
;-----------------------------------------------------------

OBJMGR_OBJS     equ 0
OBJMGR_MAX      equ 4
OBJMGR_COUNT    equ 6
OBJMGR_COMPCB   equ 8
OBJMGR_FAILCB   equ 12
OBJMGR_ALLCB    equ 16
OBJMGR_SIZE     equ 20

;-----------------------------------------------------------
; _ObjectiveMgrInit - Initialize objective manager
;
; INPUT:
;   &mgr = manager structure
;   &objs = objective array
;   &max = maximum objectives
;-----------------------------------------------------------
        MACRO
&lab    _ObjectiveMgrInit &mgr,&objs,&max
&lab    lda #<&objs
        sta &mgr+OBJMGR_OBJS
        lda #>&objs
        sta &mgr+OBJMGR_OBJS+2
        lda #&max
        sta &mgr+OBJMGR_MAX
        stz &mgr+OBJMGR_COUNT
        stz &mgr+OBJMGR_COMPCB
        stz &mgr+OBJMGR_COMPCB+2
        stz &mgr+OBJMGR_FAILCB
        stz &mgr+OBJMGR_FAILCB+2
        stz &mgr+OBJMGR_ALLCB
        stz &mgr+OBJMGR_ALLCB+2
        ; Clear objectives
        lda #&max
        sta @omi_cnt
        ldy #OBJ_FLAGS
@omi_loop
        lda #0
        sta [&mgr+OBJMGR_OBJS],y
        tya
        clc
        adc #OBJ_SIZE
        tay
        dec @omi_cnt
        bne @omi_loop
        bra @omi_exit
@omi_cnt ds 2
@omi_exit
        MEND

;-----------------------------------------------------------
; _ObjectiveSetCallbacks - Set objective callbacks
;
; INPUT:
;   &mgr = manager structure
;   &compcb = completion callback (A=obj index)
;   &failcb = fail callback (A=obj index)
;   &allcb = all complete callback
;-----------------------------------------------------------
        MACRO
&lab    _ObjectiveSetCallbacks &mgr,&compcb,&failcb,&allcb
&lab    lda #<&compcb
        sta &mgr+OBJMGR_COMPCB
        lda #>&compcb
        sta &mgr+OBJMGR_COMPCB+2
        lda #<&failcb
        sta &mgr+OBJMGR_FAILCB
        lda #>&failcb
        sta &mgr+OBJMGR_FAILCB+2
        lda #<&allcb
        sta &mgr+OBJMGR_ALLCB
        lda #>&allcb
        sta &mgr+OBJMGR_ALLCB+2
        MEND

;-----------------------------------------------------------
; _ObjectiveAdd - Add a new objective
;
; INPUT:
;   &mgr = manager structure
;   A = objective ID
;   X = type
;   Y = target value
;
; OUTPUT:
;   A = objective index ($FFFF if full)
;-----------------------------------------------------------
        MACRO
&lab    _ObjectiveAdd &mgr
&lab    sta @oa_id
        stx @oa_type
        sty @oa_target
        ; Find empty slot
        lda &mgr+OBJMGR_MAX
        sta @oa_cnt
        ldy #0
        ldx #0
@oa_find
        sty @oa_off
        tya
        clc
        adc #OBJ_FLAGS
        tay
        lda [&mgr+OBJMGR_OBJS],y
        and #OBJF_ACTIVE
        beq @oa_found
        ldy @oa_off
        tya
        clc
        adc #OBJ_SIZE
        tay
        inx
        dec @oa_cnt
        bne @oa_find
        lda #$FFFF
        bra @oa_done
@oa_found
        stx @oa_idx
        ldy @oa_off
        lda @oa_id
        sta [&mgr+OBJMGR_OBJS],y
        iny
        iny
        lda @oa_type
        sta [&mgr+OBJMGR_OBJS],y
        iny
        iny
        lda @oa_target
        sta [&mgr+OBJMGR_OBJS],y
        iny
        iny
        lda #0                          ; Current = 0
        sta [&mgr+OBJMGR_OBJS],y
        iny
        iny
        sta [&mgr+OBJMGR_OBJS],y        ; Text ID = 0
        iny
        iny
        lda #OBJF_ACTIVE
        sta [&mgr+OBJMGR_OBJS],y
        iny
        iny
        lda #OBJREW_NONE
        sta [&mgr+OBJMGR_OBJS],y
        iny
        iny
        lda #0
        sta [&mgr+OBJMGR_OBJS],y
        inc &mgr+OBJMGR_COUNT
        lda @oa_idx
@oa_done
        bra @oa_exit
@oa_id  ds 2
@oa_type ds 2
@oa_target ds 2
@oa_cnt ds 2
@oa_off ds 2
@oa_idx ds 2
@oa_exit
        MEND

;-----------------------------------------------------------
; _ObjectiveProgress - Add progress to objective
;
; INPUT:
;   &mgr = manager structure
;   A = objective index
;   X = amount to add
;
; OUTPUT:
;   C = set if objective completed
;-----------------------------------------------------------
        MACRO
&lab    _ObjectiveProgress &mgr
&lab    sta @op_idx
        stx @op_amt
        ; Get offset
        lda @op_idx
        asl a                   ; *2
        sta @op_off
        asl a                   ; *4
        asl a                   ; *8
        asl a                   ; *16
        sec
        sbc @op_off             ; *16 - *2 = *14... no, OBJ_SIZE=16
        ; Actually: idx * 16
        lda @op_idx
        asl a
        asl a
        asl a
        asl a
        sta @op_off
        ; Check if active and not complete
        clc
        adc #OBJ_FLAGS
        tay
        lda [&mgr+OBJMGR_OBJS],y
        and #OBJF_ACTIVE
        beq @op_fail
        lda [&mgr+OBJMGR_OBJS],y
        and #OBJF_COMPLETE|OBJF_FAILED
        bne @op_fail
        ; Add to current
        ldy @op_off
        tya
        clc
        adc #OBJ_CURRENT
        tay
        lda [&mgr+OBJMGR_OBJS],y
        clc
        adc @op_amt
        sta @op_new
        sta [&mgr+OBJMGR_OBJS],y
        ; Check if target reached
        ldy @op_off
        tya
        clc
        adc #OBJ_TARGET
        tay
        lda [&mgr+OBJMGR_OBJS],y
        cmp @op_new
        bcc @op_complete
        beq @op_complete
        clc
        bra @op_done
@op_complete
        ; Mark complete
        ldy @op_off
        tya
        clc
        adc #OBJ_FLAGS
        tay
        lda [&mgr+OBJMGR_OBJS],y
        ora #OBJF_COMPLETE
        sta [&mgr+OBJMGR_OBJS],y
        ; Call callback
        lda &mgr+OBJMGR_COMPCB+2
        ora &mgr+OBJMGR_COMPCB
        beq @op_checkal
        lda @op_idx
        jsr @op_ccb
@op_checkal
        ; Check if all complete
        jsr @op_chkall
        bcc @op_success
        ; All done!
        lda &mgr+OBJMGR_ALLCB+2
        ora &mgr+OBJMGR_ALLCB
        beq @op_success
        jsr @op_acb
@op_success
        sec
        bra @op_done
@op_fail
        clc
@op_done
        bra @op_exit
@op_ccb jml [&mgr+OBJMGR_COMPCB]
@op_acb jml [&mgr+OBJMGR_ALLCB]
        ; Check if all required complete
@op_chkall
        lda &mgr+OBJMGR_MAX
        sta @op_cnt
        ldy #OBJ_FLAGS
@op_aloop
        lda [&mgr+OBJMGR_OBJS],y
        and #OBJF_ACTIVE
        beq @op_anext
        lda [&mgr+OBJMGR_OBJS],y
        and #OBJF_OPTIONAL
        bne @op_anext           ; Skip optional
        lda [&mgr+OBJMGR_OBJS],y
        and #OBJF_COMPLETE
        beq @op_notall          ; Required not complete
@op_anext
        tya
        clc
        adc #OBJ_SIZE
        tay
        dec @op_cnt
        bne @op_aloop
        sec                     ; All complete
        rts
@op_notall
        clc
        rts
@op_idx ds 2
@op_amt ds 2
@op_off ds 2
@op_new ds 2
@op_cnt ds 2
@op_exit
        MEND

;-----------------------------------------------------------
; _ObjectiveFail - Fail an objective
;
; INPUT:
;   &mgr = manager structure
;   A = objective index
;-----------------------------------------------------------
        MACRO
&lab    _ObjectiveFail &mgr
&lab    asl a
        asl a
        asl a
        asl a
        clc
        adc #OBJ_FLAGS
        tay
        lda [&mgr+OBJMGR_OBJS],y
        ora #OBJF_FAILED
        sta [&mgr+OBJMGR_OBJS],y
        MEND

;-----------------------------------------------------------
; _ObjectiveIsComplete - Check if objective complete
;
; INPUT:
;   &mgr = manager structure
;   A = objective index
;
; OUTPUT:
;   Z = clear if complete
;-----------------------------------------------------------
        MACRO
&lab    _ObjectiveIsComplete &mgr
&lab    asl a
        asl a
        asl a
        asl a
        clc
        adc #OBJ_FLAGS
        tay
        lda [&mgr+OBJMGR_OBJS],y
        and #OBJF_COMPLETE
        MEND

;-----------------------------------------------------------
; _ObjectiveGetProgress - Get objective progress
;
; INPUT:
;   &mgr = manager structure
;   A = objective index
;
; OUTPUT:
;   A = current value
;   X = target value
;-----------------------------------------------------------
        MACRO
&lab    _ObjectiveGetProgress &mgr
&lab    asl a
        asl a
        asl a
        asl a
        sta @ogp_off
        clc
        adc #OBJ_TARGET
        tay
        lda [&mgr+OBJMGR_OBJS],y
        tax
        ldy @ogp_off
        tya
        clc
        adc #OBJ_CURRENT
        tay
        lda [&mgr+OBJMGR_OBJS],y
        bra @ogp_exit
@ogp_off ds 2
@ogp_exit
        MEND

;-----------------------------------------------------------
; _ObjectiveReveal - Reveal a hidden objective
;
; INPUT:
;   &mgr = manager structure
;   A = objective index
;-----------------------------------------------------------
        MACRO
&lab    _ObjectiveReveal &mgr
&lab    asl a
        asl a
        asl a
        asl a
        clc
        adc #OBJ_FLAGS
        tay
        lda [&mgr+OBJMGR_OBJS],y
        and #$FFFF-OBJF_HIDDEN
        sta [&mgr+OBJMGR_OBJS],y
        MEND

;-----------------------------------------------------------
; _ObjectiveSetReward - Set objective reward
;
; INPUT:
;   &mgr = manager structure
;   A = objective index
;   X = reward type
;   Y = reward value
;-----------------------------------------------------------
        MACRO
&lab    _ObjectiveSetReward &mgr
&lab    sta @osr_idx
        stx @osr_type
        sty @osr_val
        lda @osr_idx
        asl a
        asl a
        asl a
        asl a
        clc
        adc #OBJ_REWTYPE
        tay
        lda @osr_type
        sta [&mgr+OBJMGR_OBJS],y
        iny
        iny
        lda @osr_val
        sta [&mgr+OBJMGR_OBJS],y
        bra @osr_exit
@osr_idx ds 2
@osr_type ds 2
@osr_val ds 2
@osr_exit
        MEND

;-----------------------------------------------------------
; _ObjectiveRemove - Remove an objective
;
; INPUT:
;   &mgr = manager structure
;   A = objective index
;-----------------------------------------------------------
        MACRO
&lab    _ObjectiveRemove &mgr
&lab    asl a
        asl a
        asl a
        asl a
        clc
        adc #OBJ_FLAGS
        tay
        lda #0
        sta [&mgr+OBJMGR_OBJS],y
        dec &mgr+OBJMGR_COUNT
        MEND

;-----------------------------------------------------------
; _ObjectiveClear - Clear all objectives
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _ObjectiveClear &mgr
&lab    lda &mgr+OBJMGR_MAX
        sta @oc_cnt
        ldy #OBJ_FLAGS
@oc_loop
        lda #0
        sta [&mgr+OBJMGR_OBJS],y
        tya
        clc
        adc #OBJ_SIZE
        tay
        dec @oc_cnt
        bne @oc_loop
        stz &mgr+OBJMGR_COUNT
        bra @oc_exit
@oc_cnt ds 2
@oc_exit
        MEND



