;-----------------------------------------------------------
; npc.macros.asm - NPC/Character System
; Part of the Rosetta Standard Library
;
; Provides NPC management:
; - NPC definitions and states
; - Dialog triggers
; - Shop/service NPCs
; - Schedule-based behavior
;-----------------------------------------------------------

;-----------------------------------------------------------
; NPC DEFINITION STRUCTURE
;
;   +0: ID (word)
;   +2: Sprite ID (word)
;   +4: Name pointer (long)
;   +8: Type (word)
;  +10: Dialog ID (word)
;  +12: Shop ID (word, $FFFF=none)
;  +14: Flags (word)
;-----------------------------------------------------------

NPCDEF_ID       equ 0
NPCDEF_SPRITE   equ 2
NPCDEF_NAME     equ 4
NPCDEF_TYPE     equ 8
NPCDEF_DIALOG   equ 10
NPCDEF_SHOP     equ 12
NPCDEF_FLAGS    equ 14
NPCDEF_SIZE     equ 16

; NPC types
NPCTYPE_NORMAL  equ 0           ; Regular NPC
NPCTYPE_SHOP    equ 1           ; Shopkeeper
NPCTYPE_QUEST   equ 2           ; Quest giver
NPCTYPE_SAVE    equ 3           ; Save point
NPCTYPE_HEAL    equ 4           ; Healer
NPCTYPE_TRAIN   equ 5           ; Trainer
NPCTYPE_GUARD   equ 6           ; Guard (blocks)

; NPC flags
NPCF_VISIBLE    equ $0001
NPCF_INTERACT   equ $0002       ; Can interact
NPCF_MOVING     equ $0004       ; Can move
NPCF_HOSTILE    equ $0008       ; Hostile
NPCF_ESSENTIAL  equ $0010       ; Cannot die

;-----------------------------------------------------------
; NPC INSTANCE STRUCTURE
;
;   +0: Def index (word)
;   +2: X position (word)
;   +4: Y position (word)
;   +6: Facing (word, 0-3)
;   +8: State (word)
;  +10: State timer (word)
;  +12: Schedule index (word)
;  +14: Flags (word)
;-----------------------------------------------------------

NPCINST_DEF     equ 0
NPCINST_X       equ 2
NPCINST_Y       equ 4
NPCINST_FACE    equ 6
NPCINST_STATE   equ 8
NPCINST_TIMER   equ 10
NPCINST_SCHED   equ 12
NPCINST_FLAGS   equ 14
NPCINST_SIZE    equ 16

; NPC states
NPCST_IDLE      equ 0
NPCST_WALKING   equ 1
NPCST_TALKING   equ 2
NPCST_WORKING   equ 3
NPCST_SLEEPING  equ 4

;-----------------------------------------------------------
; NPC MANAGER STRUCTURE
;
;   +0: Definitions pointer (long)
;   +4: Def count (word)
;   +6: Instances pointer (long)
;  +10: Max instances (word)
;  +12: Active count (word)
;  +14: Interact range (word)
;  +16: Interact callback (long)
;-----------------------------------------------------------

NPCMGR_DEFS     equ 0
NPCMGR_DEFCNT   equ 4
NPCMGR_INSTS    equ 6
NPCMGR_MAXINST  equ 10
NPCMGR_ACTIVE   equ 12
NPCMGR_RANGE    equ 14
NPCMGR_INTCB    equ 16
NPCMGR_SIZE     equ 20

;-----------------------------------------------------------
; _NPCMgrInit - Initialize NPC manager
;
; INPUT:
;   &mgr = manager structure
;   &defs = NPC definitions
;   &defcount = number of definitions
;   &instances = instance array
;   &maxinst = max instances
;-----------------------------------------------------------
        MACRO
&lab    _NPCMgrInit &mgr,&defs,&defcount,&instances,&maxinst
&lab    lda #<&defs
        sta &mgr+NPCMGR_DEFS
        lda #>&defs
        sta &mgr+NPCMGR_DEFS+2
        lda #&defcount
        sta &mgr+NPCMGR_DEFCNT
        lda #<&instances
        sta &mgr+NPCMGR_INSTS
        lda #>&instances
        sta &mgr+NPCMGR_INSTS+2
        lda #&maxinst
        sta &mgr+NPCMGR_MAXINST
        stz &mgr+NPCMGR_ACTIVE
        lda #16                 ; Default interact range
        sta &mgr+NPCMGR_RANGE
        stz &mgr+NPCMGR_INTCB
        stz &mgr+NPCMGR_INTCB+2
        ; Clear instances
        lda #&maxinst
        sta @nmi_cnt
        ldy #NPCINST_FLAGS
