;-----------------------------------------------------------
; interact.macros.asm - World Interaction System
; Part of the Rosetta Standard Library
;
; Provides object interaction:
; - Interactable objects (chests, doors, switches)
; - Proximity detection
; - Interaction callbacks
; - State management
;-----------------------------------------------------------

;-----------------------------------------------------------
; INTERACTABLE STRUCTURE
;
;   +0: ID (word)
;   +2: X position (word)
;   +4: Y position (word)
;   +6: Width (word, interaction zone)
;   +8: Height (word)
;  +10: Type (word)
;  +12: State (word)
;  +14: Data (word, type-specific)
;  +16: Flags (word)
;-----------------------------------------------------------

INTER_ID        equ 0
INTER_X         equ 2
INTER_Y         equ 4
INTER_W         equ 6
INTER_H         equ 8
INTER_TYPE      equ 10
INTER_STATE     equ 12
INTER_DATA      equ 14
INTER_FLAGS     equ 16
INTER_SIZE      equ 18

; Interactable types
INTERT_CHEST    equ 0           ; Container
INTERT_DOOR     equ 1           ; Door/gate
INTERT_SWITCH   equ 2           ; Switch/lever
INTERT_NPC      equ 3           ; Talk to NPC
INTERT_SIGN     equ 4           ; Readable sign
INTERT_ITEM     equ 5           ; Pickup item
INTERT_PORTAL   equ 6           ; Teleport
INTERT_SAVE     equ 7           ; Save point
INTERT_CUSTOM   equ 8           ; Custom

; Interactable states
INTERS_READY    equ 0           ; Ready to interact
INTERS_ACTIVE   equ 1           ; Being interacted
INTERS_USED     equ 2           ; Already used (chest opened)
INTERS_LOCKED   equ 3           ; Locked (needs key)
INTERS_DISABLED equ 4           ; Temporarily disabled

; Interactable flags
INTERF_ACTIVE   equ $0001
INTERF_VISIBLE  equ $0002       ; Shows prompt when near
INTERF_ONESHOT  equ $0004       ; Only usable once
INTERF_INRANGE  equ $0008       ; Player in range (runtime)
INTERF_REQUIRE  equ $0010       ; Requires item

;-----------------------------------------------------------
; INTERACTION MANAGER STRUCTURE
;
;   +0: Objects pointer (long)
;   +4: Max objects (word)
;   +6: Active count (word)
;   +8: Player X (word)
;  +10: Player Y (word)
;  +12: Nearest (word, index)
;  +14: Interact range (word)
;  +16: Interact callback (long)
;-----------------------------------------------------------

INTERMGR_OBJS   equ 0
INTERMGR_MAX    equ 4
INTERMGR_COUNT  equ 6
INTERMGR_PX     equ 8
INTERMGR_PY     equ 10
INTERMGR_NEAR   equ 12
INTERMGR_RANGE  equ 14
INTERMGR_CALLBACK equ 16
INTERMGR_SIZE   equ 20

;-----------------------------------------------------------
; _InteractMgrInit - Initialize interaction manager
;
; INPUT:
;   &mgr = manager structure
;   &objs = interactable array
;   &max = maximum objects
;   &range = interaction range
;-----------------------------------------------------------
        MACRO
&lab    _InteractMgrInit &mgr,&objs,&max,&range
&lab    lda #<&objs
        sta &mgr+INTERMGR_OBJS
        lda #>&objs
        sta &mgr+INTERMGR_OBJS+2
        lda #&max
        sta &mgr+INTERMGR_MAX
        stz &mgr+INTERMGR_COUNT
        stz &mgr+INTERMGR_PX
        stz &mgr+INTERMGR_PY
        lda #$FFFF
        sta &mgr+INTERMGR_NEAR
        lda #&range
        sta &mgr+INTERMGR_RANGE
        stz &mgr+INTERMGR_CALLBACK
        stz &mgr+INTERMGR_CALLBACK+2
        ; Clear objects
        lda #&max
        sta @imi_cnt
        ldy #INTER_FLAGS
@imi_loop
        lda #0
        sta [&mgr+INTERMGR_OBJS],y
        tya
        clc
        adc #INTER_SIZE
        tay
        dec @imi_cnt
        bne @imi_loop
        bra @imi_exit
