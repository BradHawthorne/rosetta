;-----------------------------------------------------------
; spawnpoint.macros.asm - Spawn Point Management
; Part of the Rosetta Standard Library
;
; Provides spawn location management:
; - Named spawn points
; - Respawn cooldowns
; - Proximity-based activation
; - Group spawning
;-----------------------------------------------------------

;-----------------------------------------------------------
; SPAWN POINT STRUCTURE
;
;   +0: ID (word)
;   +2: X position (word)
;   +4: Y position (word)
;   +6: Entity type (word)
;   +8: Cooldown time (word, frames)
;  +10: Current cooldown (word)
;  +12: Spawn count (word, max, 0=infinite)
;  +14: Spawned count (word)
;  +16: Activation range (word, 0=always)
;  +18: Flags (word)
;-----------------------------------------------------------

SPAWN_ID        equ 0
SPAWN_X         equ 2
SPAWN_Y         equ 4
SPAWN_TYPE      equ 6
SPAWN_COOLTIME  equ 8
SPAWN_COOLDOWN  equ 10
SPAWN_MAXCOUNT  equ 12
SPAWN_SPAWNED   equ 14
SPAWN_RANGE     equ 16
SPAWN_FLAGS     equ 18
SPAWN_SIZE      equ 20

; Spawn flags
SPAWNF_ACTIVE   equ $0001
SPAWNF_ONCOOL   equ $0002       ; On cooldown
SPAWNF_EXHAUST  equ $0004       ; Exhausted (max reached)
SPAWNF_INRANGE  equ $0008       ; Player in range
SPAWNF_ONETIME  equ $0010       ; Only spawn once ever
SPAWNF_GROUP    equ $0020       ; Part of spawn group

;-----------------------------------------------------------
; SPAWN MANAGER STRUCTURE
;
;   +0: Points pointer (long)
;   +4: Point count (word)
;   +6: Player X (word)
;   +8: Player Y (word)
;  +10: Spawn callback (long, A=type, X=x, Y=y)
;  +14: Flags (word)
;-----------------------------------------------------------

SPAWNMGR_POINTS equ 0
SPAWNMGR_COUNT  equ 4
SPAWNMGR_PLAYERX equ 6
SPAWNMGR_PLAYERY equ 8
SPAWNMGR_CALLBACK equ 10
SPAWNMGR_FLAGS  equ 14
SPAWNMGR_SIZE   equ 16

; Manager flags
SPAWNMGRF_ACTIVE equ $0001
SPAWNMGRF_PAUSE equ $0002       ; Paused

;-----------------------------------------------------------
; _SpawnMgrInit - Initialize spawn manager
;
; INPUT:
;   &mgr = manager structure
;   &points = spawn point array
;   &count = number of points
;-----------------------------------------------------------
        MACRO
&lab    _SpawnMgrInit &mgr,&points,&count
&lab    lda #<&points
        sta &mgr+SPAWNMGR_POINTS
        lda #>&points
        sta &mgr+SPAWNMGR_POINTS+2
        lda #&count
        sta &mgr+SPAWNMGR_COUNT
        stz &mgr+SPAWNMGR_PLAYERX
        stz &mgr+SPAWNMGR_PLAYERY
        stz &mgr+SPAWNMGR_CALLBACK
        stz &mgr+SPAWNMGR_CALLBACK+2
        lda #SPAWNMGRF_ACTIVE
        sta &mgr+SPAWNMGR_FLAGS
        ; Initialize points
        lda #&count
        sta @smi_cnt
        ldy #SPAWN_FLAGS
@smi_loop
        lda #SPAWNF_ACTIVE
        sta [&mgr+SPAWNMGR_POINTS],y
        ; Clear cooldown
        tya
        sec
        sbc #8                  ; SPAWN_FLAGS - SPAWN_COOLDOWN
        tay
        lda #0
        sta [&mgr+SPAWNMGR_POINTS],y
        ; Clear spawned count
        iny
        iny
        iny
        iny
        lda #0
        sta [&mgr+SPAWNMGR_POINTS],y
        ; Next point
        tya
        clc
        adc #6                  ; To next SPAWN_FLAGS
        tay
        dec @smi_cnt
        bne @smi_loop
        bra @smi_exit
@smi_cnt ds 2
@smi_exit
        MEND

;-----------------------------------------------------------
; _SpawnSetCallback - Set spawn callback
;
; INPUT:
;   &mgr = manager structure
;   &callback = callback (A=type, X=x, Y=y)
;-----------------------------------------------------------
        MACRO
&lab    _SpawnSetCallback &mgr,&callback
&lab    lda #<&callback
        sta &mgr+SPAWNMGR_CALLBACK
        lda #>&callback
        sta &mgr+SPAWNMGR_CALLBACK+2
        MEND

;-----------------------------------------------------------
; _SpawnSetPlayer - Update player position
;
; INPUT:
;   &mgr = manager structure
;   A = X position
;   X = Y position
;-----------------------------------------------------------
        MACRO
&lab    _SpawnSetPlayer &mgr
&lab    sta &mgr+SPAWNMGR_PLAYERX
        stx &mgr+SPAWNMGR_PLAYERY
        MEND

