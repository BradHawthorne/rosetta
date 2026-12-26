;-----------------------------------------------------------
; quest.macros.asm - Quest and Objective System
; Part of the Rosetta Standard Library
;
; Provides objective tracking:
; - Main and sub-objectives
; - Progress tracking
; - Completion callbacks
; - Quest chains/prerequisites
;-----------------------------------------------------------

;-----------------------------------------------------------
; OBJECTIVE STRUCTURE
;
;   +0: Objective ID (word)
;   +2: Type (word)
;   +4: Current value (word)
;   +6: Target value (word)
;   +8: Flags (word)
;  +10: Reward type (word)
;  +12: Reward amount (word)
;-----------------------------------------------------------

OBJ_ID          equ 0
OBJ_TYPE        equ 2
OBJ_CURRENT     equ 4
OBJ_TARGET      equ 6
OBJ_FLAGS       equ 8
OBJ_REWTYPE     equ 10
OBJ_REWAMT      equ 12
OBJ_SIZE        equ 14

; Objective types
OBJTYPE_COLLECT equ 0           ; Collect X items
OBJTYPE_KILL    equ 1           ; Defeat X enemies
OBJTYPE_REACH   equ 2           ; Reach location
OBJTYPE_TALK    equ 3           ; Talk to NPC
OBJTYPE_ESCORT  equ 4           ; Escort to location
OBJTYPE_DEFEND  equ 5           ; Survive for time
OBJTYPE_FIND    equ 6           ; Find hidden item
OBJTYPE_USE     equ 7           ; Use item on target

; Objective flags
OBJF_ACTIVE     equ $0001       ; Objective is active
OBJF_COMPLETE   equ $0002       ; Objective completed
OBJF_FAILED     equ $0004       ; Objective failed
OBJF_OPTIONAL   equ $0008       ; Optional (not required)
OBJF_HIDDEN     equ $0010       ; Hidden until discovered
OBJF_TRACKED    equ $0020       ; Show on HUD

; Reward types
REWTYPE_NONE    equ 0
REWTYPE_XP      equ 1
REWTYPE_GOLD    equ 2
REWTYPE_ITEM    equ 3
REWTYPE_UNLOCK  equ 4

;-----------------------------------------------------------
; QUEST STRUCTURE
;
;   +0: Quest ID (word)
;   +2: Status (word)
;   +4: Prerequisites (word, quest ID, 0=none)
;   +6: Objective array pointer (long)
;  +10: Objective count (word)
;  +12: Completed objectives (word)
;  +14: Complete callback (long)
;-----------------------------------------------------------

QUEST_ID        equ 0
QUEST_STATUS    equ 2
QUEST_PREREQ    equ 4
QUEST_OBJS      equ 6
QUEST_OBJCNT    equ 10
QUEST_OBJDONE   equ 12
QUEST_CALLBACK  equ 14
QUEST_SIZE      equ 18

; Quest status
QSTAT_LOCKED    equ 0           ; Prerequisites not met
QSTAT_AVAILABLE equ 1           ; Can be started
QSTAT_ACTIVE    equ 2           ; In progress
QSTAT_COMPLETE  equ 3           ; Successfully completed
QSTAT_FAILED    equ 4           ; Failed

;-----------------------------------------------------------
; QUEST MANAGER STRUCTURE
;
;   +0: Quest array pointer (long)
;   +4: Quest count (word)
;   +6: Active quest ID (word, $FFFF=none)
;   +8: Completion callback (long)
;-----------------------------------------------------------

QMGR_DATA       equ 0
QMGR_COUNT      equ 4
QMGR_ACTIVE     equ 6
QMGR_CALLBACK   equ 8
QMGR_SIZE       equ 12

;-----------------------------------------------------------
; _ObjectiveDefine - Define an objective
;
; INPUT:
;   &obj = objective structure
;   &id = objective ID
;   &type = objective type
;   &target = target value
;-----------------------------------------------------------
        MACRO
&lab    _ObjectiveDefine &obj,&id,&type,&target
&lab    lda #&id
        sta &obj+OBJ_ID
        lda #&type
        sta &obj+OBJ_TYPE
        stz &obj+OBJ_CURRENT
        lda #&target
        sta &obj+OBJ_TARGET
        lda #OBJF_ACTIVE+OBJF_TRACKED
        sta &obj+OBJ_FLAGS
        lda #REWTYPE_NONE
        sta &obj+OBJ_REWTYPE
        stz &obj+OBJ_REWAMT
        MEND

