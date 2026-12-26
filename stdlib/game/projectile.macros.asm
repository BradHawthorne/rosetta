;-----------------------------------------------------------
; projectile.macros.asm - Projectile/Bullet System
; Part of the Rosetta Standard Library
;
; Provides projectile management:
; - Multiple projectile types
; - Movement patterns
; - Collision detection
; - Homing missiles
;-----------------------------------------------------------

;-----------------------------------------------------------
; PROJECTILE DEFINITION STRUCTURE
;
;   +0: Type (word)
;   +2: Sprite ID (word)
;   +4: Speed (word, 8.8)
;   +6: Damage (word)
;   +8: Width (word)
;  +10: Height (word)
;  +12: Lifetime (word, frames)
;  +14: Flags (word)
;-----------------------------------------------------------

PROJDEF_TYPE    equ 0
PROJDEF_SPRITE  equ 2
PROJDEF_SPEED   equ 4
PROJDEF_DAMAGE  equ 6
PROJDEF_W       equ 8
PROJDEF_H       equ 10
PROJDEF_LIFE    equ 12
PROJDEF_FLAGS   equ 14
PROJDEF_SIZE    equ 16

; Projectile types
PROJT_BULLET    equ 0
PROJT_MISSILE   equ 1
PROJT_LASER     equ 2
PROJT_ARROW     equ 3
PROJT_FIREBALL  equ 4
PROJT_BEAM      equ 5

; Projectile flags
PROJF_HOMING    equ $0001       ; Tracks target
PROJF_PIERCE    equ $0002       ; Doesn't stop on hit
PROJF_BOUNCE    equ $0004       ; Bounces off walls
PROJF_GRAVITY   equ $0008       ; Affected by gravity
PROJF_FRIENDLY  equ $0010       ; From player
PROJF_ENEMY     equ $0020       ; From enemy

;-----------------------------------------------------------
; PROJECTILE INSTANCE STRUCTURE
;
;   +0: Def index (word)
;   +2: X position (word, 8.8)
;   +4: Y position (word, 8.8)
;   +6: X velocity (word, 8.8 signed)
;   +8: Y velocity (word, 8.8 signed)
;  +10: Angle (word, 0-255)
;  +12: Target ID (word, for homing)
;  +14: Timer (word)
;  +16: Owner (word)
;  +18: Flags (word)
;-----------------------------------------------------------

PROJINST_DEF    equ 0
PROJINST_X      equ 2
PROJINST_Y      equ 4
PROJINST_VX     equ 6
PROJINST_VY     equ 8
PROJINST_ANGLE  equ 10
PROJINST_TARGET equ 12
PROJINST_TIMER  equ 14
PROJINST_OWNER  equ 16
PROJINST_FLAGS  equ 18
PROJINST_SIZE   equ 20

; Instance flags
PROJINSTF_ACTIVE equ $0001

;-----------------------------------------------------------
; PROJECTILE MANAGER STRUCTURE
;
;   +0: Definitions pointer (long)
;   +4: Def count (word)
;   +6: Instances pointer (long)
;  +10: Max instances (word)
;  +12: Active count (word)
;  +14: Gravity (word, 8.8)
;  +16: Turn rate (word, for homing)
;  +18: Hit callback (long)
;  +22: Expire callback (long)
;-----------------------------------------------------------

PROJMGR_DEFS    equ 0
PROJMGR_DEFCNT  equ 4
PROJMGR_INSTS   equ 6
PROJMGR_MAXINST equ 10
PROJMGR_ACTIVE  equ 12
PROJMGR_GRAVITY equ 14
PROJMGR_TURN    equ 16
PROJMGR_HITCB   equ 18
PROJMGR_EXPCB   equ 22
PROJMGR_SIZE    equ 26

;-----------------------------------------------------------
; _ProjectileMgrInit - Initialize projectile manager
;
; INPUT:
;   &mgr = manager structure
;   &defs = projectile definitions
;   &defcount = number of definitions
;   &instances = instance array
;   &maxinst = max instances
;-----------------------------------------------------------
        MACRO
