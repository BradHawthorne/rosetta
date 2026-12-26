;-----------------------------------------------------------
; pickup.macros.asm - Pickup/Collectible System
; Part of the Rosetta Standard Library
;
; Provides item pickup management:
; - Pickup spawning/despawning
; - Magnet/attraction behavior
; - Auto-collect ranges
; - Pickup effects
;-----------------------------------------------------------

;-----------------------------------------------------------
; PICKUP DEFINITION STRUCTURE
;
;   +0: Type (word)
;   +2: Sprite ID (word)
;   +4: Value (word)
;   +6: Collect range (word)
;   +8: Magnet range (word)
;  +10: Lifetime (word, frames, 0=infinite)
;  +12: Flags (word)
;-----------------------------------------------------------

PKDEF_TYPE      equ 0
PKDEF_SPRITE    equ 2
PKDEF_VALUE     equ 4
PKDEF_CRANGE    equ 6
PKDEF_MRANGE    equ 8
PKDEF_LIFE      equ 10
PKDEF_FLAGS     equ 12
PKDEF_SIZE      equ 14

; Pickup types
PKTYPE_COIN     equ 0
PKTYPE_HEALTH   equ 1
PKTYPE_MANA     equ 2
PKTYPE_AMMO     equ 3
PKTYPE_KEY      equ 4
PKTYPE_POWERUP  equ 5
PKTYPE_WEAPON   equ 6
PKTYPE_XP       equ 7

; Pickup flags
PKDEFF_MAGNET   equ $0001       ; Attracted to player
PKDEFF_BOUNCE   equ $0002       ; Bounces when spawned
PKDEFF_SPIN     equ $0004       ; Spins animation
PKDEFF_GLOW     equ $0008       ; Glowing effect
PKDEFF_RARE     equ $0010       ; Rare (special sfx)

;-----------------------------------------------------------
; PICKUP INSTANCE STRUCTURE
;
;   +0: Def index (word)
;   +2: X position (word, 8.8)
;   +4: Y position (word, 8.8)
;   +6: X velocity (word, 8.8 signed)
;   +8: Y velocity (word, 8.8 signed)
;  +10: Timer (word)
;  +12: State (word)
;  +14: Flags (word)
;-----------------------------------------------------------

PKINST_DEF      equ 0
PKINST_X        equ 2
PKINST_Y        equ 4
PKINST_VX       equ 6
PKINST_VY       equ 8
PKINST_TIMER    equ 10
PKINST_STATE    equ 12
PKINST_FLAGS    equ 14
PKINST_SIZE     equ 16

; Instance flags
PKINSTF_ACTIVE  equ $0001
PKINSTF_MAGNET  equ $0002       ; Currently being attracted
PKINSTF_BLINK   equ $0004       ; Blinking (about to expire)

; Instance states
PKST_IDLE       equ 0
PKST_BOUNCING   equ 1
PKST_ATTRACTED  equ 2
PKST_COLLECTED  equ 3

;-----------------------------------------------------------
; PICKUP MANAGER STRUCTURE
;
;   +0: Definitions pointer (long)
;   +4: Def count (word)
;   +6: Instances pointer (long)
;  +10: Max instances (word)
;  +12: Active count (word)
;  +14: Gravity (word, 8.8)
;  +16: Magnet speed (word, 8.8)
;  +18: Collect callback (long)
;-----------------------------------------------------------

PKMGR_DEFS      equ 0
PKMGR_DEFCNT    equ 4
PKMGR_INSTS     equ 6
PKMGR_MAXINST   equ 10
PKMGR_ACTIVE    equ 12
PKMGR_GRAVITY   equ 14
PKMGR_MAGSPD    equ 16
PKMGR_COLLECTCB equ 18
PKMGR_SIZE      equ 22

;-----------------------------------------------------------
; _PickupMgrInit - Initialize pickup manager
;
; INPUT:
;   &mgr = manager structure
;   &defs = pickup definitions
;   &defcount = number of definitions
;   &instances = instance array
;   &maxinst = max instances
;-----------------------------------------------------------
        MACRO