;-----------------------------------------------------------
; _ObjectiveSetReward - Set objective reward
;
; INPUT:
;   &obj = objective structure
;   &type = reward type
;   &amount = reward amount
;-----------------------------------------------------------
        MACRO
&lab    _ObjectiveSetReward &obj,&type,&amount
&lab    lda #&type
        sta &obj+OBJ_REWTYPE
        lda #&amount
        sta &obj+OBJ_REWAMT
        MEND

;-----------------------------------------------------------
; _QuestDefine - Define a quest
;
; INPUT:
;   &quest = quest structure
;   &id = quest ID
;   &objs = objective array
;   &count = objective count
;-----------------------------------------------------------
        MACRO
&lab    _QuestDefine &quest,&id,&objs,&count
&lab    lda #&id
        sta &quest+QUEST_ID
        lda #QSTAT_AVAILABLE
        sta &quest+QUEST_STATUS
        stz &quest+QUEST_PREREQ
        lda #<&objs
        sta &quest+QUEST_OBJS
        lda #>&objs
        sta &quest+QUEST_OBJS+2
        lda #&count
        sta &quest+QUEST_OBJCNT
        stz &quest+QUEST_OBJDONE
        stz &quest+QUEST_CALLBACK
        stz &quest+QUEST_CALLBACK+2
        MEND

;-----------------------------------------------------------
; _QuestSetPrereq - Set quest prerequisite
;
; INPUT:
;   &quest = quest structure
;   &prereq = prerequisite quest ID
;-----------------------------------------------------------
        MACRO
&lab    _QuestSetPrereq &quest,&prereq
&lab    lda #&prereq
        sta &quest+QUEST_PREREQ
        lda #QSTAT_LOCKED
        sta &quest+QUEST_STATUS
        MEND

;-----------------------------------------------------------
; _QuestMgrInit - Initialize quest manager
;
; INPUT:
;   &mgr = manager structure
;   &data = quest array
;   &count = number of quests
;-----------------------------------------------------------
        MACRO
&lab    _QuestMgrInit &mgr,&data,&count
&lab    lda #<&data
        sta &mgr+QMGR_DATA
        lda #>&data
        sta &mgr+QMGR_DATA+2
        lda #&count
        sta &mgr+QMGR_COUNT
        lda #$FFFF
        sta &mgr+QMGR_ACTIVE
        stz &mgr+QMGR_CALLBACK
        stz &mgr+QMGR_CALLBACK+2
        MEND

;-----------------------------------------------------------
; _QuestStart - Start a quest
;
; INPUT:
;   &mgr = manager structure
;   A = quest ID
;
; OUTPUT:
;   C = set if quest couldn't be started
;-----------------------------------------------------------
        MACRO
&lab    _QuestStart &mgr
&lab    sta @qs_id
        ; Find quest
        stz @qs_idx
        stz @qs_off
@qs_lp  lda @qs_idx
        cmp &mgr+QMGR_COUNT
        bcs @qs_fail
        ; Check ID
        ldy @qs_off
        lda [&mgr+QMGR_DATA],y
        cmp @qs_id
        beq @qs_found
        inc @qs_idx
        lda @qs_off
        clc
        adc #QUEST_SIZE
        sta @qs_off
        bra @qs_lp
@qs_found
        ; Check status
        ldy @qs_off
        tya
        clc
        adc #QUEST_STATUS
        tay
        lda [&mgr+QMGR_DATA],y
        cmp #QSTAT_AVAILABLE
        bne @qs_fail
        ; Start quest
        lda #QSTAT_ACTIVE
        sta [&mgr+QMGR_DATA],y
        ; Set as active quest
        lda @qs_id
        sta &mgr+QMGR_ACTIVE
        ; Reset objectives
        ldy @qs_off
        tya
        clc
        adc #QUEST_OBJDONE
        tay
        lda #0
        sta [&mgr+QMGR_DATA],y
        clc
        bra @qs_done
@qs_fail
        sec
@qs_done
        bra @qs_exit
@qs_id  ds 2
@qs_idx ds 2
@qs_off ds 2
@qs_exit
        MEND

;-----------------------------------------------------------
; _QuestAddProgress - Add progress to objective
;
; INPUT:
;   &mgr = manager structure
;   A = objective ID
;   X = amount to add
;
; OUTPUT:
;   A = 1 if objective just completed, 0 otherwise
;-----------------------------------------------------------
        MACRO
