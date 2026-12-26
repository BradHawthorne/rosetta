;-----------------------------------------------------------
; debris.macros.asm - Debris/Gib System
; Part of the Rosetta Standard Library
;
; Provides destruction effect particles:
; - Physics-based debris
; - Sprite-based pieces
; - Lifetime management
; - Bounce and fade effects
;-----------------------------------------------------------

;-----------------------------------------------------------
; DEBRIS PARTICLE STRUCTURE
;
;   +0: X position (word, 8.8 fixed)
;   +2: Y position (word, 8.8 fixed)
;   +4: X velocity (word, signed 8.8)
;   +6: Y velocity (word, signed 8.8)
;   +8: Sprite/tile ID (word)
;  +10: Life remaining (word, frames)
;  +12: Flags (word)
;  +14: Scale (word, 8.8 fixed, for shrinking)
;  +16: Rotation (word, 0-255)
;  +18: Rot velocity (word, signed)
;-----------------------------------------------------------

DEBRIS_X        equ 0
DEBRIS_Y        equ 2
DEBRIS_VX       equ 4
DEBRIS_VY       equ 6
DEBRIS_SPRITE   equ 8
DEBRIS_LIFE     equ 10
DEBRIS_FLAGS    equ 12
DEBRIS_SCALE    equ 14
DEBRIS_ROT      equ 16
DEBRIS_ROTVEL   equ 18
DEBRIS_SIZE     equ 20

; Debris flags
DEBRISF_ACTIVE  equ $0001
DEBRISF_GRAVITY equ $0002       ; Apply gravity
DEBRISF_BOUNCE  equ $0004       ; Bounce off floor
DEBRISF_FADE    equ $0008       ; Fade out
DEBRISF_SHRINK  equ $0010       ; Shrink over time
DEBRISF_ROTATE  equ $0020       ; Apply rotation

;-----------------------------------------------------------
; DEBRIS MANAGER STRUCTURE
;
;   +0: Debris array (long)
;   +4: Max debris (word)
;   +6: Active count (word)
;   +8: Gravity (word, fixed 8.8)
;  +10: Floor Y (word)
;  +12: Bounce factor (word, 8.8, $0080=50%)
;  +14: Drag (word, 8.8, $00F0=94%)
;  +16: Default life (word)
;  +18: Flags (word)
;-----------------------------------------------------------

DEBMGR_DEBRIS   equ 0
DEBMGR_MAX      equ 4
DEBMGR_COUNT    equ 6
DEBMGR_GRAVITY  equ 8
DEBMGR_FLOORY   equ 10
DEBMGR_BOUNCE   equ 12
DEBMGR_DRAG     equ 14
DEBMGR_DEFLIFE  equ 16
DEBMGR_FLAGS    equ 18
DEBMGR_SIZE     equ 20

DEBMGRF_ACTIVE  equ $0001

;-----------------------------------------------------------
; _DebrisMgrInit - Initialize debris manager
;
; INPUT:
;   &mgr = manager structure
;   &debris = debris array
;   &max = maximum debris count
;-----------------------------------------------------------
        MACRO
&lab    _DebrisMgrInit &mgr,&debris,&max
&lab    lda #<&debris
        sta &mgr+DEBMGR_DEBRIS
        lda #>&debris
        sta &mgr+DEBMGR_DEBRIS+2
        lda #&max
        sta &mgr+DEBMGR_MAX
        stz &mgr+DEBMGR_COUNT
        lda #$0040              ; ~0.25 gravity
        sta &mgr+DEBMGR_GRAVITY
        lda #200*256            ; Floor at Y=200
        sta &mgr+DEBMGR_FLOORY
        lda #$0080              ; 50% bounce
        sta &mgr+DEBMGR_BOUNCE
        lda #$00F0              ; 94% drag
        sta &mgr+DEBMGR_DRAG
        lda #60                 ; 1 second life
        sta &mgr+DEBMGR_DEFLIFE
        lda #DEBMGRF_ACTIVE
        sta &mgr+DEBMGR_FLAGS
        ; Clear all debris
        lda #&max
        sta @dmi_cnt
        ldy #0