&lab    _PickupMgrInit &mgr,&defs,&defcount,&instances,&maxinst
&lab    lda #<&defs
        sta &mgr+PKMGR_DEFS
        lda #>&defs
        sta &mgr+PKMGR_DEFS+2
        lda #&defcount
        sta &mgr+PKMGR_DEFCNT
        lda #<&instances
        sta &mgr+PKMGR_INSTS
        lda #>&instances
        sta &mgr+PKMGR_INSTS+2
        lda #&maxinst
        sta &mgr+PKMGR_MAXINST
        stz &mgr+PKMGR_ACTIVE
        lda #$0040              ; 0.25 gravity
        sta &mgr+PKMGR_GRAVITY
        lda #$0400              ; 4.0 magnet speed
        sta &mgr+PKMGR_MAGSPD
        stz &mgr+PKMGR_COLLECTCB
        stz &mgr+PKMGR_COLLECTCB+2
        ; Clear instances
        lda #&maxinst
        sta @pmi_cnt
        ldy #PKINST_FLAGS
@pmi_loop
        lda #0
        sta [&mgr+PKMGR_INSTS],y
        tya
        clc
        adc #PKINST_SIZE
        tay
        dec @pmi_cnt
        bne @pmi_loop
        bra @pmi_exit
@pmi_cnt ds 2
@pmi_exit
        MEND

;-----------------------------------------------------------
; _PickupSpawn - Spawn a pickup
;
; INPUT:
;   &mgr = manager structure
;   A = definition index
;   X = X position (integer)
;   Y = Y position (integer)
;
; OUTPUT:
;   A = instance index ($FFFF if failed)
;-----------------------------------------------------------
        MACRO
&lab    _PickupSpawn &mgr
&lab    sta @ps_def
        stx @ps_x
        sty @ps_y
        ; Find free slot
        lda &mgr+PKMGR_MAXINST
        sta @ps_cnt
        stz @ps_idx
        ldy #PKINST_FLAGS
@ps_find
        lda [&mgr+PKMGR_INSTS],y
        and #PKINSTF_ACTIVE
        beq @ps_found
        inc @ps_idx
        tya
        clc
        adc #PKINST_SIZE
        tay
        dec @ps_cnt
        bne @ps_find
        lda #$FFFF
        bra @ps_done
@ps_found
        ; Calculate offset
        lda @ps_idx
        asl a
        asl a
        asl a
        asl a                   ; *16 = PKINST_SIZE
        tay
        ; Store definition
        lda @ps_def
        sta [&mgr+PKMGR_INSTS],y
        iny
        iny
        ; Store position (convert to 8.8)
        lda @ps_x
        xba
        sta [&mgr+PKMGR_INSTS],y
        iny
        iny
        lda @ps_y
        xba
        sta [&mgr+PKMGR_INSTS],y
        iny
        iny
        ; Random initial velocity for bounce
        lda @ps_x
        and #$00FF
        sec
        sbc #$0080              ; -128 to +127
        sta [&mgr+PKMGR_INSTS],y
        iny
        iny
        lda #$FE00              ; -2.0 upward
        sta [&mgr+PKMGR_INSTS],y
        iny
        iny
        ; Get lifetime from definition
        lda @ps_def
        asl a
        sta @ps_doff
        asl a
        sta @ps_t
        asl a
        clc
        adc @ps_t
        adc @ps_doff
        adc #PKDEF_LIFE
        tay
        lda [&mgr+PKMGR_DEFS],y
        sta @ps_life
        ; Store timer
        lda @ps_idx
        asl a
        asl a
        asl a
        asl a
        adc #PKINST_TIMER
        tay
        lda @ps_life
        sta [&mgr+PKMGR_INSTS],y
        iny
        iny
        ; State = bouncing
        lda #PKST_BOUNCING
        sta [&mgr+PKMGR_INSTS],y
        iny
        iny
        ; Flags
        lda #PKINSTF_ACTIVE
        sta [&mgr+PKMGR_INSTS],y
        ; Increment active
        inc &mgr+PKMGR_ACTIVE
        lda @ps_idx