&lab    _ProjectileMgrInit &mgr,&defs,&defcount,&instances,&maxinst
&lab    lda #<&defs
        sta &mgr+PROJMGR_DEFS
        lda #>&defs
        sta &mgr+PROJMGR_DEFS+2
        lda #&defcount
        sta &mgr+PROJMGR_DEFCNT
        lda #<&instances
        sta &mgr+PROJMGR_INSTS
        lda #>&instances
        sta &mgr+PROJMGR_INSTS+2
        lda #&maxinst
        sta &mgr+PROJMGR_MAXINST
        stz &mgr+PROJMGR_ACTIVE
        lda #$0040              ; 0.25 gravity
        sta &mgr+PROJMGR_GRAVITY
        lda #8                  ; Turn rate for homing
        sta &mgr+PROJMGR_TURN
        stz &mgr+PROJMGR_HITCB
        stz &mgr+PROJMGR_HITCB+2
        stz &mgr+PROJMGR_EXPCB
        stz &mgr+PROJMGR_EXPCB+2
        ; Clear instances
        lda #&maxinst
        sta @prmi_cnt
        ldy #PROJINST_FLAGS
@prmi_loop
        lda #0
        sta [&mgr+PROJMGR_INSTS],y
        tya
        clc
        adc #PROJINST_SIZE
        tay
        dec @prmi_cnt
        bne @prmi_loop
        bra @prmi_exit
@prmi_cnt ds 2
@prmi_exit
        MEND

;-----------------------------------------------------------
; _ProjectileSpawn - Spawn a projectile
;
; INPUT:
;   &mgr = manager structure
;   A = definition index
;   X = X position (integer)
;   Y = Y position (integer)
;   Stack: angle (0-255)
;
; OUTPUT:
;   A = instance index ($FFFF if failed)
;-----------------------------------------------------------
        MACRO
&lab    _ProjectileSpawn &mgr
&lab    sta @prs_def
        stx @prs_x
        sty @prs_y
        ; Get angle from stack
        pla
        sta @prs_ret
        pla
        sta @prs_angle
        lda @prs_ret
        pha
        ; Find free slot
        lda &mgr+PROJMGR_MAXINST
        sta @prs_cnt
        stz @prs_idx
        ldy #PROJINST_FLAGS
@prs_find
        lda [&mgr+PROJMGR_INSTS],y
        and #PROJINSTF_ACTIVE
        beq @prs_found
        inc @prs_idx
        tya
        clc
        adc #PROJINST_SIZE
        tay
        dec @prs_cnt
        bne @prs_find
        lda #$FFFF
        bra @prs_done
@prs_found
        ; Calculate offset
        lda @prs_idx
        asl a                   ; *2
        sta @prs_off
        asl a                   ; *4
        sta @prs_t
        asl a                   ; *8
        asl a                   ; *16
        clc
        adc @prs_t              ; *20 = PROJINST_SIZE
        tay
        ; Store definition
        lda @prs_def
        sta [&mgr+PROJMGR_INSTS],y
        iny
        iny
        ; Store position
        lda @prs_x
        xba
        sta [&mgr+PROJMGR_INSTS],y
        iny
        iny
        lda @prs_y
        xba
        sta [&mgr+PROJMGR_INSTS],y
        iny
        iny
        ; Calculate velocity from angle and speed
        ; Get speed from definition
        lda @prs_def
        asl a
        asl a
        asl a
        asl a                   ; *16 = PROJDEF_SIZE
        adc #PROJDEF_SPEED
        tay
        lda [&mgr+PROJMGR_DEFS],y
        sta @prs_speed
        ; Simplified: use angle as direction
        ; angle 0=right, 64=down, 128=left, 192=up
        lda @prs_angle
        cmp #64
        bcc @prs_qr             ; Quadrant right
        cmp #128
        bcc @prs_qd             ; Quadrant down
        cmp #192
        bcc @prs_ql             ; Quadrant left
        ; Quadrant up
        lda @prs_speed
        eor #$FFFF
        inc a
        sta @prs_vy
        stz @prs_vx
        bra @prs_setv
