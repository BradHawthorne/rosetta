;-----------------------------------------------------------
; checkpoint.macros.asm - Checkpoint System
; Part of the Rosetta Standard Library
;
; Provides save point management:
; - Position checkpoints
; - State snapshots
; - Respawn handling
; - Multiple checkpoint slots
;-----------------------------------------------------------

;-----------------------------------------------------------
; CHECKPOINT STRUCTURE
;
;   +0: Checkpoint ID (word)
;   +2: World X position (word)
;   +4: World Y position (word)
;   +6: Room/Level ID (word)
;   +8: Player health (word)
;  +10: Player state (word)
;  +12: Game flags snapshot (long, pointer)
;  +16: Timestamp (word, game time)
;  +18: Flags (word)
;-----------------------------------------------------------

CKPT_ID         equ 0
CKPT_X          equ 2
CKPT_Y          equ 4
CKPT_ROOM       equ 6
CKPT_HP         equ 8
CKPT_STATE      equ 10
CKPT_GAMEFLAGS  equ 12
CKPT_TIME       equ 16
CKPT_FLAGS      equ 18
CKPT_SIZE       equ 20

; Checkpoint flags
CKPTF_ACTIVE    equ $0001       ; Checkpoint is active
CKPTF_USED      equ $0002       ; Has been used once
CKPTF_ONESHOT   equ $0004       ; Can only be used once
CKPTF_AUTO      equ $0008       ; Auto-activate on touch

;-----------------------------------------------------------
; CHECKPOINT MANAGER STRUCTURE
;
;   +0: Checkpoint array pointer (long)
;   +4: Max checkpoints (word)
;   +6: Current checkpoint index (word, $FFFF=none)
;   +8: Respawn callback (long)
;  +12: Snapshot buffer (long, for game flags)
;  +16: Snapshot size (word)
;-----------------------------------------------------------

CKPTMGR_DATA    equ 0
CKPTMGR_MAX     equ 4
CKPTMGR_CURRENT equ 6
CKPTMGR_RESPAWN equ 8
CKPTMGR_SNAPBUF equ 12
CKPTMGR_SNAPSIZE equ 16
CKPTMGR_SIZE    equ 18

;-----------------------------------------------------------
; _CheckpointInit - Initialize a checkpoint
;
; INPUT:
;   &ckpt = checkpoint structure
;   &id = checkpoint ID
;   &x, &y = position
;   &room = room/level ID
;-----------------------------------------------------------
        MACRO
&lab    _CheckpointInit &ckpt,&id,&x,&y,&room
&lab    lda #&id
        sta &ckpt+CKPT_ID
        lda #&x
        sta &ckpt+CKPT_X
        lda #&y
        sta &ckpt+CKPT_Y
        lda #&room
        sta &ckpt+CKPT_ROOM
        stz &ckpt+CKPT_HP
        stz &ckpt+CKPT_STATE
        stz &ckpt+CKPT_GAMEFLAGS
        stz &ckpt+CKPT_GAMEFLAGS+2
        stz &ckpt+CKPT_TIME
        lda #CKPTF_AUTO
        sta &ckpt+CKPT_FLAGS
        MEND

;-----------------------------------------------------------
; _CheckpointMgrInit - Initialize checkpoint manager
;
; INPUT:
;   &mgr = manager structure
;   &data = checkpoint array
;   &max = max checkpoints
;   &snapbuf = snapshot buffer for game flags
;   &snapsize = size of snapshot buffer
;-----------------------------------------------------------
        MACRO
&lab    _CheckpointMgrInit &mgr,&data,&max,&snapbuf,&snapsize
&lab    lda #<&data
        sta &mgr+CKPTMGR_DATA
        lda #>&data
        sta &mgr+CKPTMGR_DATA+2
        lda #&max
        sta &mgr+CKPTMGR_MAX
        lda #$FFFF
        sta &mgr+CKPTMGR_CURRENT
        stz &mgr+CKPTMGR_RESPAWN
        stz &mgr+CKPTMGR_RESPAWN+2
        lda #<&snapbuf
        sta &mgr+CKPTMGR_SNAPBUF
        lda #>&snapbuf
        sta &mgr+CKPTMGR_SNAPBUF+2
        lda #&snapsize
        sta &mgr+CKPTMGR_SNAPSIZE
        MEND