;-----------------------------------------------------------
; _SpawnUpdate - Update spawn system
;
; INPUT:
;   &mgr = manager structure
;
; Call once per frame. Handles cooldowns and spawning.
;-----------------------------------------------------------
        MACRO
&lab    _SpawnUpdate &mgr
&lab    ; Check active and not paused
        lda &mgr+SPAWNMGR_FLAGS
        and #SPAWNMGRF_ACTIVE
        beq @su_done
        lda &mgr+SPAWNMGR_FLAGS
        and #SPAWNMGRF_PAUSE
        bne @su_done
        ; Process each point
        lda &mgr+SPAWNMGR_COUNT
        sta @su_cnt
        ldy #0
@su_loop
        sty @su_off
        ; Check active
        tya
        clc
        adc #SPAWN_FLAGS
        tay
        lda [&mgr+SPAWNMGR_POINTS],y
        and #SPAWNF_ACTIVE
        beq @su_next
        ; Check exhausted
        lda [&mgr+SPAWNMGR_POINTS],y
        and #SPAWNF_EXHAUST
        bne @su_next
        ; Check/update cooldown
        ldy @su_off
        tya
        clc
        adc #SPAWN_COOLDOWN
        tay
        lda [&mgr+SPAWNMGR_POINTS],y
        beq @su_chkrange
        dec a
        sta [&mgr+SPAWNMGR_POINTS],y
        bne @su_next
        ; Cooldown finished
        ldy @su_off
        tya
        clc
        adc #SPAWN_FLAGS
        tay
        lda [&mgr+SPAWNMGR_POINTS],y
        and #$FFFF-SPAWNF_ONCOOL
        sta [&mgr+SPAWNMGR_POINTS],y
@su_chkrange
        ; Check activation range
        ldy @su_off
        tya
        clc
        adc #SPAWN_RANGE
        tay
        lda [&mgr+SPAWNMGR_POINTS],y
        beq @su_spawn           ; 0 = always active
        sta @su_range
        ; Calculate distance (simplified Manhattan)
        ldy @su_off
        iny
        iny
        lda [&mgr+SPAWNMGR_POINTS],y     ; X
        sec
        sbc &mgr+SPAWNMGR_PLAYERX
        bpl @su_absx
        eor #$FFFF
        inc a
@su_absx
        sta @su_dist
        iny
        iny
        lda [&mgr+SPAWNMGR_POINTS],y     ; Y
        sec
        sbc &mgr+SPAWNMGR_PLAYERY
        bpl @su_absy
        eor #$FFFF
        inc a
@su_absy
        clc
        adc @su_dist
        cmp @su_range
        bcs @su_next            ; Out of range
@su_spawn
        ; Try to spawn
        jsr @su_dospawn
@su_next
        ldy @su_off
        tya
        clc
        adc #SPAWN_SIZE
        tay
        dec @su_cnt
        bne @su_loop
@su_done
        bra @su_exit
@su_dospawn
        ; Check not on cooldown
        ldy @su_off
        tya
        clc
        adc #SPAWN_FLAGS
        tay
        lda [&mgr+SPAWNMGR_POINTS],y
        and #SPAWNF_ONCOOL
        bne @su_spret
        ; Check callback exists
        lda &mgr+SPAWNMGR_CALLBACK+2
        ora &mgr+SPAWNMGR_CALLBACK
        beq @su_spret
        ; Get spawn data
        ldy @su_off
        tya
        clc
        adc #SPAWN_TYPE
        tay
        lda [&mgr+SPAWNMGR_POINTS],y
        sta @su_type
        ldy @su_off
        iny
        iny
        lda [&mgr+SPAWNMGR_POINTS],y     ; X
        sta @su_sx
        iny
        iny
        lda [&mgr+SPAWNMGR_POINTS],y     ; Y
        sta @su_sy
        ; Call callback
        ldx @su_sx
        ldy @su_sy
        lda @su_type
        jsr @su_cb
        ; Set cooldown
        ldy @su_off
        tya
        clc
        adc #SPAWN_COOLTIME
        tay
        lda [&mgr+SPAWNMGR_POINTS],y
        sta @su_cool
        iny
        iny
        lda @su_cool
        sta [&mgr+SPAWNMGR_POINTS],y
        ; Set cooldown flag
        ldy @su_off
        tya
        clc
        adc #SPAWN_FLAGS
        tay
        lda [&mgr+SPAWNMGR_POINTS],y
        ora #SPAWNF_ONCOOL
        sta [&mgr+SPAWNMGR_POINTS],y
        ; Increment spawned count
        ldy @su_off
        tya
        clc
        adc #SPAWN_SPAWNED
        tay
        lda [&mgr+SPAWNMGR_POINTS],y
        inc a
        sta [&mgr+SPAWNMGR_POINTS],y
        ; Check max
        dey
        dey
        pha
        lda [&mgr+SPAWNMGR_POINTS],y     ; Max count
        beq @su_spnolim                  ; 0 = infinite
        sta @su_max
        pla
        cmp @su_max
        bcc @su_spret
        ; Exhausted
        ldy @su_off
        tya
        clc
        adc #SPAWN_FLAGS
        tay
        lda [&mgr+SPAWNMGR_POINTS],y
        ora #SPAWNF_EXHAUST
        sta [&mgr+SPAWNMGR_POINTS],y
        rts
