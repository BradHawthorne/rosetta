;-----------------------------------------------------------
; btree.macros.asm - Behavior Tree System
; Part of the Rosetta Standard Library
;
; Provides behavior tree AI:
; - Composite nodes (sequence, selector)
; - Decorator nodes (inverter, repeater)
; - Leaf nodes (action, condition)
; - Tree execution and state tracking
;-----------------------------------------------------------

;-----------------------------------------------------------
; NODE RESULT VALUES
;-----------------------------------------------------------

BTREE_SUCCESS   equ 0
BTREE_FAILURE   equ 1
BTREE_RUNNING   equ 2

;-----------------------------------------------------------
; NODE TYPE VALUES
;-----------------------------------------------------------

BTNODE_SEQUENCE equ 0           ; Run children until failure
BTNODE_SELECTOR equ 1           ; Run children until success
BTNODE_INVERTER equ 2           ; Invert child result
BTNODE_REPEATER equ 3           ; Repeat child N times
BTNODE_SUCCEEDER equ 4          ; Always return success
BTNODE_FAILER   equ 5           ; Always return failure
BTNODE_ACTION   equ 6           ; Call action callback
BTNODE_CONDITION equ 7          ; Call condition callback

;-----------------------------------------------------------
; BEHAVIOR TREE NODE STRUCTURE
;
;   +0: Type (word)
;   +2: Parent index (word, $FFFF=root)
;   +4: First child index (word, $FFFF=none)
;   +6: Next sibling index (word, $FFFF=none)
;   +8: Callback (long, for action/condition)
;  +12: Data (word, e.g. repeat count)
;  +14: Current state (word)
;  +16: Child progress (word, for composites)
;-----------------------------------------------------------

BTNODE_TYPE     equ 0
BTNODE_PARENT   equ 2
BTNODE_CHILD    equ 4
BTNODE_SIBLING  equ 6
BTNODE_CALLBACK equ 8
BTNODE_DATA     equ 12
BTNODE_STATE    equ 14
BTNODE_PROGRESS equ 16
BTNODE_SIZE     equ 18

;-----------------------------------------------------------
; BEHAVIOR TREE STRUCTURE
;
;   +0: Nodes pointer (long)
;   +4: Max nodes (word)
;   +6: Node count (word)
;   +8: Root index (word)
;  +10: Current node (word, for running)
;  +12: Entity data (long, passed to callbacks)
;  +16: Flags (word)
;-----------------------------------------------------------

BTREE_NODES     equ 0
BTREE_MAXNODES  equ 4
BTREE_COUNT     equ 6
BTREE_ROOT      equ 8
BTREE_CURRENT   equ 10
BTREE_ENTITY    equ 12
BTREE_FLAGS     equ 16
BTREE_MGRSIZE   equ 18

; Tree flags
BTREEF_ACTIVE   equ $0001
BTREEF_RUNNING  equ $0002

;-----------------------------------------------------------
; _BTreeInit - Initialize behavior tree
;
; INPUT:
;   &tree = tree structure
;   &nodes = node array
;   &maxnodes = maximum node count
;-----------------------------------------------------------
        MACRO
&lab    _BTreeInit &tree,&nodes,&maxnodes
&lab    lda #<&nodes
        sta &tree+BTREE_NODES
        lda #>&nodes
        sta &tree+BTREE_NODES+2
        lda #&maxnodes
        sta &tree+BTREE_MAXNODES
        stz &tree+BTREE_COUNT
        lda #$FFFF
        sta &tree+BTREE_ROOT
        sta &tree+BTREE_CURRENT
        stz &tree+BTREE_ENTITY
        stz &tree+BTREE_ENTITY+2
        lda #BTREEF_ACTIVE
        sta &tree+BTREE_FLAGS
        MEND

;-----------------------------------------------------------
; _BTreeSetEntity - Set entity data for callbacks
;
; INPUT:
;   &tree = tree structure
;   &entity = entity data (long)
;-----------------------------------------------------------
        MACRO
