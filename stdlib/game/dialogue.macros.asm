;-----------------------------------------------------------
; dialogue.macros.asm - Dialogue Tree System
; Part of the Rosetta Standard Library
;
; Provides branching dialogue:
; - Dialogue nodes with text
; - Player choices
; - Conditions/requirements
; - Variable effects
;-----------------------------------------------------------

;-----------------------------------------------------------
; DIALOGUE CHOICE STRUCTURE
;
;   +0: Text ID (word)
;   +2: Next node ID (word)
;   +4: Condition type (word)
;   +6: Condition value (word)
;   +8: Effect type (word)
;  +10: Effect value (word)
;  +12: Flags (word)
;-----------------------------------------------------------

DCHOICE_TEXT    equ 0
DCHOICE_NEXT    equ 2
DCHOICE_CTYPE   equ 4
DCHOICE_CVAL    equ 6
DCHOICE_ETYPE   equ 8
DCHOICE_EVAL    equ 10
DCHOICE_FLAGS   equ 12
DCHOICE_SIZE    equ 14

; Condition types
DCOND_NONE      equ 0           ; Always available
DCOND_ITEM      equ 1           ; Has item
DCOND_GOLD      equ 2           ; Has gold amount
DCOND_FLAG      equ 3           ; Flag is set
DCOND_REP       equ 4           ; Reputation >= value
DCOND_STAT      equ 5           ; Stat >= value

; Effect types
DEFF_NONE       equ 0
DEFF_ITEM       equ 1           ; Give item
DEFF_GOLD       equ 2           ; Give/take gold
DEFF_FLAG       equ 3           ; Set flag
DEFF_REP        equ 4           ; Modify reputation
DEFF_QUEST      equ 5           ; Start quest

; Choice flags
DCHOICEF_AVAIL  equ $0001       ; Currently available
DCHOICEF_SEEN   equ $0002       ; Already chosen before
DCHOICEF_HIDDEN equ $0004       ; Hidden until condition met

;-----------------------------------------------------------
; DIALOGUE NODE STRUCTURE
;
;   +0: Node ID (word)
;   +2: Speaker ID (word)
;   +4: Text ID (word)
;   +6: Choices pointer (long)
;  +10: Choice count (word)
;  +12: Flags (word)
;-----------------------------------------------------------

DNODE_ID        equ 0
DNODE_SPEAKER   equ 2
DNODE_TEXT      equ 4
DNODE_CHOICES   equ 6
DNODE_CHOICECNT equ 10
DNODE_FLAGS     equ 12
DNODE_SIZE      equ 14

; Node flags
DNODEF_VISITED  equ $0001       ; Node has been visited
DNODEF_END      equ $0002       ; End of conversation

;-----------------------------------------------------------
; DIALOGUE MANAGER STRUCTURE
;
;   +0: Nodes pointer (long)
;   +4: Node count (word)
;   +6: Current node (word)
;   +8: State (word)
;  +10: Choice selected (word)
;  +12: Condition callback (long)
;  +16: Effect callback (long)
;  +20: Text callback (long)
;-----------------------------------------------------------

DLGMGR_NODES    equ 0
DLGMGR_COUNT    equ 4
DLGMGR_CURRENT  equ 6
DLGMGR_STATE    equ 8
DLGMGR_CHOICE   equ 10
DLGMGR_CONDCB   equ 12
DLGMGR_EFFCB    equ 16
DLGMGR_TEXTCB   equ 20
DLGMGR_SIZE     equ 24

; Dialogue states
DLGST_INACTIVE  equ 0
DLGST_SHOWING   equ 1           ; Showing text
DLGST_CHOICES   equ 2           ; Waiting for choice
DLGST_EFFECT    equ 3           ; Processing effect
DLGST_COMPLETE  equ 4           ; Conversation done

;-----------------------------------------------------------
; _DialogueMgrInit - Initialize dialogue manager
;
; INPUT:
;   &mgr = manager structure
;   &nodes = dialogue nodes
;   &count = number of nodes
;-----------------------------------------------------------
        MACRO
&lab    _DialogueMgrInit &mgr,&nodes,&count
&lab    lda #<&nodes
        sta &mgr+DLGMGR_NODES
        lda #>&nodes
        sta &mgr+DLGMGR_NODES+2
        lda #&count
        sta &mgr+DLGMGR_COUNT
        lda #$FFFF
        sta &mgr+DLGMGR_CURRENT
        lda #DLGST_INACTIVE
        sta &mgr+DLGMGR_STATE
        lda #$FFFF
        sta &mgr+DLGMGR_CHOICE
        stz &mgr+DLGMGR_CONDCB
        stz &mgr+DLGMGR_CONDCB+2
        stz &mgr+DLGMGR_EFFCB
        stz &mgr+DLGMGR_EFFCB+2
        stz &mgr+DLGMGR_TEXTCB
        stz &mgr+DLGMGR_TEXTCB+2
        MEND