@prs_qr
        lda @prs_speed
        sta @prs_vx
        stz @prs_vy
        bra @prs_setv
@prs_qd
        lda @prs_speed
        sta @prs_vy
        stz @prs_vx
        bra @prs_setv
@prs_ql
        lda @prs_speed
        eor #$FFFF
        inc a
        sta @prs_vx
        stz @prs_vy
@prs_setv
        ; Store velocity
        lda @prs_idx
        asl a
        sta @prs_off
        asl a
        sta @prs_t
        asl a
        asl a
        clc
        adc @prs_t
        adc #PROJINST_VX
        tay
        lda @prs_vx
        sta [&mgr+PROJMGR_INSTS],y
        iny
        iny
        lda @prs_vy
        sta [&mgr+PROJMGR_INSTS],y
        iny
        iny
        ; Store angle
        lda @prs_angle
        sta [&mgr+PROJMGR_INSTS],y
        iny
        iny
        ; Target = none
        lda #$FFFF
        sta [&mgr+PROJMGR_INSTS],y
        iny
        iny
        ; Get lifetime from definition
        lda @prs_def
        asl a
        asl a
        asl a
        asl a
        adc #PROJDEF_LIFE
        tay
        lda [&mgr+PROJMGR_DEFS],y
        sta @prs_life
        ; Store timer
        lda @prs_idx
        asl a
        sta @prs_off
        asl a
        sta @prs_t
        asl a
        asl a
        clc
        adc @prs_t
        adc #PROJINST_TIMER
        tay
        lda @prs_life
        sta [&mgr+PROJMGR_INSTS],y
        iny
        iny
        ; Owner = 0
        lda #0
        sta [&mgr+PROJMGR_INSTS],y
        iny
        iny
        ; Flags
        lda #PROJINSTF_ACTIVE
        sta [&mgr+PROJMGR_INSTS],y
        ; Increment active
        inc &mgr+PROJMGR_ACTIVE
        lda @prs_idx
@prs_done
        bra @prs_exit
@prs_def ds 2
@prs_x  ds 2
@prs_y  ds 2
@prs_angle ds 2
@prs_ret ds 2
@prs_cnt ds 2
@prs_idx ds 2
@prs_off ds 2
@prs_t  ds 2
@prs_speed ds 2
@prs_vx ds 2
@prs_vy ds 2
@prs_life ds 2
@prs_exit
        MEND

;-----------------------------------------------------------
; _ProjectileUpdate - Update all projectiles
;
; INPUT:
;   &mgr = manager structure
;
; Call once per frame.
;-----------------------------------------------------------
        MACRO
&lab    _ProjectileUpdate &mgr
&lab    lda &mgr+PROJMGR_MAXINST
        sta @pru_cnt
        ldy #0
@pru_loop
        sty @pru_off
        ; Check if active
        tya
        clc
        adc #PROJINST_FLAGS
        tay
        lda [&mgr+PROJMGR_INSTS],y
        and #PROJINSTF_ACTIVE
        beq @pru_next
        ; Apply velocity
        ldy @pru_off
        iny
        iny                     ; X
        lda [&mgr+PROJMGR_INSTS],y
        sta @pru_x
        iny
        iny                     ; Y
        lda [&mgr+PROJMGR_INSTS],y
        sta @pru_y
        iny
        iny                     ; VX
        lda [&mgr+PROJMGR_INSTS],y
        sta @pru_vx
        iny
        iny                     ; VY
        lda [&mgr+PROJMGR_INSTS],y
        sta @pru_vy
        ; Check gravity flag
        ldy @pru_off
        lda [&mgr+PROJMGR_INSTS],y
        sta @pru_def
        asl a
        asl a
        asl a
        asl a
        adc #PROJDEF_FLAGS
        tay
        lda [&mgr+PROJMGR_DEFS],y
        and #PROJF_GRAVITY
        beq @pru_move
        ; Apply gravity
        lda @pru_vy
        clc
        adc &mgr+PROJMGR_GRAVITY
        sta @pru_vy