&lab    _BTreeSetEntity &tree,&entity
&lab    lda #<&entity
        sta &tree+BTREE_ENTITY
        lda #>&entity
        sta &tree+BTREE_ENTITY+2
        MEND

;-----------------------------------------------------------
; _BTreeAddNode - Add node to tree
;
; INPUT:
;   &tree = tree structure
;   A = node type
;   X = parent index ($FFFF for root)
;
; OUTPUT:
;   A = node index ($FFFF if full)
;-----------------------------------------------------------
        MACRO
&lab    _BTreeAddNode &tree
&lab    sta @ban_type
        stx @ban_parent
        ; Check capacity
        lda &tree+BTREE_COUNT
        cmp &tree+BTREE_MAXNODES
        bcs @ban_full
        ; Get new index
        sta @ban_idx
        ; Calculate offset
        asl a
        sta @ban_off
        asl a
        asl a
        asl a
        clc
        adc @ban_off            ; *18
        tay
        ; Initialize node
        lda @ban_type
        sta [&tree+BTREE_NODES],y
        iny
        iny
        lda @ban_parent
        sta [&tree+BTREE_NODES],y
        iny
        iny
        lda #$FFFF
        sta [&tree+BTREE_NODES],y   ; No children
        iny
        iny
        sta [&tree+BTREE_NODES],y   ; No siblings
        iny
        iny
        lda #0
        sta [&tree+BTREE_NODES],y   ; Callback low
        iny
        iny
        sta [&tree+BTREE_NODES],y   ; Callback high
        iny
        iny
        sta [&tree+BTREE_NODES],y   ; Data
        iny
        iny
        sta [&tree+BTREE_NODES],y   ; State
        iny
        iny
        sta [&tree+BTREE_NODES],y   ; Progress
        ; Link to parent
        lda @ban_parent
        cmp #$FFFF
        beq @ban_setroot
        ; Add as child/sibling
        asl a
        sta @ban_off
        asl a
        asl a
        asl a
        clc
        adc @ban_off
        clc
        adc #BTNODE_CHILD
        tay
        lda [&tree+BTREE_NODES],y
        cmp #$FFFF
        beq @ban_firstchild
        ; Find last sibling
        sta @ban_sib
@ban_findlast
        lda @ban_sib
        asl a
        sta @ban_off
        asl a
        asl a
        asl a
        clc
        adc @ban_off
        clc
        adc #BTNODE_SIBLING
        tay
        lda [&tree+BTREE_NODES],y
        cmp #$FFFF
        beq @ban_addsib
        sta @ban_sib
        bra @ban_findlast
@ban_addsib
        lda @ban_idx
        sta [&tree+BTREE_NODES],y
        bra @ban_inccount
@ban_firstchild
        lda @ban_idx
        sta [&tree+BTREE_NODES],y
        bra @ban_inccount
@ban_setroot
        lda @ban_idx
        sta &tree+BTREE_ROOT
@ban_inccount
        inc &tree+BTREE_COUNT
        lda @ban_idx
        bra @ban_done
@ban_full
        lda #$FFFF
@ban_done
        bra @ban_exit
@ban_type ds 2
@ban_parent ds 2
@ban_idx ds 2
@ban_off ds 2
@ban_sib ds 2
@ban_exit
        MEND

;-----------------------------------------------------------
; _BTreeSetCallback - Set node callback
;
; INPUT:
;   &tree = tree structure
;   A = node index
;   &callback = callback address (returns result in A)
;-----------------------------------------------------------
        MACRO
&lab    _BTreeSetCallback &tree,&callback
&lab    asl a
        sta @bsc_off
        asl a
        asl a
        asl a
        clc
        adc @bsc_off
        clc
        adc #BTNODE_CALLBACK
        tay
        lda #<&callback
        sta [&tree+BTREE_NODES],y
        iny
        iny
        lda #>&callback
        sta [&tree+BTREE_NODES],y
        bra @bsc_exit
@bsc_off ds 2
@bsc_exit
        MEND