@ps_done
        bra @ps_exit
@ps_def ds 2
@ps_x   ds 2
@ps_y   ds 2
@ps_cnt ds 2
@ps_idx ds 2
@ps_doff ds 2
@ps_t   ds 2
@ps_life ds 2
@ps_exit
        MEND

;-----------------------------------------------------------
; _PickupUpdate - Update all pickups
;
; INPUT:
;   &mgr = manager structure
;   A = player X (integer)
;   X = player Y (integer)
;
; Call once per frame.
;-----------------------------------------------------------
        MACRO
&lab    _PickupUpdate &mgr
&lab    sta @pu_px
        stx @pu_py
        lda &mgr+PKMGR_MAXINST
        sta @pu_cnt
        ldy #0
@pu_loop
        sty @pu_off
        ; Check if active
        tya
        clc
        adc #PKINST_FLAGS
        tay
        lda [&mgr+PKMGR_INSTS],y
        and #PKINSTF_ACTIVE
        beq @pu_next
        ; Get position
        ldy @pu_off
        iny
        iny
        lda [&mgr+PKMGR_INSTS],y
        xba
        and #$00FF
        sta @pu_x
        iny
        iny
        lda [&mgr+PKMGR_INSTS],y
        xba
        and #$00FF
        sta @pu_y
        ; Calculate distance to player
        lda @pu_px
        sec
        sbc @pu_x
        bpl @pu_dxp
        eor #$FFFF
        inc a
@pu_dxp sta @pu_dx
        lda @pu_py
        sec
        sbc @pu_y
        bpl @pu_dyp
        eor #$FFFF
        inc a
@pu_dyp ; Approx distance
        cmp @pu_dx
        bcs @pu_dmax
        sta @pu_min
        lda @pu_dx
        bra @pu_dist
@pu_dmax
        sta @pu_max
        lda @pu_dx
        sta @pu_min
        lda @pu_max
@pu_dist
        sta @pu_max
        lda @pu_min
        lsr a
        clc
        adc @pu_max
        sta @pu_dist
        ; Get definition for ranges
        ldy @pu_off
        lda [&mgr+PKMGR_INSTS],y
        asl a
        sta @pu_doff
        asl a
        sta @pu_t
        asl a
        clc
        adc @pu_t
        adc @pu_doff
        tay
        ; Check collect range
        tya
        clc
        adc #PKDEF_CRANGE
        tay
        lda [&mgr+PKMGR_DEFS],y
        cmp @pu_dist
        bcc @pu_chkmag
        ; Collected!
        lda @pu_off
        jsr @pu_collect
        bra @pu_next
@pu_chkmag
        ; Check magnet range
        iny
        iny
        lda [&mgr+PKMGR_DEFS],y
        beq @pu_physics         ; No magnet
        cmp @pu_dist
        bcc @pu_physics
        ; Attract to player
        ldy @pu_off
        iny
        iny
        ; Move X toward player
        lda @pu_px
        cmp @pu_x
        beq @pu_magy
        bcc @pu_magl
        ; Move right
        lda [&mgr+PKMGR_INSTS],y
        clc
        adc &mgr+PKMGR_MAGSPD
        sta [&mgr+PKMGR_INSTS],y
        bra @pu_magy
@pu_magl
        lda [&mgr+PKMGR_INSTS],y
        sec
        sbc &mgr+PKMGR_MAGSPD
        sta [&mgr+PKMGR_INSTS],y
@pu_magy
        iny
        iny
        lda @pu_py
        cmp @pu_y
        beq @pu_physics
        bcc @pu_magu
        ; Move down
        lda [&mgr+PKMGR_INSTS],y
        clc
        adc &mgr+PKMGR_MAGSPD
        sta [&mgr+PKMGR_INSTS],y
        bra @pu_physics
@pu_magu
        lda [&mgr+PKMGR_INSTS],y
        sec
        sbc &mgr+PKMGR_MAGSPD
        sta [&mgr+PKMGR_INSTS],y