;-----------------------------------------------------------
; _CheckpointSetRespawnCallback - Set respawn callback
;
; INPUT:
;   &mgr = manager structure
;   &callback = callback address (called on respawn)
;-----------------------------------------------------------
        MACRO
&lab    _CheckpointSetRespawnCallback &mgr,&callback
&lab    lda #<&callback
        sta &mgr+CKPTMGR_RESPAWN
        lda #>&callback
        sta &mgr+CKPTMGR_RESPAWN+2
        MEND

;-----------------------------------------------------------
; _CheckpointActivate - Activate/save to checkpoint
;
; INPUT:
;   &mgr = manager structure
;   A = checkpoint index
;   X = player health
;   Y = player state
;-----------------------------------------------------------
        MACRO
&lab    _CheckpointActivate &mgr
&lab    sta @ca_idx
        stx @ca_hp
        sty @ca_state
        ; Calculate offset
        lda @ca_idx
        asl a                   ; *2
        sta @ca_t
        asl a                   ; *4
        asl a                   ; *8
        asl a                   ; *16
        clc
        adc @ca_t               ; *18
        adc @ca_t               ; *20 = CKPT_SIZE
        tay
        sty @ca_off
        ; Check if oneshot and already used
        tya
        clc
        adc #CKPT_FLAGS
        tay
        lda [&mgr+CKPTMGR_DATA],y
        sta @ca_fl
        and #CKPTF_ONESHOT+CKPTF_USED
        cmp #CKPTF_ONESHOT+CKPTF_USED
        beq @ca_done            ; Already used oneshot
        ; Save player state
        ldy @ca_off
        tya
        clc
        adc #CKPT_HP
        tay
        lda @ca_hp
        sta [&mgr+CKPTMGR_DATA],y
        tya
        clc
        adc #CKPT_STATE-CKPT_HP
        tay
        lda @ca_state
        sta [&mgr+CKPTMGR_DATA],y
        ; Mark as active and used
        lda @ca_fl
        ora #CKPTF_ACTIVE+CKPTF_USED
        ldy @ca_off
        tya
        clc
        adc #CKPT_FLAGS
        tay
        sta [&mgr+CKPTMGR_DATA],y
        ; Set as current
        lda @ca_idx
        sta &mgr+CKPTMGR_CURRENT
@ca_done
        bra @ca_exit
@ca_idx ds 2
@ca_hp  ds 2
@ca_state ds 2
@ca_off ds 2
@ca_t   ds 2
@ca_fl  ds 2
@ca_exit
        MEND

;-----------------------------------------------------------
; _CheckpointRespawn - Respawn at current checkpoint
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = checkpoint X position ($FFFF if no checkpoint)
;   X = checkpoint Y position
;   Y = room ID
;-----------------------------------------------------------
        MACRO
&lab    _CheckpointRespawn &mgr
&lab    lda &mgr+CKPTMGR_CURRENT
        cmp #$FFFF
        beq @cr_none
        ; Calculate offset
        asl a
        sta @cr_t
        asl a
        asl a
        asl a
        clc
        adc @cr_t
        adc @cr_t
        tay
        sty @cr_off
        ; Get position
        lda [&mgr+CKPTMGR_DATA],y       ; ID (skip)
        iny
        iny
        lda [&mgr+CKPTMGR_DATA],y       ; X
        sta @cr_x
        iny
        iny
        lda [&mgr+CKPTMGR_DATA],y       ; Y
        sta @cr_y
        iny
        iny
        lda [&mgr+CKPTMGR_DATA],y       ; Room
        sta @cr_room
        ; Call respawn callback
        lda &mgr+CKPTMGR_RESPAWN+2
        ora &mgr+CKPTMGR_RESPAWN
        beq @cr_nocp
        jsr @cr_call
        bra @cr_ret
@cr_call
        jml [&mgr+CKPTMGR_RESPAWN]
@cr_nocp
@cr_ret
        ldy @cr_room
        ldx @cr_y
        lda @cr_x
        bra @cr_done
@cr_none
        lda #$FFFF
        ldx #$FFFF
        ldy #$FFFF
@cr_done
        bra @cr_exit
@cr_off ds 2
@cr_t   ds 2
@cr_x   ds 2
@cr_y   ds 2
@cr_room ds 2
@cr_exit
        MEND

;-----------------------------------------------------------
; _CheckpointGetSavedHP - Get saved health from checkpoint
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = saved HP (0 if no checkpoint)
;-----------------------------------------------------------
        MACRO