;-----------------------------------------------------------
; _BTreeSetData - Set node data (e.g. repeat count)
;
; INPUT:
;   &tree = tree structure
;   A = node index
;   X = data value
;-----------------------------------------------------------
        MACRO
&lab    _BTreeSetData &tree
&lab    sta @bsd_idx
        stx @bsd_data
        asl a
        sta @bsd_off
        asl a
        asl a
        asl a
        clc
        adc @bsd_off
        clc
        adc #BTNODE_DATA
        tay
        lda @bsd_data
        sta [&tree+BTREE_NODES],y
        bra @bsd_exit
@bsd_idx ds 2
@bsd_data ds 2
@bsd_off ds 2
@bsd_exit
        MEND

;-----------------------------------------------------------
; _BTreeExecute - Execute tree once
;
; INPUT:
;   &tree = tree structure
;
; OUTPUT:
;   A = result (SUCCESS/FAILURE/RUNNING)
;-----------------------------------------------------------
        MACRO
&lab    _BTreeExecute &tree
&lab    ; Reset if not running
        lda &tree+BTREE_FLAGS
        and #BTREEF_RUNNING
        bne @bte_continue
        ; Reset all node states
        lda &tree+BTREE_COUNT
        sta @bte_cnt
        ldy #0
@bte_reset
        tya
        clc
        adc #BTNODE_STATE
        tax
        lda #0
        sta [&tree+BTREE_NODES],x
        txa
        sec
        sbc #BTNODE_STATE
        clc
        adc #BTNODE_PROGRESS
        tax
        sta [&tree+BTREE_NODES],x
        txa
        sec
        sbc #BTNODE_PROGRESS
        clc
        adc #BTNODE_SIZE
        tay
        dec @bte_cnt
        bne @bte_reset
        ; Start from root
        lda &tree+BTREE_ROOT
        sta &tree+BTREE_CURRENT
@bte_continue
        lda &tree+BTREE_ROOT
        cmp #$FFFF
        beq @bte_fail
        ; Execute from root
        jsr @bte_exec
        sta @bte_result
        cmp #BTREE_RUNNING
        beq @bte_setrun
        lda &tree+BTREE_FLAGS
        and #$FFFF-BTREEF_RUNNING
        sta &tree+BTREE_FLAGS
        bra @bte_done
@bte_setrun
        lda &tree+BTREE_FLAGS
        ora #BTREEF_RUNNING
        sta &tree+BTREE_FLAGS
        bra @bte_done
@bte_fail
        lda #BTREE_FAILURE
        sta @bte_result
@bte_done
        lda @bte_result
        bra @bte_exit
@bte_exec
        ; Execute node in A, return result
        ; Recursive execution
        sta @bte_node
        asl a
        sta @bte_off
        asl a
        asl a
        asl a
        clc
        adc @bte_off
        sta @bte_off
        ; Get type
        tay
        lda [&tree+BTREE_NODES],y
        sta @bte_type
        ; Branch by type
        cmp #BTNODE_SEQUENCE
        beq @bte_sequence
        cmp #BTNODE_SELECTOR
        beq @bte_selector
        cmp #BTNODE_INVERTER
        beq @bte_inverter
        cmp #BTNODE_SUCCEEDER
        beq @bte_succeeder
        cmp #BTNODE_FAILER
        beq @bte_failer
        cmp #BTNODE_ACTION
        beq @bte_action
        cmp #BTNODE_CONDITION
        beq @bte_action         ; Same as action
        lda #BTREE_FAILURE
        rts
@bte_sequence
        ; Run children until one fails
        ldy @bte_off
        tya
        clc
        adc #BTNODE_CHILD
        tay
        lda [&tree+BTREE_NODES],y
        sta @bte_child