@pu_physics
        ; Apply gravity
        ldy @pu_off
        tya
        clc
        adc #PKINST_VY
        tay
        lda [&mgr+PKMGR_INSTS],y
        clc
        adc &mgr+PKMGR_GRAVITY
        sta [&mgr+PKMGR_INSTS],y
        ; Apply velocity
        ldy @pu_off
        iny
        iny                     ; X pos
        lda [&mgr+PKMGR_INSTS],y
        iny
        iny
        iny
        iny                     ; VX
        clc
        adc [&mgr+PKMGR_INSTS],y
        dey
        dey
        dey
        dey
        sta [&mgr+PKMGR_INSTS],y
        iny
        iny                     ; Y pos
        lda [&mgr+PKMGR_INSTS],y
        iny
        iny
        iny
        iny                     ; VY
        clc
        adc [&mgr+PKMGR_INSTS],y
        dey
        dey
        dey
        dey
        sta [&mgr+PKMGR_INSTS],y
        ; Update timer
        ldy @pu_off
        tya
        clc
        adc #PKINST_TIMER
        tay
        lda [&mgr+PKMGR_INSTS],y
        beq @pu_next            ; Infinite lifetime
        dec a
        sta [&mgr+PKMGR_INSTS],y
        bne @pu_next
        ; Expired - despawn
        ldy @pu_off
        tya
        clc
        adc #PKINST_FLAGS
        tay
        lda #0
        sta [&mgr+PKMGR_INSTS],y
        dec &mgr+PKMGR_ACTIVE
@pu_next
        ldy @pu_off
        tya
        clc
        adc #PKINST_SIZE
        tay
        dec @pu_cnt
        beq @pu_done
        jmp @pu_loop
@pu_done
        bra @pu_exit
@pu_collect
        ; A = offset, collect the pickup
        pha
        tay
        ; Get def and value
        lda [&mgr+PKMGR_INSTS],y
        sta @pu_cdef
        asl a
        sta @pu_doff
        asl a
        sta @pu_t
        asl a
        clc
        adc @pu_t
        adc @pu_doff
        adc #PKDEF_VALUE
        tay
        lda [&mgr+PKMGR_DEFS],y
        sta @pu_val
        ; Get type
        lda @pu_cdef
        asl a
        sta @pu_doff
        asl a
        sta @pu_t
        asl a
        clc
        adc @pu_t
        adc @pu_doff
        tay
        lda [&mgr+PKMGR_DEFS],y
        sta @pu_type
        ; Deactivate
        pla
        clc
        adc #PKINST_FLAGS
        tay
        lda #0
        sta [&mgr+PKMGR_INSTS],y
        dec &mgr+PKMGR_ACTIVE
        ; Call callback
        lda &mgr+PKMGR_COLLECTCB+2
        ora &mgr+PKMGR_COLLECTCB
        beq @pu_cret
        ldx @pu_val
        lda @pu_type
        jsr @pu_ccb
@pu_cret
        rts
@pu_ccb jml [&mgr+PKMGR_COLLECTCB]
@pu_px  ds 2
@pu_py  ds 2
@pu_cnt ds 2
@pu_off ds 2
@pu_x   ds 2
@pu_y   ds 2
@pu_dx  ds 2
@pu_min ds 2
@pu_max ds 2
@pu_dist ds 2
@pu_doff ds 2
@pu_t   ds 2
@pu_cdef ds 2
@pu_val ds 2
@pu_type ds 2
@pu_exit
        MEND

;-----------------------------------------------------------
; _PickupSetCallback - Set collect callback
;
; INPUT:
;   &mgr = manager structure
;   &callback = callback (A=type, X=value)
;-----------------------------------------------------------
        MACRO
&lab    _PickupSetCallback &mgr,&callback
&lab    lda #<&callback
        sta &mgr+PKMGR_COLLECTCB
        lda #>&callback
        sta &mgr+PKMGR_COLLECTCB+2
        MEND