@dmi_loop
        lda #0
        sta [&mgr+DEBMGR_DEBRIS],y
        tya
        clc
        adc #DEBRIS_SIZE
        tay
        dec @dmi_cnt
        bne @dmi_loop
        bra @dmi_exit
@dmi_cnt ds 2
@dmi_exit
        MEND

;-----------------------------------------------------------
; _DebrisSpawn - Spawn a debris particle
;
; INPUT:
;   &mgr = manager structure
;   A = X position (integer)
;   X = Y position (integer)
;   Y = sprite/tile ID
;
; OUTPUT:
;   A = debris index ($FFFF if full)
;-----------------------------------------------------------
        MACRO
&lab    _DebrisSpawn &mgr
&lab    sta @ds_x
        stx @ds_y
        sty @ds_spr
        ; Find free slot
        lda &mgr+DEBMGR_MAX
        sta @ds_cnt
        ldy #DEBRIS_FLAGS
        stz @ds_idx
@ds_find
        lda [&mgr+DEBMGR_DEBRIS],y
        and #DEBRISF_ACTIVE
        beq @ds_found
        tya
        clc
        adc #DEBRIS_SIZE
        tay
        inc @ds_idx
        dec @ds_cnt
        bne @ds_find
        lda #$FFFF
        bra @ds_done
@ds_found
        ; Calculate offset
        lda @ds_idx
        asl a
        sta @ds_off
        asl a
        asl a
        asl a
        clc
        adc @ds_off             ; *20
        tay
        ; Set position (convert to 8.8)
        lda @ds_x
        xba                     ; *256
        sta [&mgr+DEBMGR_DEBRIS],y
        iny
        iny
        lda @ds_y
        xba
        sta [&mgr+DEBMGR_DEBRIS],y
        iny
        iny
        ; Random velocity
        jsr @ds_rand
        and #$01FF
        sec
        sbc #$0100              ; -256 to +255
        sta [&mgr+DEBMGR_DEBRIS],y
        iny
        iny
        jsr @ds_rand
        and #$03FF
        eor #$FFFF
        inc a                   ; -1024 to 0 (upward)
        sta [&mgr+DEBMGR_DEBRIS],y
        iny
        iny
        ; Sprite
        lda @ds_spr
        sta [&mgr+DEBMGR_DEBRIS],y
        iny
        iny
        ; Life
        lda &mgr+DEBMGR_DEFLIFE
        sta [&mgr+DEBMGR_DEBRIS],y
        iny
        iny
        ; Flags
        lda #DEBRISF_ACTIVE+DEBRISF_GRAVITY+DEBRISF_BOUNCE+DEBRISF_FADE+DEBRISF_ROTATE
        sta [&mgr+DEBMGR_DEBRIS],y
        iny
        iny
        ; Scale
        lda #$0100              ; 1.0
        sta [&mgr+DEBMGR_DEBRIS],y
        iny
        iny
        ; Rotation
        jsr @ds_rand
        and #$00FF
        sta [&mgr+DEBMGR_DEBRIS],y
        iny
        iny
        ; Rot velocity
        jsr @ds_rand
        and #$001F
        sec
        sbc #$0010              ; -16 to +15
        sta [&mgr+DEBMGR_DEBRIS],y
        ; Increment count
        inc &mgr+DEBMGR_COUNT
        lda @ds_idx
        bra @ds_done
@ds_rand
        ; Simple XOR shift
        lda @ds_seed
        asl a
        bcc @ds_r1
        eor #$B400
@ds_r1  asl a
        bcc @ds_r2
        eor #$B400
@ds_r2  asl a
        bcc @ds_r3
        eor #$B400
@ds_r3  asl a
        bcc @ds_r4
        eor #$B400
@ds_r4  sta @ds_seed
        rts
@ds_done
        bra @ds_exit
@ds_x   ds 2
@ds_y   ds 2
@ds_spr ds 2
@ds_cnt ds 2
@ds_idx ds 2
@ds_off ds 2
@ds_seed dc i2'$1234'
@ds_exit
        MEND

;-----------------------------------------------------------
; _DebrisSpawnBurst - Spawn multiple debris
;
; INPUT:
;   &mgr = manager structure
;   A = X position
;   X = Y position
;   Y = sprite ID
;   Stack: count (word)
;-----------------------------------------------------------
        MACRO