&lab    _CheckpointGetSavedHP &mgr
&lab    lda &mgr+CKPTMGR_CURRENT
        cmp #$FFFF
        beq @cgsh_none
        asl a
        sta @cgsh_t
        asl a
        asl a
        asl a
        clc
        adc @cgsh_t
        adc @cgsh_t
        clc
        adc #CKPT_HP
        tay
        lda [&mgr+CKPTMGR_DATA],y
        bra @cgsh_done
@cgsh_none
        lda #0
@cgsh_done
        bra @cgsh_exit
@cgsh_t ds 2
@cgsh_exit
        MEND

;-----------------------------------------------------------
; _CheckpointHasActive - Check if a checkpoint is active
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   Z = clear if checkpoint active
;-----------------------------------------------------------
        MACRO
&lab    _CheckpointHasActive &mgr
&lab    lda &mgr+CKPTMGR_CURRENT
        cmp #$FFFF
        MEND

;-----------------------------------------------------------
; _CheckpointClear - Clear current checkpoint
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _CheckpointClear &mgr
&lab    lda #$FFFF
        sta &mgr+CKPTMGR_CURRENT
        MEND

;-----------------------------------------------------------
; _CheckpointResetAll - Reset all checkpoints
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _CheckpointResetAll &mgr
&lab    stz @cra_idx
        stz @cra_off
@cra_lp lda @cra_idx
        cmp &mgr+CKPTMGR_MAX
        bcs @cra_done
        ; Clear flags (except auto)
        ldy @cra_off
        tya
        clc
        adc #CKPT_FLAGS
        tay
        lda [&mgr+CKPTMGR_DATA],y
        and #CKPTF_AUTO+CKPTF_ONESHOT
        sta [&mgr+CKPTMGR_DATA],y
        inc @cra_idx
        lda @cra_off
        clc
        adc #CKPT_SIZE
        sta @cra_off
        bra @cra_lp
@cra_done
        lda #$FFFF
        sta &mgr+CKPTMGR_CURRENT
        bra @cra_exit
@cra_idx ds 2
@cra_off ds 2
@cra_exit
        MEND

;-----------------------------------------------------------
; _CheckpointCheck - Check if player touches checkpoint
;
; INPUT:
;   &mgr = manager structure
;   A = player X
;   X = player Y
;   Y = current room
;
; OUTPUT:
;   A = checkpoint index if touched, $FFFF if none
;-----------------------------------------------------------
        MACRO
&lab    _CheckpointCheck &mgr
&lab    sta @cc_px
        stx @cc_py
        sty @cc_room
        stz @cc_idx
        stz @cc_off
@cc_lp  lda @cc_idx
        cmp &mgr+CKPTMGR_MAX
        bcs @cc_none
        ; Check room match
        ldy @cc_off
        tya
        clc
        adc #CKPT_ROOM
        tay
        lda [&mgr+CKPTMGR_DATA],y
        cmp @cc_room
        bne @cc_next
        ; Check if auto-activate
        ldy @cc_off
        tya
        clc
        adc #CKPT_FLAGS
        tay
        lda [&mgr+CKPTMGR_DATA],y
        and #CKPTF_AUTO
        beq @cc_next
        ; Check position (within 16 pixel radius)
        ldy @cc_off
        iny
        iny                     ; CKPT_X
        lda [&mgr+CKPTMGR_DATA],y
        sec
        sbc @cc_px
        bpl @cc_xabs
        eor #$FFFF
        inc a
@cc_xabs
        cmp #16
        bcs @cc_next
        ; Check Y
        ldy @cc_off
        tya
        clc
        adc #CKPT_Y
        tay
        lda [&mgr+CKPTMGR_DATA],y
        sec
        sbc @cc_py
        bpl @cc_yabs
        eor #$FFFF
        inc a
@cc_yabs
        cmp #16
        bcs @cc_next
        ; Found!
        lda @cc_idx
        bra @cc_done
@cc_next
        inc @cc_idx
        lda @cc_off
        clc
        adc #CKPT_SIZE
        sta @cc_off
        bra @cc_lp
@cc_none
        lda #$FFFF
@cc_done
        bra @cc_exit
@cc_px  ds 2
@cc_py  ds 2
@cc_room ds 2
@cc_idx ds 2
@cc_off ds 2
@cc_exit
        MEND