@imi_cnt ds 2
@imi_exit
        MEND

;-----------------------------------------------------------
; _InteractAdd - Add an interactable object
;
; INPUT:
;   &mgr = manager structure
;   A = ID
;   X = X position
;   Y = Y position
;
; OUTPUT:
;   A = object index ($FFFF if full)
;-----------------------------------------------------------
        MACRO
&lab    _InteractAdd &mgr
&lab    sta @ia_id
        stx @ia_x
        sty @ia_y
        ; Find empty slot
        lda &mgr+INTERMGR_MAX
        sta @ia_cnt
        ldy #0
        ldx #0
@ia_find
        sty @ia_off
        stx @ia_idx
        tya
        clc
        adc #INTER_FLAGS
        tay
        lda [&mgr+INTERMGR_OBJS],y
        and #INTERF_ACTIVE
        beq @ia_found
        ldy @ia_off
        tya
        clc
        adc #INTER_SIZE
        tay
        ldx @ia_idx
        inx
        dec @ia_cnt
        bne @ia_find
        lda #$FFFF
        bra @ia_done
@ia_found
        ldy @ia_off
        lda @ia_id
        sta [&mgr+INTERMGR_OBJS],y
        iny
        iny
        lda @ia_x
        sta [&mgr+INTERMGR_OBJS],y
        iny
        iny
        lda @ia_y
        sta [&mgr+INTERMGR_OBJS],y
        iny
        iny
        lda #16                         ; Default width
        sta [&mgr+INTERMGR_OBJS],y
        iny
        iny
        lda #16                         ; Default height
        sta [&mgr+INTERMGR_OBJS],y
        iny
        iny
        lda #INTERT_CUSTOM
        sta [&mgr+INTERMGR_OBJS],y
        iny
        iny
        lda #INTERS_READY
        sta [&mgr+INTERMGR_OBJS],y
        iny
        iny
        lda #0
        sta [&mgr+INTERMGR_OBJS],y
        iny
        iny
        lda #INTERF_ACTIVE|INTERF_VISIBLE
        sta [&mgr+INTERMGR_OBJS],y
        inc &mgr+INTERMGR_COUNT
        lda @ia_idx
@ia_done
        bra @ia_exit
@ia_id  ds 2
@ia_x   ds 2
@ia_y   ds 2
@ia_cnt ds 2
@ia_off ds 2
@ia_idx ds 2
@ia_exit
        MEND

;-----------------------------------------------------------
; _InteractSetType - Set object type and size
;
; INPUT:
;   &mgr = manager structure
;   A = object index
;   X = type
;   Y = width/height (high byte=h, low byte=w)
;-----------------------------------------------------------
        MACRO
&lab    _InteractSetType &mgr
&lab    sta @ist_idx
        stx @ist_type
        sty @ist_size
        ; Get offset
        lda @ist_idx
        asl a                   ; *2
        sta @ist_off
        asl a                   ; *4
        sta @ist_t
        asl a                   ; *8
        asl a                   ; *16
        clc
        adc @ist_off            ; *18
        tay
        ; Set width
        tya
        clc
        adc #INTER_W
        tay
        lda @ist_size
        and #$00FF
        sta [&mgr+INTERMGR_OBJS],y
        iny
        iny
        lda @ist_size
        xba
        and #$00FF
        sta [&mgr+INTERMGR_OBJS],y
        iny
        iny
        lda @ist_type
        sta [&mgr+INTERMGR_OBJS],y
        bra @ist_exit
@ist_idx ds 2
@ist_type ds 2
@ist_size ds 2
@ist_off ds 2
@ist_t  ds 2
@ist_exit
        MEND

;-----------------------------------------------------------
; _InteractSetCallback - Set interaction callback
;
; INPUT:
;   &mgr = manager structure
;   &callback = callback (A=index, X=type, Y=state)
;-----------------------------------------------------------
        MACRO
&lab    _InteractSetCallback &mgr,&callback
&lab    lda #<&callback
        sta &mgr+INTERMGR_CALLBACK
        lda #>&callback
        sta &mgr+INTERMGR_CALLBACK+2
        MEND