;-----------------------------------------------------------
; _DialogueSetCallbacks - Set dialogue callbacks
;
; INPUT:
;   &mgr = manager structure
;   &condcb = condition check (A=type, X=value, ret Z=met)
;   &effcb = effect callback (A=type, X=value)
;   &textcb = text display callback (A=text ID, X=speaker)
;-----------------------------------------------------------
        MACRO
&lab    _DialogueSetCallbacks &mgr,&condcb,&effcb,&textcb
&lab    lda #<&condcb
        sta &mgr+DLGMGR_CONDCB
        lda #>&condcb
        sta &mgr+DLGMGR_CONDCB+2
        lda #<&effcb
        sta &mgr+DLGMGR_EFFCB
        lda #>&effcb
        sta &mgr+DLGMGR_EFFCB+2
        lda #<&textcb
        sta &mgr+DLGMGR_TEXTCB
        lda #>&textcb
        sta &mgr+DLGMGR_TEXTCB+2
        MEND

;-----------------------------------------------------------
; _DialogueStart - Start dialogue from node
;
; INPUT:
;   &mgr = manager structure
;   A = starting node ID
;-----------------------------------------------------------
        MACRO
&lab    _DialogueStart &mgr
&lab    sta @ds_nodeid
        ; Find node by ID
        lda &mgr+DLGMGR_COUNT
        sta @ds_cnt
        stz @ds_idx
        ldy #0
@ds_find
        sty @ds_off
        lda [&mgr+DLGMGR_NODES],y
        cmp @ds_nodeid
        beq @ds_found
        inc @ds_idx
        tya
        clc
        adc #DNODE_SIZE
        tay
        dec @ds_cnt
        bne @ds_find
        ; Node not found
        bra @ds_done
@ds_found
        lda @ds_idx
        sta &mgr+DLGMGR_CURRENT
        ; Mark visited
        ldy @ds_off
        tya
        clc
        adc #DNODE_FLAGS
        tay
        lda [&mgr+DLGMGR_NODES],y
        ora #DNODEF_VISITED
        sta [&mgr+DLGMGR_NODES],y
        ; Show text
        ldy @ds_off
        iny
        iny
        lda [&mgr+DLGMGR_NODES],y       ; Speaker
        sta @ds_speaker
        iny
        iny
        lda [&mgr+DLGMGR_NODES],y       ; Text
        sta @ds_text
        ; Call text callback
        lda &mgr+DLGMGR_TEXTCB+2
        ora &mgr+DLGMGR_TEXTCB
        beq @ds_setstate
        ldx @ds_speaker
        lda @ds_text
        jsr @ds_tcb
@ds_setstate
        lda #DLGST_SHOWING
        sta &mgr+DLGMGR_STATE
@ds_done
        bra @ds_exit
@ds_tcb jml [&mgr+DLGMGR_TEXTCB]
@ds_nodeid ds 2
@ds_cnt ds 2
@ds_idx ds 2
@ds_off ds 2
@ds_speaker ds 2
@ds_text ds 2
@ds_exit
        MEND

;-----------------------------------------------------------
; _DialogueAdvance - Advance to choices or next node
;
; INPUT:
;   &mgr = manager structure
;
; Call when player advances past text.
;-----------------------------------------------------------
        MACRO
&lab    _DialogueAdvance &mgr
&lab    lda &mgr+DLGMGR_STATE
        cmp #DLGST_SHOWING
        bne @da_done
        ; Get current node
        lda &mgr+DLGMGR_CURRENT
        asl a                   ; *2
        sta @da_off
        asl a                   ; *4
        sta @da_t
        asl a                   ; *8
        clc
        adc @da_t               ; *12
        adc @da_off             ; *14 = DNODE_SIZE
        sta @da_noff
        ; Check if end node
        clc
        adc #DNODE_FLAGS
        tay
        lda [&mgr+DLGMGR_NODES],y
        and #DNODEF_END
        bne @da_end
        ; Check choice count
        ldy @da_noff
        tya
        clc
        adc #DNODE_CHOICECNT
        tay
        lda [&mgr+DLGMGR_NODES],y
        beq @da_end             ; No choices = end
        cmp #1
        beq @da_auto            ; Single choice = auto advance
        ; Multiple choices - show them
        lda #DLGST_CHOICES
        sta &mgr+DLGMGR_STATE
        bra @da_done