@bte_seqloop
        lda @bte_child
        cmp #$FFFF
        beq @bte_seqsuccess
        jsr @bte_exec
        cmp #BTREE_SUCCESS
        bne @bte_seqcheck
        ; Move to next child
        lda @bte_child
        asl a
        sta @bte_coff
        asl a
        asl a
        asl a
        clc
        adc @bte_coff
        clc
        adc #BTNODE_SIBLING
        tay
        lda [&tree+BTREE_NODES],y
        sta @bte_child
        bra @bte_seqloop
@bte_seqcheck
        ; Running or failure
        rts
@bte_seqsuccess
        lda #BTREE_SUCCESS
        rts
@bte_selector
        ; Run children until one succeeds
        ldy @bte_off
        tya
        clc
        adc #BTNODE_CHILD
        tay
        lda [&tree+BTREE_NODES],y
        sta @bte_child
@bte_selloop
        lda @bte_child
        cmp #$FFFF
        beq @bte_selfail
        jsr @bte_exec
        cmp #BTREE_FAILURE
        bne @bte_selcheck
        ; Move to next child
        lda @bte_child
        asl a
        sta @bte_coff
        asl a
        asl a
        asl a
        clc
        adc @bte_coff
        clc
        adc #BTNODE_SIBLING
        tay
        lda [&tree+BTREE_NODES],y
        sta @bte_child
        bra @bte_selloop
@bte_selcheck
        ; Running or success
        rts
@bte_selfail
        lda #BTREE_FAILURE
        rts
@bte_inverter
        ; Invert child result
        ldy @bte_off
        tya
        clc
        adc #BTNODE_CHILD
        tay
        lda [&tree+BTREE_NODES],y
        cmp #$FFFF
        beq @bte_invfail
        jsr @bte_exec
        cmp #BTREE_SUCCESS
        beq @bte_invtofail
        cmp #BTREE_FAILURE
        beq @bte_invtosucc
        rts                     ; Running stays running
@bte_invtofail
        lda #BTREE_FAILURE
        rts
@bte_invtosucc
        lda #BTREE_SUCCESS
        rts
@bte_invfail
        lda #BTREE_FAILURE
        rts
@bte_succeeder
        lda #BTREE_SUCCESS
        rts
@bte_failer
        lda #BTREE_FAILURE
        rts
@bte_action
        ; Call callback
        ldy @bte_off
        tya
        clc
        adc #BTNODE_CALLBACK
        tay
        lda [&tree+BTREE_NODES],y
        sta @bte_cblo
        iny
        iny
        lda [&tree+BTREE_NODES],y
        sta @bte_cbhi
        ora @bte_cblo
        beq @bte_actfail
        ; Load entity pointer
        ldx &tree+BTREE_ENTITY
        ldy &tree+BTREE_ENTITY+2
        lda @bte_node
        jsr @bte_call
        rts
@bte_actfail
        lda #BTREE_FAILURE
        rts
@bte_call
        jml [@bte_cblo]
@bte_exit
        bra @bte_end
@bte_cnt ds 2
@bte_result ds 2
@bte_node ds 2
@bte_off ds 2
@bte_type ds 2
@bte_child ds 2
@bte_coff ds 2
@bte_cblo ds 2
@bte_cbhi ds 2
@bte_end
        MEND

;-----------------------------------------------------------
; _BTreeReset - Reset tree state
;
; INPUT:
;   &tree = tree structure
;-----------------------------------------------------------
        MACRO
&lab    _BTreeReset &tree
&lab    lda &tree+BTREE_FLAGS
        and #$FFFF-BTREEF_RUNNING
        sta &tree+BTREE_FLAGS
        lda #$FFFF
        sta &tree+BTREE_CURRENT
        MEND

;-----------------------------------------------------------
; _BTreeIsRunning - Check if tree is running
;
; INPUT:
;   &tree = tree structure
;
; OUTPUT:
;   C = set if running
;-----------------------------------------------------------
        MACRO
&lab    _BTreeIsRunning &tree
&lab    lda &tree+BTREE_FLAGS
        and #BTREEF_RUNNING
        beq @bir_no
        sec
        bra @bir_done
@bir_no clc
@bir_done
        MEND