&lab    _DebrisSpawnBurst &mgr
&lab    sta @dsb_x
        stx @dsb_y
        sty @dsb_spr
        ply                     ; Return
        pla
        sta @dsb_cnt
        phy
@dsb_loop
        ldy @dsb_spr
        ldx @dsb_y
        lda @dsb_x
        _DebrisSpawn &mgr
        dec @dsb_cnt
        bne @dsb_loop
        bra @dsb_exit
@dsb_x  ds 2
@dsb_y  ds 2
@dsb_spr ds 2
@dsb_cnt ds 2
@dsb_exit
        MEND

;-----------------------------------------------------------
; _DebrisUpdate - Update all debris
;
; INPUT:
;   &mgr = manager structure
;
; Call once per frame.
;-----------------------------------------------------------
        MACRO
&lab    _DebrisUpdate &mgr
&lab    lda &mgr+DEBMGR_COUNT
        beq @du_done
        lda &mgr+DEBMGR_MAX
        sta @du_cnt
        ldy #0
@du_loop
        sty @du_off
        ; Check active
        tya
        clc
        adc #DEBRIS_FLAGS
        tay
        lda [&mgr+DEBMGR_DEBRIS],y
        and #DEBRISF_ACTIVE
        beq @du_next
        sta @du_flags
        ; Get position
        ldy @du_off
        lda [&mgr+DEBMGR_DEBRIS],y
        sta @du_x
        iny
        iny
        lda [&mgr+DEBMGR_DEBRIS],y
        sta @du_y
        iny
        iny
        lda [&mgr+DEBMGR_DEBRIS],y
        sta @du_vx
        iny
        iny
        lda [&mgr+DEBMGR_DEBRIS],y
        sta @du_vy
        ; Apply gravity
        lda @du_flags
        and #DEBRISF_GRAVITY
        beq @du_move
        lda @du_vy
        clc
        adc &mgr+DEBMGR_GRAVITY
        sta @du_vy
@du_move
        ; Move
        lda @du_x
        clc
        adc @du_vx
        sta @du_x
        lda @du_y
        clc
        adc @du_vy
        sta @du_y
        ; Check floor bounce
        lda @du_flags
        and #DEBRISF_BOUNCE
        beq @du_checklife
        lda @du_y
        cmp &mgr+DEBMGR_FLOORY
        bcc @du_checklife
        ; Bounce
        lda &mgr+DEBMGR_FLOORY
        sta @du_y
        ; Reverse and dampen Y velocity
        lda @du_vy
        eor #$FFFF
        inc a                   ; Negate
        sta @du_tmp
        lda &mgr+DEBMGR_BOUNCE
        sta @du_tmp2
        ; Multiply vy * bounce
        jsr @du_mul
        sta @du_vy
        ; Apply drag to X
        lda @du_vx
        sta @du_tmp
        lda &mgr+DEBMGR_DRAG
        sta @du_tmp2
        jsr @du_mul
        sta @du_vx
@du_checklife
        ; Check life
        ldy @du_off
        tya
        clc
        adc #DEBRIS_LIFE
        tay
        lda [&mgr+DEBMGR_DEBRIS],y
        dec a
        sta [&mgr+DEBMGR_DEBRIS],y
        bne @du_checkrot
        ; Expired
        tya
        sec
        sbc #DEBRIS_LIFE
        clc
        adc #DEBRIS_FLAGS
        tay
        lda #0
        sta [&mgr+DEBMGR_DEBRIS],y
        dec &mgr+DEBMGR_COUNT
        bra @du_next
@du_checkrot
        ; Apply rotation
        lda @du_flags
        and #DEBRISF_ROTATE
        beq @du_store
        ldy @du_off
        tya
        clc
        adc #DEBRIS_ROT
        tay
        lda [&mgr+DEBMGR_DEBRIS],y
        sta @du_rot
        iny
        iny
        lda [&mgr+DEBMGR_DEBRIS],y
        sta @du_rotv
        lda @du_rot
        clc
        adc @du_rotv
        and #$00FF
        ldy @du_off
        tya
        clc
        adc #DEBRIS_ROT
        tay
        sta [&mgr+DEBMGR_DEBRIS],y