@pru_move
        ; Update position
        lda @pru_x
        clc
        adc @pru_vx
        sta @pru_x
        lda @pru_y
        clc
        adc @pru_vy
        sta @pru_y
        ; Store back
        ldy @pru_off
        iny
        iny
        lda @pru_x
        sta [&mgr+PROJMGR_INSTS],y
        iny
        iny
        lda @pru_y
        sta [&mgr+PROJMGR_INSTS],y
        iny
        iny
        lda @pru_vx
        sta [&mgr+PROJMGR_INSTS],y
        iny
        iny
        lda @pru_vy
        sta [&mgr+PROJMGR_INSTS],y
        ; Update timer
        ldy @pru_off
        tya
        clc
        adc #PROJINST_TIMER
        tay
        lda [&mgr+PROJMGR_INSTS],y
        dec a
        sta [&mgr+PROJMGR_INSTS],y
        bne @pru_next
        ; Expired
        ldy @pru_off
        tya
        clc
        adc #PROJINST_FLAGS
        tay
        lda #0
        sta [&mgr+PROJMGR_INSTS],y
        dec &mgr+PROJMGR_ACTIVE
@pru_next
        ldy @pru_off
        tya
        clc
        adc #PROJINST_SIZE
        tay
        dec @pru_cnt
        beq @pru_done
        jmp @pru_loop
@pru_done
        bra @pru_exit
@pru_cnt ds 2
@pru_off ds 2
@pru_def ds 2
@pru_x  ds 2
@pru_y  ds 2
@pru_vx ds 2
@pru_vy ds 2
@pru_exit
        MEND

;-----------------------------------------------------------
; _ProjectileGetPos - Get projectile position
;
; INPUT:
;   &mgr = manager structure
;   A = instance index
;
; OUTPUT:
;   A = X position (integer)
;   X = Y position (integer)
;-----------------------------------------------------------
        MACRO
&lab    _ProjectileGetPos &mgr
&lab    asl a
        sta @pgp_off
        asl a
        sta @pgp_t
        asl a
        asl a
        clc
        adc @pgp_t
        adc #PROJINST_X
        tay
        lda [&mgr+PROJMGR_INSTS],y
        xba
        and #$00FF
        sta @pgp_x
        iny
        iny
        lda [&mgr+PROJMGR_INSTS],y
        xba
        and #$00FF
        tax
        lda @pgp_x
        bra @pgp_exit
@pgp_off ds 2
@pgp_t  ds 2
@pgp_x  ds 2
@pgp_exit
        MEND

;-----------------------------------------------------------
; _ProjectileDespawn - Remove a projectile
;
; INPUT:
;   &mgr = manager structure
;   A = instance index
;-----------------------------------------------------------
        MACRO
&lab    _ProjectileDespawn &mgr
&lab    asl a
        sta @pds_off
        asl a
        sta @pds_t
        asl a
        asl a
        clc
        adc @pds_t
        adc #PROJINST_FLAGS
        tay
        lda [&mgr+PROJMGR_INSTS],y
        and #PROJINSTF_ACTIVE
        beq @pds_done
        lda #0
        sta [&mgr+PROJMGR_INSTS],y
        dec &mgr+PROJMGR_ACTIVE
@pds_done
        bra @pds_exit
@pds_off ds 2
@pds_t  ds 2
@pds_exit
        MEND

;-----------------------------------------------------------
; _ProjectileSetCallbacks - Set hit/expire callbacks
;
; INPUT:
;   &mgr = manager structure
;   &hitcb = hit callback (A=inst, X=damage)
;   &expcb = expire callback (A=inst)
;-----------------------------------------------------------
        MACRO
&lab    _ProjectileSetCallbacks &mgr,&hitcb,&expcb
&lab    lda #<&hitcb
        sta &mgr+PROJMGR_HITCB
        lda #>&hitcb
        sta &mgr+PROJMGR_HITCB+2
        lda #<&expcb
        sta &mgr+PROJMGR_EXPCB
        lda #>&expcb
        sta &mgr+PROJMGR_EXPCB+2
        MEND