&lab    _QuestAddProgress &mgr
&lab    sta @qap_objid
        stx @qap_amt
        ; Get active quest
        lda &mgr+QMGR_ACTIVE
        cmp #$FFFF
        beq @qap_no
        ; Find quest
        stz @qap_idx
        stz @qap_off
@qap_fq lda @qap_idx
        cmp &mgr+QMGR_COUNT
        bcs @qap_no
        ldy @qap_off
        lda [&mgr+QMGR_DATA],y
        cmp &mgr+QMGR_ACTIVE
        beq @qap_gotq
        inc @qap_idx
        lda @qap_off
        clc
        adc #QUEST_SIZE
        sta @qap_off
        bra @qap_fq
@qap_gotq
        sty @qap_qoff
        ; Get objective array
        tya
        clc
        adc #QUEST_OBJS
        tay
        lda [&mgr+QMGR_DATA],y
        sta @qap_optr
        iny
        iny
        lda [&mgr+QMGR_DATA],y
        sta @qap_optr+2
        ; Get objective count
        ldy @qap_qoff
        tya
        clc
        adc #QUEST_OBJCNT
        tay
        lda [&mgr+QMGR_DATA],y
        sta @qap_ocnt
        ; Search objectives
        stz @qap_oidx
        stz @qap_ooff
@qap_fo lda @qap_oidx
        cmp @qap_ocnt
        bcs @qap_no
        ; Check objective ID
        ldy @qap_ooff
        lda [@qap_optr],y
        cmp @qap_objid
        beq @qap_goto
        inc @qap_oidx
        lda @qap_ooff
        clc
        adc #OBJ_SIZE
        sta @qap_ooff
        bra @qap_fo
@qap_goto
        ; Found objective - check if already complete
        ldy @qap_ooff
        tya
        clc
        adc #OBJ_FLAGS
        tay
        lda [@qap_optr],y
        and #OBJF_COMPLETE
        bne @qap_no
        ; Add progress
        ldy @qap_ooff
        tya
        clc
        adc #OBJ_CURRENT
        tay
        lda [@qap_optr],y
        clc
        adc @qap_amt
        sta [@qap_optr],y
        sta @qap_cur
        ; Check target
        tya
        clc
        adc #OBJ_TARGET-OBJ_CURRENT
        tay
        lda [@qap_optr],y
        cmp @qap_cur
        bcs @qap_no             ; target > current
        ; Objective complete!
        ldy @qap_ooff
        tya
        clc
        adc #OBJ_FLAGS
        tay
        lda [@qap_optr],y
        ora #OBJF_COMPLETE
        sta [@qap_optr],y
        ; Increment quest completed count
        ldy @qap_qoff
        tya
        clc
        adc #QUEST_OBJDONE
        tay
        lda [&mgr+QMGR_DATA],y
        inc a
        sta [&mgr+QMGR_DATA],y
        sta @qap_done
        ; Check if all done
        ldy @qap_qoff
        tya
        clc
        adc #QUEST_OBJCNT
        tay
        lda [&mgr+QMGR_DATA],y
        cmp @qap_done
        bne @qap_yes
        ; Quest complete!
        ldy @qap_qoff
        tya
        clc
        adc #QUEST_STATUS
        tay
        lda #QSTAT_COMPLETE
        sta [&mgr+QMGR_DATA],y
        ; Clear active
        lda #$FFFF
        sta &mgr+QMGR_ACTIVE
@qap_yes
        lda #1
        bra @qap_done2
@qap_no lda #0
@qap_done2
        bra @qap_exit
@qap_objid ds 2
@qap_amt ds 2
@qap_idx ds 2
@qap_off ds 2
@qap_qoff ds 2
@qap_optr ds 4
@qap_ocnt ds 2
@qap_oidx ds 2
@qap_ooff ds 2
@qap_cur ds 2
@qap_done ds 2
@qap_exit
        MEND

;-----------------------------------------------------------
; _QuestGetStatus - Get quest status
;
; INPUT:
;   &mgr = manager structure
;   A = quest ID
;
; OUTPUT:
;   A = status (QSTAT_*)
;-----------------------------------------------------------
        MACRO
&lab    _QuestGetStatus &mgr
&lab    sta @qgs_id
        stz @qgs_idx
        stz @qgs_off