@nmi_loop
        lda #0
        sta [&mgr+NPCMGR_INSTS],y
        tya
        clc
        adc #NPCINST_SIZE
        tay
        dec @nmi_cnt
        bne @nmi_loop
        bra @nmi_exit
@nmi_cnt ds 2
@nmi_exit
        MEND

;-----------------------------------------------------------
; _NPCSpawn - Spawn an NPC instance
;
; INPUT:
;   &mgr = manager structure
;   A = definition index
;   X = X position
;   Y = Y position
;
; OUTPUT:
;   A = instance index ($FFFF if failed)
;-----------------------------------------------------------
        MACRO
&lab    _NPCSpawn &mgr
&lab    sta @nsp_def
        stx @nsp_x
        sty @nsp_y
        ; Find free slot
        lda &mgr+NPCMGR_MAXINST
        sta @nsp_cnt
        stz @nsp_idx
        ldy #NPCINST_FLAGS
@nsp_find
        lda [&mgr+NPCMGR_INSTS],y
        and #NPCF_VISIBLE
        beq @nsp_found
        inc @nsp_idx
        tya
        clc
        adc #NPCINST_SIZE
        tay
        dec @nsp_cnt
        bne @nsp_find
        lda #$FFFF
        bra @nsp_done
@nsp_found
        ; Calculate offset
        lda @nsp_idx
        asl a
        asl a
        asl a
        asl a                   ; *16 = NPCINST_SIZE
        tay
        ; Store definition
        lda @nsp_def
        sta [&mgr+NPCMGR_INSTS],y
        iny
        iny
        ; Store position
        lda @nsp_x
        sta [&mgr+NPCMGR_INSTS],y
        iny
        iny
        lda @nsp_y
        sta [&mgr+NPCMGR_INSTS],y
        iny
        iny
        ; Facing down
        lda #2
        sta [&mgr+NPCMGR_INSTS],y
        iny
        iny
        ; State = idle
        lda #NPCST_IDLE
        sta [&mgr+NPCMGR_INSTS],y
        iny
        iny
        ; Timer
        lda #0
        sta [&mgr+NPCMGR_INSTS],y
        iny
        iny
        ; Schedule
        lda #0
        sta [&mgr+NPCMGR_INSTS],y
        iny
        iny
        ; Flags
        lda #NPCF_VISIBLE+NPCF_INTERACT
        sta [&mgr+NPCMGR_INSTS],y
        ; Increment active
        inc &mgr+NPCMGR_ACTIVE
        lda @nsp_idx
@nsp_done
        bra @nsp_exit
@nsp_def ds 2
@nsp_x  ds 2
@nsp_y  ds 2
@nsp_cnt ds 2
@nsp_idx ds 2
@nsp_exit
        MEND

;-----------------------------------------------------------
; _NPCDespawn - Remove an NPC instance
;
; INPUT:
;   &mgr = manager structure
;   A = instance index
;-----------------------------------------------------------
        MACRO
&lab    _NPCDespawn &mgr
&lab    asl a
        asl a
        asl a
        asl a
        adc #NPCINST_FLAGS
        tay
        lda [&mgr+NPCMGR_INSTS],y
        and #NPCF_VISIBLE
        beq @nds_done
        lda #0
        sta [&mgr+NPCMGR_INSTS],y
        dec &mgr+NPCMGR_ACTIVE
@nds_done
        MEND

;-----------------------------------------------------------
; _NPCFindNearest - Find nearest NPC to position
;
; INPUT:
;   &mgr = manager structure
;   A = X position
;   X = Y position
;
; OUTPUT:
;   A = instance index ($FFFF if none)
;   X = distance
;-----------------------------------------------------------
        MACRO
&lab    _NPCFindNearest &mgr
&lab    sta @nfn_px
        stx @nfn_py
        lda #$FFFF
        sta @nfn_best
        sta @nfn_bdist
        lda &mgr+NPCMGR_MAXINST
        sta @nfn_cnt
        stz @nfn_idx
        ldy #0
@nfn_loop
        sty @nfn_off
        ; Check if visible
        tya
        clc
        adc #NPCINST_FLAGS
        tay
        lda [&mgr+NPCMGR_INSTS],y
        and #NPCF_VISIBLE
        beq @nfn_next
        ; Get position
        ldy @nfn_off
        iny
        iny
        lda [&mgr+NPCMGR_INSTS],y
        sta @nfn_nx
        iny
        iny
        lda [&mgr+NPCMGR_INSTS],y
        sta @nfn_ny
        ; Calculate distance
        lda @nfn_px
        sec
        sbc @nfn_nx
        bpl @nfn_xpos
        eor #$FFFF
        inc a
@nfn_xpos
        sta @nfn_dx
        lda @nfn_py
        sec
        sbc @nfn_ny
        bpl @nfn_ypos
        eor #$FFFF
        inc a