;-----------------------------------------------------------
; _InteractSetPlayerPos - Update player position
;
; INPUT:
;   &mgr = manager structure
;   A = X position
;   X = Y position
;-----------------------------------------------------------
        MACRO
&lab    _InteractSetPlayerPos &mgr
&lab    sta &mgr+INTERMGR_PX
        stx &mgr+INTERMGR_PY
        MEND

;-----------------------------------------------------------
; _InteractUpdate - Update interaction system
;
; INPUT:
;   &mgr = manager structure
;
; Finds nearest interactable. Call once per frame.
;
; OUTPUT:
;   A = nearest object index ($FFFF if none)
;-----------------------------------------------------------
        MACRO
&lab    _InteractUpdate &mgr
&lab    lda #$FFFF
        sta @iu_best
        sta @iu_dist
        lda &mgr+INTERMGR_MAX
        sta @iu_cnt
        ldy #0
        ldx #0
@iu_loop
        sty @iu_off
        stx @iu_idx
        ; Clear in-range flag
        tya
        clc
        adc #INTER_FLAGS
        tay
        lda [&mgr+INTERMGR_OBJS],y
        and #$FFFF-INTERF_INRANGE
        sta [&mgr+INTERMGR_OBJS],y
        ; Check active
        and #INTERF_ACTIVE
        beq @iu_next
        ; Check state (not used/disabled)
        ldy @iu_off
        tya
        clc
        adc #INTER_STATE
        tay
        lda [&mgr+INTERMGR_OBJS],y
        cmp #INTERS_USED
        beq @iu_next
        cmp #INTERS_DISABLED
        beq @iu_next
        ; Calculate distance
        ldy @iu_off
        iny
        iny
        lda [&mgr+INTERMGR_OBJS],y      ; X
        sec
        sbc &mgr+INTERMGR_PX
        bpl @iu_dxp
        eor #$FFFF
        inc a
@iu_dxp sta @iu_dx
        iny
        iny
        lda [&mgr+INTERMGR_OBJS],y      ; Y
        sec
        sbc &mgr+INTERMGR_PY
        bpl @iu_dyp
        eor #$FFFF
        inc a
@iu_dyp clc
        adc @iu_dx
        sta @iu_d
        ; Check range
        cmp &mgr+INTERMGR_RANGE
        bcs @iu_next
        ; In range - set flag
        ldy @iu_off
        tya
        clc
        adc #INTER_FLAGS
        tay
        lda [&mgr+INTERMGR_OBJS],y
        ora #INTERF_INRANGE
        sta [&mgr+INTERMGR_OBJS],y
        ; Check if nearest
        lda @iu_d
        cmp @iu_dist
        bcs @iu_next
        sta @iu_dist
        lda @iu_idx
        sta @iu_best
@iu_next
        ldy @iu_off
        tya
        clc
        adc #INTER_SIZE
        tay
        ldx @iu_idx
        inx
        dec @iu_cnt
        bne @iu_loop
        lda @iu_best
        sta &mgr+INTERMGR_NEAR
        bra @iu_exit
@iu_cnt ds 2
@iu_off ds 2
@iu_idx ds 2
@iu_dx  ds 2
@iu_d   ds 2
@iu_best ds 2
@iu_dist ds 2
@iu_exit
        MEND

;-----------------------------------------------------------
; _InteractTrigger - Trigger interaction with nearest
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   C = set if interaction occurred
;   A = object ID if interacted
;-----------------------------------------------------------
        MACRO