@su_spnolim
        pla
@su_spret
        rts
@su_cb  jml [&mgr+SPAWNMGR_CALLBACK]
@su_exit
        bra @su_end
@su_cnt ds 2
@su_off ds 2
@su_range ds 2
@su_dist ds 2
@su_type ds 2
@su_sx  ds 2
@su_sy  ds 2
@su_cool ds 2
@su_max ds 2
@su_end
        MEND

;-----------------------------------------------------------
; _SpawnReset - Reset spawn point
;
; INPUT:
;   &mgr = manager structure
;   A = point index
;-----------------------------------------------------------
        MACRO
&lab    _SpawnReset &mgr
&lab    ; Calculate offset
        sta @sr_idx
        asl a
        asl a
        sta @sr_off
        asl a                   ; *8
        clc
        adc @sr_off             ; *8 + *4 = *12
        asl a                   ; *24... no SPAWN_SIZE=20
        ; Recalculate: idx * 20
        lda @sr_idx
        asl a
        asl a
        sta @sr_off
        asl a
        asl a
        clc
        adc @sr_off             ; *4 + *16 = *20
        tay
        ; Reset cooldown
        tya
        clc
        adc #SPAWN_COOLDOWN
        tay
        lda #0
        sta [&mgr+SPAWNMGR_POINTS],y
        ; Reset spawned count
        iny
        iny
        iny
        iny
        lda #0
        sta [&mgr+SPAWNMGR_POINTS],y
        ; Clear exhaust and cooldown flags
        ldy @sr_off
        tya
        clc
        adc #SPAWN_FLAGS
        tay
        lda [&mgr+SPAWNMGR_POINTS],y
        and #$FFFF-SPAWNF_EXHAUST-SPAWNF_ONCOOL
        sta [&mgr+SPAWNMGR_POINTS],y
        bra @sr_exit
@sr_idx ds 2
@sr_off ds 2
@sr_exit
        MEND

;-----------------------------------------------------------
; _SpawnActivate - Activate/deactivate spawn point
;
; INPUT:
;   &mgr = manager structure
;   A = point index
;   X = 1=activate, 0=deactivate
;-----------------------------------------------------------
        MACRO
&lab    _SpawnActivate &mgr
&lab    sta @sa_idx
        stx @sa_active
        ; Calculate offset
        asl a
        asl a
        sta @sa_off
        asl a
        asl a
        clc
        adc @sa_off             ; *20
        clc
        adc #SPAWN_FLAGS
        tay
        lda @sa_active
        beq @sa_deact
        lda [&mgr+SPAWNMGR_POINTS],y
        ora #SPAWNF_ACTIVE
        bra @sa_store
@sa_deact
        lda [&mgr+SPAWNMGR_POINTS],y
        and #$FFFF-SPAWNF_ACTIVE
@sa_store
        sta [&mgr+SPAWNMGR_POINTS],y
        bra @sa_exit
@sa_idx ds 2
@sa_active ds 2
@sa_off ds 2
@sa_exit
        MEND

;-----------------------------------------------------------
; _SpawnPause - Pause/resume spawn manager
;
; INPUT:
;   &mgr = manager structure
;   A = 1=pause, 0=resume
;-----------------------------------------------------------
        MACRO
&lab    _SpawnPause &mgr
&lab    cmp #0
        beq @sp_resume
        lda &mgr+SPAWNMGR_FLAGS
        ora #SPAWNMGRF_PAUSE
        bra @sp_store
@sp_resume
        lda &mgr+SPAWNMGR_FLAGS
        and #$FFFF-SPAWNMGRF_PAUSE
@sp_store
        sta &mgr+SPAWNMGR_FLAGS
        MEND

;-----------------------------------------------------------
; _SpawnResetAll - Reset all spawn points
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _SpawnResetAll &mgr
&lab    lda &mgr+SPAWNMGR_COUNT
        sta @sra_cnt
        ldy #0
@sra_loop
        ; Reset cooldown
        tya
        clc
        adc #SPAWN_COOLDOWN
        pha
        tay
        lda #0
        sta [&mgr+SPAWNMGR_POINTS],y
        ; Reset spawned count
        iny
        iny
        iny
        iny
        lda #0
        sta [&mgr+SPAWNMGR_POINTS],y
        ; Clear exhaust flag (keep active state)
        iny
        iny
        iny
        iny
        lda [&mgr+SPAWNMGR_POINTS],y
        and #$FFFF-SPAWNF_EXHAUST-SPAWNF_ONCOOL
        sta [&mgr+SPAWNMGR_POINTS],y
        ; Next
        pla
        sec
        sbc #SPAWN_COOLDOWN
        clc
        adc #SPAWN_SIZE
        tay
        dec @sra_cnt
        bne @sra_loop
        bra @sra_exit
@sra_cnt ds 2
@sra_exit
        MEND