@nfn_ypos
        ; Approx distance = max + min/2
        cmp @nfn_dx
        bcc @nfn_dxmax
        sta @nfn_max
        lda @nfn_dx
        bra @nfn_calcd
@nfn_dxmax
        sta @nfn_min
        lda @nfn_dx
        sta @nfn_max
        lda @nfn_min
@nfn_calcd
        lsr a
        clc
        adc @nfn_max
        ; Check if better
        cmp @nfn_bdist
        bcs @nfn_next
        sta @nfn_bdist
        lda @nfn_idx
        sta @nfn_best
@nfn_next
        inc @nfn_idx
        ldy @nfn_off
        tya
        clc
        adc #NPCINST_SIZE
        tay
        dec @nfn_cnt
        bne @nfn_loop
        ldx @nfn_bdist
        lda @nfn_best
        bra @nfn_exit
@nfn_px ds 2
@nfn_py ds 2
@nfn_best ds 2
@nfn_bdist ds 2
@nfn_cnt ds 2
@nfn_idx ds 2
@nfn_off ds 2
@nfn_nx ds 2
@nfn_ny ds 2
@nfn_dx ds 2
@nfn_max ds 2
@nfn_min ds 2
@nfn_exit
        MEND

;-----------------------------------------------------------
; _NPCInteract - Try to interact with nearest NPC
;
; INPUT:
;   &mgr = manager structure
;   A = player X
;   X = player Y
;
; OUTPUT:
;   A = NPC def index ($FFFF if none in range)
;-----------------------------------------------------------
        MACRO
&lab    _NPCInteract &mgr
&lab    sta @ni_px
        stx @ni_py
        ; Find nearest
        _NPCFindNearest &mgr
        cmp #$FFFF
        beq @ni_none
        sta @ni_inst
        ; Check range
        cpx &mgr+NPCMGR_RANGE
        bcs @ni_none
        ; Get definition
        lda @ni_inst
        asl a
        asl a
        asl a
        asl a
        tay
        lda [&mgr+NPCMGR_INSTS],y
        sta @ni_def
        ; Set NPC to talking state
        tya
        clc
        adc #NPCINST_STATE
        tay
        lda #NPCST_TALKING
        sta [&mgr+NPCMGR_INSTS],y
        ; Call callback
        lda &mgr+NPCMGR_INTCB+2
        ora &mgr+NPCMGR_INTCB
        beq @ni_ret
        ldx @ni_inst
        lda @ni_def
        jsr @ni_cb
        bra @ni_ret
@ni_cb  jml [&mgr+NPCMGR_INTCB]
@ni_ret
        lda @ni_def
        bra @ni_done
@ni_none
        lda #$FFFF
@ni_done
        bra @ni_exit
@ni_px  ds 2
@ni_py  ds 2
@ni_inst ds 2
@ni_def ds 2
@ni_exit
        MEND

;-----------------------------------------------------------
; _NPCSetCallback - Set interaction callback
;
; INPUT:
;   &mgr = manager structure
;   &callback = callback (A=def index, X=instance)
;-----------------------------------------------------------
        MACRO
&lab    _NPCSetCallback &mgr,&callback
&lab    lda #<&callback
        sta &mgr+NPCMGR_INTCB
        lda #>&callback
        sta &mgr+NPCMGR_INTCB+2
        MEND

;-----------------------------------------------------------
; _NPCGetPos - Get NPC instance position
;
; INPUT:
;   &mgr = manager structure
;   A = instance index
;
; OUTPUT:
;   A = X position
;   X = Y position
;-----------------------------------------------------------
        MACRO
&lab    _NPCGetPos &mgr
&lab    asl a
        asl a
        asl a
        asl a
        adc #NPCINST_X
        tay
        lda [&mgr+NPCMGR_INSTS],y
        sta @ngp_x
        iny
        iny
        lda [&mgr+NPCMGR_INSTS],y
        tax
        lda @ngp_x
        bra @ngp_exit
@ngp_x  ds 2
@ngp_exit
        MEND

;-----------------------------------------------------------
; _NPCSetPos - Set NPC instance position
;
; INPUT:
;   &mgr = manager structure
;   &inst = instance index
;   A = X position
;   X = Y position
;-----------------------------------------------------------
        MACRO
&lab    _NPCSetPos &mgr,&inst
&lab    sta @nsp2_x
        stx @nsp2_y
        lda #&inst
        asl a
        asl a
        asl a
        asl a
        adc #NPCINST_X
        tay
        lda @nsp2_x
        sta [&mgr+NPCMGR_INSTS],y
        iny
        iny
        lda @nsp2_y
        sta [&mgr+NPCMGR_INSTS],y
        bra @nsp2_exit
@nsp2_x ds 2
@nsp2_y ds 2
@nsp2_exit
        MEND