@du_store
        ; Store position/velocity
        ldy @du_off
        lda @du_x
        sta [&mgr+DEBMGR_DEBRIS],y
        iny
        iny
        lda @du_y
        sta [&mgr+DEBMGR_DEBRIS],y
        iny
        iny
        lda @du_vx
        sta [&mgr+DEBMGR_DEBRIS],y
        iny
        iny
        lda @du_vy
        sta [&mgr+DEBMGR_DEBRIS],y
@du_next
        ldy @du_off
        tya
        clc
        adc #DEBRIS_SIZE
        tay
        dec @du_cnt
        beq @du_done
        jmp @du_loop
@du_done
        bra @du_exit
@du_mul
        ; @du_tmp * @du_tmp2 (both 8.8) -> A (8.8)
        ; Simplified: (a * b) >> 8
        lda @du_tmp
        bpl @du_mpos
        eor #$FFFF
        inc a
        sta @du_tmp
        lda @du_tmp2
        eor #$FFFF
        inc a
        sta @du_tmp2
@du_mpos
        stz @du_prod
        ldx #8
@du_mloop
        lsr @du_tmp
        bcc @du_mnext
        lda @du_prod
        clc
        adc @du_tmp2
        sta @du_prod
@du_mnext
        asl @du_tmp2
        dex
        bne @du_mloop
        lda @du_prod
        rts
@du_exit
        bra @du_end
@du_cnt ds 2
@du_off ds 2
@du_flags ds 2
@du_x   ds 2
@du_y   ds 2
@du_vx  ds 2
@du_vy  ds 2
@du_rot ds 2
@du_rotv ds 2
@du_tmp ds 2
@du_tmp2 ds 2
@du_prod ds 2
@du_end
        MEND

;-----------------------------------------------------------
; _DebrisForEach - Iterate active debris
;
; INPUT:
;   &mgr = manager structure
;   &callback = callback (Y=offset, returns C=clear to stop)
;-----------------------------------------------------------
        MACRO
&lab    _DebrisForEach &mgr,&callback
&lab    lda &mgr+DEBMGR_COUNT
        beq @dfe_done
        lda &mgr+DEBMGR_MAX
        sta @dfe_cnt
        ldy #0
@dfe_loop
        sty @dfe_off
        tya
        clc
        adc #DEBRIS_FLAGS
        tay
        lda [&mgr+DEBMGR_DEBRIS],y
        and #DEBRISF_ACTIVE
        beq @dfe_next
        ldy @dfe_off
        jsr &callback
        bcc @dfe_done
@dfe_next
        ldy @dfe_off
        tya
        clc
        adc #DEBRIS_SIZE
        tay
        dec @dfe_cnt
        bne @dfe_loop
@dfe_done
        bra @dfe_exit
@dfe_cnt ds 2
@dfe_off ds 2
@dfe_exit
        MEND

;-----------------------------------------------------------
; _DebrisClear - Clear all debris
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _DebrisClear &mgr
&lab    stz &mgr+DEBMGR_COUNT
        lda &mgr+DEBMGR_MAX
        sta @dc_cnt
        ldy #DEBRIS_FLAGS
@dc_loop
        lda #0
        sta [&mgr+DEBMGR_DEBRIS],y
        tya
        clc
        adc #DEBRIS_SIZE
        tay
        dec @dc_cnt
        bne @dc_loop
        bra @dc_exit
@dc_cnt ds 2
@dc_exit
        MEND

;-----------------------------------------------------------
; _DebrisSetGravity - Set gravity strength
;
; INPUT:
;   &mgr = manager structure
;   A = gravity (8.8 fixed)
;-----------------------------------------------------------
        MACRO
&lab    _DebrisSetGravity &mgr
&lab    sta &mgr+DEBMGR_GRAVITY
        MEND

;-----------------------------------------------------------
; _DebrisSetFloor - Set floor Y position
;
; INPUT:
;   &mgr = manager structure
;   A = floor Y (integer)
;-----------------------------------------------------------
        MACRO
&lab    _DebrisSetFloor &mgr
&lab    xba                     ; Convert to 8.8
        sta &mgr+DEBMGR_FLOORY
        MEND