&lab    _InteractTrigger &mgr
&lab    lda &mgr+INTERMGR_NEAR
        cmp #$FFFF
        beq @it_fail
        sta @it_idx
        ; Get object offset
        asl a
        sta @it_off
        asl a
        sta @it_t
        asl a
        asl a
        clc
        adc @it_off
        sta @it_off
        ; Check state
        clc
        adc #INTER_STATE
        tay
        lda [&mgr+INTERMGR_OBJS],y
        cmp #INTERS_LOCKED
        beq @it_fail
        cmp #INTERS_READY
        bne @it_fail
        ; Set to active
        lda #INTERS_ACTIVE
        sta [&mgr+INTERMGR_OBJS],y
        ; Get type and ID
        ldy @it_off
        lda [&mgr+INTERMGR_OBJS],y      ; ID
        sta @it_id
        tya
        clc
        adc #INTER_TYPE
        tay
        lda [&mgr+INTERMGR_OBJS],y
        sta @it_type
        ; Call callback
        lda &mgr+INTERMGR_CALLBACK+2
        ora &mgr+INTERMGR_CALLBACK
        beq @it_done
        ldx @it_type
        ldy #INTERS_ACTIVE
        lda @it_idx
        jsr @it_cb
        bra @it_done
@it_cb  jml [&mgr+INTERMGR_CALLBACK]
@it_fail
        clc
        bra @it_exit
@it_done
        ; Check if oneshot
        ldy @it_off
        tya
        clc
        adc #INTER_FLAGS
        tay
        lda [&mgr+INTERMGR_OBJS],y
        and #INTERF_ONESHOT
        beq @it_reset
        ; Mark as used
        ldy @it_off
        tya
        clc
        adc #INTER_STATE
        tay
        lda #INTERS_USED
        sta [&mgr+INTERMGR_OBJS],y
        bra @it_ok
@it_reset
        ; Reset to ready
        ldy @it_off
        tya
        clc
        adc #INTER_STATE
        tay
        lda #INTERS_READY
        sta [&mgr+INTERMGR_OBJS],y
@it_ok
        lda @it_id
        sec
@it_exit
        bra @it_end
@it_idx ds 2
@it_off ds 2
@it_t   ds 2
@it_id  ds 2
@it_type ds 2
@it_end
        MEND

;-----------------------------------------------------------
; _InteractSetState - Set object state
;
; INPUT:
;   &mgr = manager structure
;   A = object index
;   X = new state
;-----------------------------------------------------------
        MACRO
&lab    _InteractSetState &mgr
&lab    sta @iss_idx
        stx @iss_state
        lda @iss_idx
        asl a
        sta @iss_off
        asl a
        sta @iss_t
        asl a
        asl a
        clc
        adc @iss_off
        clc
        adc #INTER_STATE
        tay
        lda @iss_state
        sta [&mgr+INTERMGR_OBJS],y
        bra @iss_exit
@iss_idx ds 2
@iss_state ds 2
@iss_off ds 2
@iss_t  ds 2
@iss_exit
        MEND

;-----------------------------------------------------------
; _InteractGetNearest - Get nearest interactable info
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = type ($FFFF if none)
;   X = state
;   Y = data
;-----------------------------------------------------------
        MACRO
&lab    _InteractGetNearest &mgr
&lab    lda &mgr+INTERMGR_NEAR
        cmp #$FFFF
        beq @ign_none
        asl a
        sta @ign_off
        asl a
        sta @ign_t
        asl a
        asl a
        clc
        adc @ign_off
        clc
        adc #INTER_TYPE
        tay
        lda [&mgr+INTERMGR_OBJS],y
        sta @ign_type
        iny
        iny
        lda [&mgr+INTERMGR_OBJS],y
        sta @ign_state
        iny
        iny
        lda [&mgr+INTERMGR_OBJS],y
        tay
        ldx @ign_state
        lda @ign_type
        bra @ign_done
@ign_none
        ldx #0
        ldy #0
@ign_done
        bra @ign_exit
@ign_off ds 2
@ign_t  ds 2
@ign_type ds 2
@ign_state ds 2
@ign_exit
        MEND

;-----------------------------------------------------------
; _InteractRemove - Remove an interactable
;
; INPUT:
;   &mgr = manager structure
;   A = object index
;-----------------------------------------------------------
        MACRO
&lab    _InteractRemove &mgr
&lab    asl a
        sta @ir_off
        asl a
        sta @ir_t
        asl a
        asl a
        clc
        adc @ir_off
        clc
        adc #INTER_FLAGS
        tay
        lda #0
        sta [&mgr+INTERMGR_OBJS],y
        dec &mgr+INTERMGR_COUNT
        bra @ir_exit
@ir_off ds 2
@ir_t   ds 2
@ir_exit
        MEND