@qgs_lp lda @qgs_idx
        cmp &mgr+QMGR_COUNT
        bcs @qgs_no
        ldy @qgs_off
        lda [&mgr+QMGR_DATA],y
        cmp @qgs_id
        beq @qgs_found
        inc @qgs_idx
        lda @qgs_off
        clc
        adc #QUEST_SIZE
        sta @qgs_off
        bra @qgs_lp
@qgs_found
        tya
        clc
        adc #QUEST_STATUS
        tay
        lda [&mgr+QMGR_DATA],y
        bra @qgs_done
@qgs_no lda #$FFFF
@qgs_done
        bra @qgs_exit
@qgs_id ds 2
@qgs_idx ds 2
@qgs_off ds 2
@qgs_exit
        MEND

;-----------------------------------------------------------
; _QuestIsComplete - Check if quest is completed
;
; INPUT:
;   &mgr = manager structure
;   A = quest ID
;
; OUTPUT:
;   A = 1 if complete, 0 otherwise
;-----------------------------------------------------------
        MACRO
&lab    _QuestIsComplete &mgr
&lab    _QuestGetStatus &mgr
        cmp #QSTAT_COMPLETE
        bne @qic_no
        lda #1
        bra @qic_done
@qic_no lda #0
@qic_done
        MEND

;-----------------------------------------------------------
; _QuestGetObjectiveProgress - Get objective progress
;
; INPUT:
;   &mgr = manager structure
;   A = objective ID
;
; OUTPUT:
;   A = current value
;   X = target value
;-----------------------------------------------------------
        MACRO
&lab    _QuestGetObjectiveProgress &mgr
&lab    sta @qgop_id
        ; Similar search as QuestAddProgress...
        lda &mgr+QMGR_ACTIVE
        cmp #$FFFF
        beq @qgop_no
        ; (Simplified - would need full search)
        lda #0
        ldx #0
        bra @qgop_done
@qgop_no
        lda #0
        ldx #0
@qgop_done
        bra @qgop_exit
@qgop_id ds 2
@qgop_exit
        MEND

;-----------------------------------------------------------
; _QuestUnlockPrereqs - Check and unlock quests with met prerequisites
;
; INPUT:
;   &mgr = manager structure
;   A = just-completed quest ID
;-----------------------------------------------------------
        MACRO
&lab    _QuestUnlockPrereqs &mgr
&lab    sta @qup_id
        stz @qup_idx
        stz @qup_off
@qup_lp lda @qup_idx
        cmp &mgr+QMGR_COUNT
        bcs @qup_done
        ; Check if locked
        ldy @qup_off
        tya
        clc
        adc #QUEST_STATUS
        tay
        lda [&mgr+QMGR_DATA],y
        cmp #QSTAT_LOCKED
        bne @qup_next
        ; Check prerequisite
        ldy @qup_off
        tya
        clc
        adc #QUEST_PREREQ
        tay
        lda [&mgr+QMGR_DATA],y
        cmp @qup_id
        bne @qup_next
        ; Unlock it
        ldy @qup_off
        tya
        clc
        adc #QUEST_STATUS
        tay
        lda #QSTAT_AVAILABLE
        sta [&mgr+QMGR_DATA],y
@qup_next
        inc @qup_idx
        lda @qup_off
        clc
        adc #QUEST_SIZE
        sta @qup_off
        bra @qup_lp
@qup_done
        bra @qup_exit
@qup_id ds 2
@qup_idx ds 2
@qup_off ds 2
@qup_exit
        MEND

;-----------------------------------------------------------
; _QuestFail - Mark active quest as failed
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _QuestFail &mgr
&lab    lda &mgr+QMGR_ACTIVE
        cmp #$FFFF
        beq @qf_done
        ; Find quest and set failed
        stz @qf_idx
        stz @qf_off
@qf_lp  lda @qf_idx
        cmp &mgr+QMGR_COUNT
        bcs @qf_done
        ldy @qf_off
        lda [&mgr+QMGR_DATA],y
        cmp &mgr+QMGR_ACTIVE
        beq @qf_found
        inc @qf_idx
        lda @qf_off
        clc
        adc #QUEST_SIZE
        sta @qf_off
        bra @qf_lp
@qf_found
        tya
        clc
        adc #QUEST_STATUS
        tay
        lda #QSTAT_FAILED
        sta [&mgr+QMGR_DATA],y
        lda #$FFFF
        sta &mgr+QMGR_ACTIVE
@qf_done
        bra @qf_exit
@qf_idx ds 2
@qf_off ds 2
@qf_exit
        MEND