@da_auto
        ; Auto-select single choice
        lda #0
        sta &mgr+DLGMGR_CHOICE
        _DialogueSelectChoice &mgr
        bra @da_done
@da_end
        lda #DLGST_COMPLETE
        sta &mgr+DLGMGR_STATE
@da_done
        bra @da_exit
@da_off ds 2
@da_t   ds 2
@da_noff ds 2
@da_exit
        MEND

;-----------------------------------------------------------
; _DialogueSelectChoice - Select a dialogue choice
;
; INPUT:
;   &mgr = manager structure
;   A = choice index
;-----------------------------------------------------------
        MACRO
&lab    _DialogueSelectChoice &mgr
&lab    sta @dsc_idx
        ; Get current node's choices
        lda &mgr+DLGMGR_CURRENT
        asl a
        sta @dsc_off
        asl a
        sta @dsc_t
        asl a
        clc
        adc @dsc_t
        adc @dsc_off
        adc #DNODE_CHOICES
        tay
        lda [&mgr+DLGMGR_NODES],y
        sta @dsc_cptr
        iny
        iny
        lda [&mgr+DLGMGR_NODES],y
        sta @dsc_cptr+2
        ; Calculate choice offset
        lda @dsc_idx
        asl a                   ; *2
        sta @dsc_off
        asl a                   ; *4
        sta @dsc_t
        asl a                   ; *8
        clc
        adc @dsc_t              ; *12
        adc @dsc_off            ; *14 = DCHOICE_SIZE
        tay
        ; Apply effect
        tya
        clc
        adc #DCHOICE_ETYPE
        tay
        lda [@dsc_cptr],y
        sta @dsc_etype
        iny
        iny
        lda [@dsc_cptr],y
        sta @dsc_eval
        lda @dsc_etype
        beq @dsc_noeff
        ; Call effect callback
        lda &mgr+DLGMGR_EFFCB+2
        ora &mgr+DLGMGR_EFFCB
        beq @dsc_noeff
        ldx @dsc_eval
        lda @dsc_etype
        jsr @dsc_ecb
@dsc_noeff
        ; Get next node
        lda @dsc_idx
        asl a
        sta @dsc_off
        asl a
        sta @dsc_t
        asl a
        clc
        adc @dsc_t
        adc @dsc_off
        adc #DCHOICE_NEXT
        tay
        lda [@dsc_cptr],y
        cmp #$FFFF
        beq @dsc_end
        ; Go to next node
        _DialogueStart &mgr
        bra @dsc_done
@dsc_ecb
        jml [&mgr+DLGMGR_EFFCB]
@dsc_end
        lda #DLGST_COMPLETE
        sta &mgr+DLGMGR_STATE
@dsc_done
        bra @dsc_exit
@dsc_idx ds 2
@dsc_off ds 2
@dsc_t  ds 2
@dsc_cptr ds 4
@dsc_etype ds 2
@dsc_eval ds 2
@dsc_exit
        MEND

;-----------------------------------------------------------
; _DialogueGetChoiceCount - Get number of available choices
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = number of choices
;-----------------------------------------------------------
        MACRO
&lab    _DialogueGetChoiceCount &mgr
&lab    lda &mgr+DLGMGR_CURRENT
        cmp #$FFFF
        beq @dgcc_none
        asl a
        sta @dgcc_off
        asl a
        sta @dgcc_t
        asl a
        clc
        adc @dgcc_t
        adc @dgcc_off
        adc #DNODE_CHOICECNT
        tay
        lda [&mgr+DLGMGR_NODES],y
        bra @dgcc_done
@dgcc_none
        lda #0
@dgcc_done
        bra @dgcc_exit
@dgcc_off ds 2
@dgcc_t ds 2
@dgcc_exit
        MEND

;-----------------------------------------------------------
; _DialogueIsActive - Check if dialogue is active
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   Z = clear if active
;-----------------------------------------------------------
        MACRO
&lab    _DialogueIsActive &mgr
&lab    lda &mgr+DLGMGR_STATE
        cmp #DLGST_INACTIVE
        beq @dia_no
        cmp #DLGST_COMPLETE
        beq @dia_no
        lda #1
        bra @dia_done
@dia_no lda #0
@dia_done
        MEND

;-----------------------------------------------------------
; _DialogueEnd - End dialogue
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _DialogueEnd &mgr
&lab    lda #DLGST_INACTIVE
        sta &mgr+DLGMGR_STATE
        lda #$FFFF
        sta &mgr+DLGMGR_CURRENT
        MEND


